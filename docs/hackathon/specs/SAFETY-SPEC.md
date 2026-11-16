# NerveGuard safety spec (F3 + F5)

Written 2026-11-16 from `docs/hackathon/PLAN-FABLE.md` and `qnx/guardd.c` at commit `9510398`.
Simulation only. Synthetic geometry, no patient data, not a medical device, no clinical claims. All timings are QEMU emulator timings.

**Nothing in this document has been run.** Every statement about today's behaviour comes from reading the source. Every statement about new behaviour is a requirement, not a result. Line numbers refer to `qnx/guardd.c`.

## 0. Scope

Covered (accepted in PLAN-FABLE section 2):

| Item | Plan item |
|---|---|
| Supervisor process that watches `guardd` exit | F3 |
| Start with the output off; enable only after a healthy stream | F3 |
| Refuse to start on a bad nerve file, or when a priority or the channel cannot be set | F3, fact B |
| One live line at each state change | F3, fact A |
| Sequence checks: gaps, repeated or backward numbers, wrong-size datagrams | F5, fact C |

Two points where the request for this spec and the plan differ:

1. **Reset.** The plan rejected a reset command and a latch kept across a restart, because the supervisor never restarts `guardd`. This spec therefore defines no reset command. Section 3.6 writes down the only reset path that exists: both processes exit and a person starts a new run.
2. **Nerve radius, tool radius, uncertainty allowance.** The plan marks these LATER, so they are not accepted and are not in this spec. Distance stays "tool tip to nerve centreline". Only the validity check on the nerve file (plan 3.2) is covered.

Not covered: F4 (load at 225), S1 (status feed), V1 (view), heartbeat or hang detection, stale-sample age checks.

## 1. State machine

### 1.1 Processes and threads

| Unit | Priority | Job |
|---|---|---|
| `guardsup` (new, `qnx/guardsup.c`) | SCHED_FIFO 251, set after it has started `guardd` | Start `guardd`, wait for it to end, print the final output state. |
| `guardd` main thread | inherited | Checks at start, final report. |
| `guardd` io thread | SCHED_FIFO 200 | UDP receive, `MsgSend` to the safety thread. |
| `guardd` safety thread | SCHED_FIFO 250 | Every decision about the output. |

### 1.2 The output

There is no real output pin. The simulated output is two values and the lines printed when they change:

- `enable`: a flag inside `guardd`. **Only the safety thread writes it.** It is set to ON in exactly one place (STARTUP to ENABLED) and never set to ON again in the life of the process.
- `permit`: held by `guardsup`. It is ON while the `guardd` child is alive and OFF from the moment `waitpid` returns.

**Effective output = `enable` AND `permit`.** Either side alone can turn it off; both are needed for ON.

### 1.3 States

| State | Where it lives | Effective output | Who can change the output |
|---|---|---|---|
| S0 CHECKS | `guardd` main, before the threads start | OFF | nobody; failure ends the process |
| S1 STARTUP | safety thread | OFF | safety thread (to ON, once) |
| S2 ENABLED | safety thread | **ON** | safety thread (to OFF); `guardsup` (to OFF, if `guardd` dies) |
| S3 CUTOFF | safety thread | OFF, latched | nobody |
| S4 ENDED | `guardd` main | OFF | nobody |
| S5 REFUSED | `guardd` has exited non-zero from S0 | OFF | nobody |
| S6 GUARD GONE | `guardsup`, after `waitpid` returns | OFF | nobody; `guardsup` prints and exits |

S2 is the only state with the output on.

### 1.4 Transitions

| # | From | To | Trigger | Action |
|---|---|---|---|---|
| T1 | S0 | S1 | nerve file valid, buffers allocated, channel created, both threads started at their priorities, UDP port bound, connection attached | print `guardd: STATE STARTUP output=OFF` |
| T2 | S0 | S5 | any check in T1 fails | print one `REFUSED:` line, exit 2, 3 or 4 (section 3.7) |
| T3 | S1 | S1 | a packet that fails any check, or 20 ms of silence while the count is above 0 | count = 0 (or 1, see 1.5); `startup_resets` + 1; **no latch** |
| T4 | S1 | S2 | the count reaches `STARTUP_PACKETS` (50) | `enable` = ON, then print `STATE ENABLED` |
| T5 | S2 | S3 | distance < 2.0 mm | reason `proximity` |
| T6 | S2 | S3 | non-finite coordinate or distance | reason `bad input` |
| T7 | S2 | S3 | no packet for 20 ms | reason `watchdog` |
| T8 | S2 | S3 | `GAP_LIMIT` (5) or more consecutive packets lost | reason `sequence gap` |
| T9 | S2 | S3 | sequence number equal to or lower than the last one | reason `repeated sequence` |
| T10 | S1, S2, S3 | S4 | end marker received, or 1000 ms of silence after at least one packet (section 3.5) | `enable` = OFF, print `STATE ENDED`, write the report, exit 0 |
| T11 | any | S6 | `guardd` ends for any reason (exit, signal, crash) | `permit` = OFF, print one supervisor line, `guardsup` exits |

Rules that hold for every transition into S3:

1. `enable` = OFF is the **first** statement. Record keeping and the live line come after it.
2. The first reason wins. Later faults are counted and do not change the reason, the sequence number or the recorded figures.
3. S3 has no exit except T10 and T11. There is no way back to S2 inside a process.

Order of checks for one packet in S2: end marker, then sequence (T9, then T8), then finite check (T6), then distance (T5). Sequence comes first because a packet in the wrong order is not a new measurement, so its content is not used to pick the reason.

### 1.5 Per-packet logic (safety thread)

This is the whole decision. `have_last` is 0 until the first data packet.

```
on data packet (seq != END_SEQ):
    in_seq = have_last && seq == last_seq + 1
    repeat = have_last && seq <= last_seq
    lost   = (have_last && seq > last_seq + 1) ? seq - last_seq - 1 : 0
    if (lost)   { gaps++; lost_total += lost; if (lost > max_gap) max_gap = lost; }
    if (repeat) repeated++;
    d = dist_to_nerve(...); bad = non-finite x, y, z or d; if (bad) { d = 0; bad_input++; }

    STARTUP:
        ok = !repeat && !bad && d >= THRESHOLD_MM
        prev = good
        if (!ok)          good = 0;
        else if (in_seq)  good++;
        else              good = 1;          /* first packet ever, or first after a gap */
        if (prev > 0 && good <= 1) startup_resets++;   /* a run of good packets was broken */
        if (good == STARTUP_PACKETS) -> ENABLED (enable = ON, enable_seq = seq)
    ENABLED:
        if      (repeat)             latch("repeated sequence")
        else if (lost >= GAP_LIMIT)  latch("sequence gap")
        else if (bad)                latch("bad input")
        else if (d < THRESHOLD_MM)   latch("proximity")
    CUTOFF:
        nothing; counters above still run

    last_seq = seq; have_last = 1; last_rx = t_rx;
    log the latency sample as today; MsgReply as today
```

Watchdog, by state:

| State | Timeout armed before `MsgReceive`? | On expiry |
|---|---|---|
| STARTUP, `good == 0` | no | n/a (an idle guard does not wake 50 times a second) |
| STARTUP, `good > 0` | yes | `good = 0`, `startup_resets` + 1. Not counted in `wd_trips`. |
| ENABLED | yes | latch `watchdog` (T7), `wd_trips` + 1 |
| CUTOFF | yes | `wd_trips` + 1 only, as today |

Every packet is still written to the latency log in every state, so `packets=5000` and the CSV do not change.

## 2. Output lines (the test oracle)

### 2.1 Live lines, stderr (`run.err`)

Written at the moment of the change, so they exist even if `guardd` is killed. The safety thread formats the line with `snprintf` and sends it with one `write(2, ...)`, after the output has been changed. No `fprintf` in the safety thread.

```
guardd: STATE STARTUP output=OFF
guardd: STATE ENABLED output=ON seq=<seq>
guardd: STATE CUTOFF output=OFF seq=<seq> reason=<proximity|bad input|watchdog|sequence gap|repeated sequence>
guardd: STATE ENDED output=OFF
guardsup: started guardd pid=<pid>
```

For `watchdog`, `<seq>` is the last packet seen before the silence.

### 2.2 Final report, stdout (`run.out`), in this order

```
packets=<n>  latency_us: min=.. mean=.. p50=.. p99=.. max=..            (unchanged; omitted when n = 0)
ENABLE: enabled at seq=<seq> after 50 valid in-sequence packets (startup resets=<k>)
   or   ENABLE: never enabled (packets=<n>, startup resets=<k>)
<one CUTOFF line, see 2.3>
watchdog (20 ms): <n> expiry(ies)[ (after the cut-off had already latched)]     (unchanged)
sequence: gaps=<g> lost=<l> max_gap=<m> repeated=<r> malformed=<w>
BAD INPUT: <n> packet(s) had non-finite coordinates ...                       (unchanged; only when n > 0)
END: end marker received
   or   END: no end marker; run closed after 1000 ms of silence
safety thread priority while handling packets: <a>..<b> (channel ...)         (unchanged; "n/a" when no packet arrived)
NOTE: timings measured inside the QNX guest on QEMU = EMULATOR timings, not hardware.
```

Then one line from `guardsup`, always the last line of `run.out`:

```
SUPERVISOR: guardd exited normally (status 0); output OFF
SUPERVISOR: guardd refused to start (status <2|3|4>); output OFF
CUTOFF (guardd exited): guardd killed by signal <n>; output OFF
CUTOFF (guardd exited): guardd exited with status <n>; output OFF          (any status other than 0, 2, 3, 4)
```

### 2.3 The CUTOFF line, one per reason

| Reason | Exact format |
|---|---|
| proximity, bad input | `CUTOFF (<reason>): latched at seq=%u, distance=%.2f mm, decision latency=%.1f us (< 20000 us target: YES\|NO)` (today's line, unchanged) |
| watchdog | `CUTOFF (watchdog): no input for 20 ms after seq=%u; measured silence when it fired = %.1f ms` (unchanged) |
| sequence gap | `CUTOFF (sequence gap): %u packets lost before seq=%u (limit 5)` |
| repeated sequence | `CUTOFF (repeated sequence): seq=%u arrived after seq=%u` |
| enabled, no fault | `CUTOFF: not triggered (tool stayed outside 2.0 mm)` (unchanged) |
| never enabled | `CUTOFF: not applicable (output was never enabled)` |

### 2.4 Scenario table

"Must print" entries are `grep -E` patterns against `run.out` unless marked `err` (`run.err`). Real UDP loss can move a number by a packet or two, so patterns are loose where that can happen; the "typical" column is the value expected with no loss.

| Scenario | What the sender does | Must print | Must not print | Typical | `guardsup` exit |
|---|---|---|---|---|---|
| `breach` | path ends 1.0 mm from the centreline | `ENABLE: enabled at seq=[0-9]+` ; `CUTOFF \(proximity\): latched at seq=444[4-6], distance=[12]\.[0-9]{2} mm` ; `SUPERVISOR: guardd exited normally` | `CUTOFF \(guardd exited\)` | enable 50, latch 4444, 2.00 mm | 0 |
| `safe` | path stops 4.0 mm away | `ENABLE: enabled at seq=` ; `CUTOFF: not triggered` ; `watchdog \(20 ms\): 0 expiry` ; `sequence: gaps=[0-9]+ ` ; `END: end marker received` | `CUTOFF \(` | gaps=0 | 0 |
| `nan` | one non-finite reading at packet 2500 | `CUTOFF \(bad input\): latched at seq=2500` | | | 0 |
| `dropout` | silent for 200 ms after packet 2499 | `CUTOFF \(watchdog\): no input for 20 ms after seq=2499` | | silence 20 to 21 ms | 0 |
| `kill` | safe path; `guardd` gets SIGKILL about 2.5 s in | err: `STATE ENABLED output=ON` ; `CUTOFF \(guardd exited\): guardd killed by signal 9; output OFF` | `packets=` (no report exists) | | 137 |
| `idle` | sends nothing for 3 s, then end markers | `ENABLE: never enabled \(packets=0` ; `CUTOFF: not applicable` | err: `STATE ENABLED` | | 0 |
| `badnerve` | none; nerve file has one line `1.0,2.0,nan` | `REFUSED: invalid nerve file` ; `SUPERVISOR: guardd refused to start \(status 2\)` | err: `STATE STARTUP` | | 2 |
| `gap` | safe path; skips packet 1000 (one), then 2500 to 2504 (five) | `CUTOFF \(sequence gap\): [5-9] packets lost before seq=250[5-9] \(limit 5\)` ; `sequence: gaps=[2-9]` | `CUTOFF \(watchdog\)` | 5 lost before 2505; gaps=2 lost=6 max_gap=5 | 0 |
| `frozen` | safe path to 2499, then keeps sending packet 2499 at 1 kHz | `CUTOFF \(repeated sequence\): seq=2499 arrived after seq=2499` | `CUTOFF \(watchdog\)` | | 0 |

The single skipped packet at 1000 in `gap` is the check that one lost packet is tolerated: the run must still be enabled at packet 2499.

### 2.5 Faults that are not `run.sh` scenarios

| Fault | Must print | Exit |
|---|---|---|
| `guardd` not run as root, priority refused | `REFUSED: cannot set <safety\|io> thread priority <n> (<error text>)` | 4 |
| Channel, connection or buffer allocation fails | `REFUSED: <ChannelCreate\|ConnectAttach\|malloc> failed (<error text>)` | 4 |
| UDP port 5005 already in use | `REFUSED: udp bind failed (<error text>)` | 3 |
| `guardsup` cannot start `guardd` | `REFUSED: cannot start guardd (<error text>)` | 5 |
| All end markers lost after a stream | `END: no end marker; run closed after 1000 ms of silence`. If the run was ENABLED it also shows `CUTOFF (watchdog)`, which is correct: silence is silence. | 0 |

## 3. Constants

Every number here is our own assumption for a simulation. None is a clinical figure.

| Name | Value | Reason |
|---|---|---|
| `THRESHOLD_MM` | 2.0 | Existing. Distance to the centreline, not surface clearance. |
| `WATCHDOG_MS` | 20 | Existing. Same figure as the decision-time target. |
| `STARTUP_PACKETS` | 50 | Section 3.1 |
| `GAP_LIMIT` (N) | 5 | Section 3.2 |
| Frozen-sender rule | first non-advancing number | Section 3.3 |
| `END_SILENCE_MS` | 1000 | Section 3.5 |
| `IO_RCV_TIMEOUT_MS` | 100 | Section 3.5 |
| `SUP_PRIO` | 251 | Section 3.4 |

### 3.1 Start-up count: 50

- 50 packets at 1 kHz is 50 ms, which is two and a half watchdog windows. A stream that reaches 50 has shown it can run past two full watchdog periods with no silence, no gap, no repeat and no bad value.
- It must be larger than 20 (one watchdog window at 1 kHz) and larger than `GAP_LIMIT`, or the output could be on before either check has had a chance to fail.
- It is 1 % of the 5 s demo run, so every existing scenario still reaches its fault while ENABLED. The breach path starts 10 mm away, so packet 4444 is not affected.
- "Valid in-sequence" means: number exactly one above the previous, finite coordinates, distance at or above 2.0 mm. A tool already inside 2.0 mm at start keeps the count at 0 and the output never comes on.
- In STARTUP a fault resets the count and does not latch. The output is already off, so a latch would add no safety and would turn an ordinary jitter at start into a dead run.

### 3.2 Lost packets: N = 5

- Rule: one gap of 5 or more consecutive missing sequence numbers latches the cut-off. Smaller gaps are counted and tolerated.
- N must be 19 or less. At 1 kHz, N lost packets leave N + 1 ms between arrivals, and the watchdog fires at 20 ms. With N of 20 or more the watchdog always fires first and this rule could never be reached.
- N must be more than 1. UDP loss is real here: one timing-study condition received 149,718 of 150,000 packets (README, Known limits).
- 5 means the guard has been blind for 5 sample periods, a quarter of the 20 ms figure.
- **5 is not backed by data.** The study counted lost packets, not how many were lost in a row. The report now prints `max_gap`. After the F2b soak (6 x 300 s), compare the largest `max_gap` seen with 5. Change N once, before the freeze, only if the soak shows gaps of 5 or more in healthy runs. Record the soak figure next to N in the README.
- Not covered: many small gaps. A stream that loses every second packet never trips (each gap is 1, and a packet still arrives every 2 ms). See section 6.

### 3.3 Frozen sender: first non-advancing number

- Rule: in ENABLED, the first packet whose sequence number is equal to or lower than the last one latches `repeated sequence`.
- "Frozen" is about the **sequence number only**. Unchanged coordinates are normal (a tool held still) and are never a fault.
- Why this rule exists: a sender that keeps repeating its last packet at 1 kHz keeps the watchdog quiet for ever. Only the number shows that nothing new is arriving.
- Why the first one and not the third: a correct sender never repeats a number, the demo link is one hop with no reordering expected, and there is no measurement to justify a tolerance. Tolerating K repeats would mean K ms of trusting old data.
- Cost, stated: UDP may duplicate or reorder packets. One duplicate, or two packets swapped, causes a cut-off. That is a false trip in the safe direction. The soak counts them.
- Sequence numbers do not wrap. `0xFFFFFFFF` is the end marker; at 1 kHz the counter reaches it after 49.7 days. A run must end before that.

### 3.4 Supervisor

- `guardsup <path-to-guardd> [guardd arguments]`. It starts the child (`posix_spawn`), prints `guardsup: started guardd pid=<pid>` to stderr, raises itself to SCHED_FIFO 251, blocks in `waitpid`, prints one line from section 2.2, and exits with the child's status (128 + signal number if the child was killed).
- Priority 251 is one above the safety thread: the last check should not wait behind the thing it checks. It is set **after** the spawn so the child does not inherit it. If it cannot be set, `guardsup` prints `REFUSED: cannot set supervisor priority 251 (...)`, kills the child and exits 4.
- The supervisor uses no CPU while it waits, so 251 starves nothing.
- It never restarts `guardd`.

### 3.5 End of a run

- The end marker is a test convenience: it tells `guardd` that the sender stopped on purpose, so the report can be written.
- The io thread sets a 100 ms receive timeout on the socket (`SO_RCVTIMEO`; if that call fails, use `poll` with a 100 ms timeout). After at least one data packet, 1000 ms with no datagram closes the run as if the marker had arrived, and the report says so.
- 1000 ms is 50 watchdog windows, so in ENABLED the watchdog has always latched long before. It is 5 times the 200 ms pause in `dropout`, so that scenario is not cut short.
- Before the first data packet there is no silence limit. A guard with no sender waits for ever with the output off.
- `sim.py` sends the end marker 5 times at 2 ms spacing (all inside one watchdog window), then 3 more at 50 ms. Reason in section 4.1.

### 3.6 Reset procedure

There is no reset command, on purpose. The complete procedure is:

1. The cut-off latch lives in `guardd`'s memory. It clears only when `guardd` exits.
2. When `guardd` exits, `guardsup` prints its line and exits too. Nothing is left running.
3. A person starts a new run (`./run.sh <scenario>`), which starts a new `guardsup` and a new `guardd`.
4. The new `guardd` begins in STARTUP with the output off and must see 50 valid in-sequence packets again.

Nothing in the system can turn the output back on without step 3. No packet, signal or supervisor action moves S3 to S2.

### 3.7 Exit codes of `guardd`

| Code | Meaning |
|---|---|
| 0 | Run ended (marker or silence); report written |
| 2 | Nerve file refused |
| 3 | UDP bind failed |
| 4 | Priority, channel, connection or allocation failed |

### 3.8 Nerve file check (`load_nerve`)

Refuse (exit 2, `REFUSED: invalid nerve file <path> (<why>)`) when any of these is true:

- the file cannot be opened;
- any non-empty line does not parse as three numbers (today such lines are skipped silently);
- any value is not finite (`sscanf("%f")` accepts `nan` and `inf` today);
- fewer than 2 points;
- more than `MAX_NERVE_PTS` points (today the loop stops at 4096 and **silently drops the rest of the nerve**, line 90);
- the total length of the polyline is 0.

## 4. Edge cases in the current code

### 4.1 Lost end marker

What the code does today:

- The io thread leaves its loop only when it receives `END_SEQ` (line 191). `sim.py` sends it 3 times, 50 ms apart. If all three are lost, the io thread blocks in `recvfrom` for ever (line 187).
- `main` then never passes `pthread_join` (line 232), so nothing is printed and `latency.csv` is never written. Every result of the run is lost. The process stays until the next `slay`.
- Meanwhile the safety thread wakes every 20 ms and adds to `wd_trips` without limit.
- A second effect with only the **first** marker lost: the next one arrives 50 ms later. That is more than 20 ms, so a `safe` run latches and reports `CUTOFF (watchdog)` after packet 5000. A correct run fails its expected line because of one lost datagram.
- Any host that can reach the port can send the marker and end the run. With the supervisor that goes to output OFF, which is the safe direction.

Required: section 3.5 (receive timeout, silence closes the run, markers inside one watchdog window).
Left open: with no data packet at all and every marker lost (`idle`), `guardd` still waits for ever. The output is off, `run.out` is empty, and the scenario shows as a failure.

### 4.2 `cutoff_seq == 0` used as "unset"

Line 163 records the cut-off packet only while `cutoff_seq == 0`:

- If the latching packet has sequence number 0, `cutoff_seq` stays 0 and the **next** packet inside 2.0 mm overwrites the sequence number, distance and latency. The report then describes a later packet than the one that latched.
- If the watchdog latches when the last packet seen was number 0, `cutoff_seq` is set to 0 (line 139), still reads as "unset", and a later close packet fills in proximity figures under the reason `watchdog`.
- `sim.py` starts at 1, so the demo does not hit this. Any other sender starting at 0 would.

Required: one function `latch(reason, seq)` that returns at once if already latched, sets `enable` OFF first, then stores reason and sequence number; distance and latency are stored by the caller right after `t_done` is taken, guarded by an explicit `cutoff_recorded` flag. No value of a sequence number has a special meaning except `END_SEQ`. The recording moves to the place where the latch happens.

### 4.3 Unauthenticated UDP

- The socket binds `INADDR_ANY:5005` (line 178) and accepts a 16-byte datagram from any source. There is no sender check, no key and no checksum beyond UDP's own.
- Anyone who can reach the port can: end the run (end marker); force a cut-off (a non-finite value, a close position, or after F5 any old sequence number); or, if the real sender is silenced, **replace it** and feed far-away positions with correct numbers. The last one keeps the output on and nothing in this spec detects it.
- F5 makes forcing a cut-off easier (one packet with an old number). That is a false trip in the safe direction and is accepted.
- In the demo the port is reachable only through the QEMU forward from host `127.0.0.1`.

Required: no code. One "Known limits" line. Pinning to the first sender's address was considered and dropped: a UDP source address is trivial to forge, so it would look like protection without being any.

### 4.4 Watchdog false trips and missed trips

False trips (cut-off with a healthy sender):

| Cause | Detail | Handling |
|---|---|---|
| First end marker lost | Section 4.1 | Fixed by 3.5 |
| Host pauses the sender | `sim.py` is a busy-wait Python loop under WSL. A pause over 20 ms on the Windows host is silence to the guard. | Not fixable in the guard. Counted by the soak. |
| QEMU pauses the guest, or delivers packets in a burst | When the guest resumes, the timeout is already due and the safety thread (250) runs before the io thread (200) can hand over the queued packets. | Same. Label as emulator behaviour. |
| io thread starved | Anything between 201 and 249 that holds all CPUs stops the io thread. The safety thread sees silence. | By design: the guard cannot tell a silent sender from a starved input path, and both mean it is blind. F4 measures it. |
| Jitter in the first packets | Today the watchdog is armed by packet 1 and latches for the whole run. | Fixed by STARTUP: a reset, not a latch. |

Missed or late trips (silence not caught at 20 ms):

| Cause | Detail | Handling |
|---|---|---|
| The timeout restarts on every wake-up | Line 143: any return that is not a data message (`EINTR` from a signal, a pulse) goes back to the top and arms a **new** 20 ms (line 130). A steady stream of such wake-ups would hold the watchdog off for ever. | Required: on every return from `MsgReceive` that is not a data message, compare `ClockCycles() - last_rx` with 20 ms and treat it as an expiry if it is at or over. |
| Timeout is measured from arming, not from the last packet | The real limit is 20 ms plus the time from `t_rx` to the next `TimerTimeout` call plus timer resolution. The dropout row in the README shows 20.3 ms. | State "about 20 ms, measured 20.3 ms on QEMU", never "20 ms" as a guarantee. |
| Frozen sender | Repeats keep the watchdog quiet. | Fixed by T9. |
| Not armed before packet 1 | Today a guard with no sender never trips and never reports. | Fixed by STARTUP: the output is off until 50 good packets. |

### 4.5 Smaller findings from the same read

- Line 189: a wrong-size datagram is dropped without a count. Required: `malformed` counter, printed in the `sequence:` line. It does not latch; if it replaced a real packet, the gap check sees the missing number.
- Lines 207 to 209: a refused priority only warns and carries on. Required: `REFUSED`, exit 4.
- Lines 183, 222 to 224, 228: `ConnectAttach`, `malloc` and `ChannelCreate` results are not checked. Required: `REFUSED`, exit 4.
- With no packet, the priority line prints `1000..-1`. Required: print `n/a`.

## 5. Implementation order

One step, one commit, straight to `main`. Each step is sized for one Sonnet session. Claude cannot run QNX: every step ends with commands for Dr. Yatin to run in WSL and paste back. A step is done only when the pasted output matches.

If `tools/run-all.sh` exists (plan item T1), each step also updates its expected patterns from section 2.4 and the count it prints.

| Step | Files | Change | Check (run and paste) | Commit message |
|---|---|---|---|---|
| 1 | `guardd.c` | Section 4.2 only: `latch()` function, `cutoff_recorded` flag, no sentinel. No change in any printed line. | `./run.sh breach`, `safe`, `nan`, `dropout` print the lines in BUILD_AND_RUN.md step 5. | `guardd: latch() replaces the cutoff_seq==0 sentinel` |
| 2 | `guardd.c`, `run.sh` | Sections 3.7, 3.8, 4.5: `REFUSED` lines and exit codes for nerve file, priority, channel, connection, allocation, bind. `run.sh badnerve` writes a one-line bad file, starts `guardd`, prints `run.out` and the exit status, skips the CSV fetch. | `./run.sh badnerve` prints `REFUSED: invalid nerve file` and a non-zero status. `./run.sh breach` unchanged. | `guardd: refuse to start on bad nerve file or failed real-time setup` |
| 3 | `guardd.c`, `sim/sim.py`, `run.sh` | Sections 1.3 to 1.5 without the sequence rules: STARTUP, ENABLED, CUTOFF; `enable` flag; watchdog by state; live `STATE` lines; `ENABLE:` line; the two new `CUTOFF:` wordings. For now "in-sequence" is `seq == last + 1` and a failing packet in ENABLED is only T5, T6, T7. `sim.py idle`: silent for `--seconds`, then markers. | `./run.sh idle` prints `ENABLE: never enabled`. `breach` prints `ENABLE: enabled at seq=50` and still latches at `seq=4444`. `run.err` shows `STATE STARTUP`, `STATE ENABLED`, `STATE CUTOFF` in that order. | `guardd: start with output off, enable after 50 valid in-sequence packets` |
| 4 | `guardd.c` | Section 4.4, first "missed" row: elapsed-time check on every non-data return from `MsgReceive`. | `dropout` still prints `after seq=2499`; `safe` still prints `0 expiry`. | `guardd: watchdog cannot be postponed by non-data wake-ups` |
| 5 | `guardd.c`, `sim/sim.py` | Section 3.5: socket receive timeout, 1000 ms silence closes the run, `END:` line, marker burst in `sim.py`. | `safe` prints `END: end marker received`. Then one manual run: start `guardd` by hand, stream with a temporary `sim.py` flag or a 3-line Python sender that sends 200 packets and no marker; `run.out` must appear with `END: no end marker` and `CUTOFF (watchdog)`. | `guardd: a lost end marker no longer hangs the run` |
| 6 | new `qnx/guardsup.c`, `run.sh`, `run_isolation.sh` | Section 3.4. `run.sh` and `run_isolation.sh` build and copy `guardsup`, start `sudo ./guardsup ./guardd nerve.csv latency.csv`, and `slay` both names first. `run.sh kill`: stream `safe` in the background, after 2.5 s send SIGKILL to `guardd` in the guest (check the flag spelling with `use slay`), skip the CSV fetch. `tools/timing-study.sh` and `tools/ab-priority.sh` keep starting `guardd` directly. | `./run.sh kill` prints `CUTOFF (guardd exited): guardd killed by signal 9; output OFF`, and `run.err` has `STATE ENABLED`. `safe` ends with `SUPERVISOR: guardd exited normally`. `badnerve` ends with `refused to start (status 2)`. | `guardsup: supervisor forces output off when guardd exits; kill scenario` |
| 7 | `guardd.c` | F5 counting only: `gaps`, `lost`, `max_gap`, `repeated`, `malformed`, and the `sequence:` line. No new cut-off. | `safe` prints `sequence: gaps=` and still `CUTOFF: not triggered`. | `guardd: count sequence gaps, repeats and malformed datagrams` |
| 8 | `guardd.c`, `sim/sim.py`, `run.sh` | F5 rules T8 and T9 with `GAP_LIMIT 5`; check order from 1.4. `sim.py gap` and `frozen` as in the table in 2.4. | `./run.sh gap` prints `CUTOFF (sequence gap): 5 packets lost before seq=2505 (limit 5)` and `gaps=2`. `./run.sh frozen` prints `CUTOFF (repeated sequence): seq=2499 arrived after seq=2499`. `safe` unchanged. | `guardd: cut off on 5 lost packets in a row or a repeated sequence number` |
| 9 | `README.md`, `docs/BUILD_AND_RUN.md`, `docs/hackathon/NEXT.md` | One README row per new scenario with its expected line; the constants table from section 3 with "our own assumption"; replace the "Single lost packets are not detected" line; add the limits from section 6; tick F3 and F5 in NEXT.md. | `grep -c "Single lost packets are not detected" README.md` prints 0. Every scenario name in section 2.4 is found in both documents. | `docs: F3 and F5 scenarios, constants and known limits` |

Notes for whoever implements:

- Do steps in order. Steps 1 and 2 change no existing expected line; if one does change, stop and report.
- The safety thread must not call `fprintf`, `malloc` or anything that can wait on a lock held by a lower-priority thread. One `write` per state change, after the output has changed.
- Keep `-DFIXED_PRIO=0` and `-DWATCHDOG_MS=` builds working; `tools/ab-priority.sh` depends on them.
- After step 8 the plan's F2b study must be rerun: every number in the README predates these changes.

## 6. Known limits

State these in the README as they are. None is to be softened.

**The supervisor**

1. `guardsup` runs on the same computer, the same kernel, the same clock and the same power as `guardd`. It is **not an independent hardware circuit**. A kernel fault, a frozen VM or a paused QEMU stops both at once, and nothing is printed. Real equipment would need a separate hardware path; this project does not have one and does not claim one.
2. There is no physical output. `enable` and `permit` are a flag and a process state, and "output OFF" is a printed line. "The supervisor owns the output" describes the model, not a wire.
3. A **hung** `guardd` is not detected. If the safety thread stops running while ENABLED but the process stays alive, `enable` stays ON and `guardsup` sees a live child. A heartbeat was cut from the plan.
4. Nobody watches `guardsup`. If it is killed, `guardd` runs on unsupervised and no line says so.
5. The time from `guardd` dying to the supervisor line is not measured.

**The input**

6. UDP is not authenticated. A host that can reach the port can end the run, force a cut-off, or replace a silenced sender with false far-away positions that keep the output on.
7. There is no check on the age of a sample: host and guest share no clock. A sender that sends old positions under fresh sequence numbers is trusted.
8. Many small gaps never trip. Losing every second packet halves the real rate and only raises `gaps`.
9. One duplicated or reordered datagram causes a cut-off.
10. Sequence numbers do not wrap (49.7 days at 1 kHz).
11. The io thread and the safety thread share one address space. A memory fault in the code that handles network input could corrupt the safety thread's state.

**The watchdog**

12. It reports silence as the safety thread sees it. A silent sender, a starved io thread and a paused emulator look the same.
13. "20 ms" is the armed timeout. Detection is 20 ms plus scheduling and timer resolution (20.3 ms measured once on QEMU).
14. False trips from host or emulator pauses are possible. Their rate is unknown until the F2b soak is run.

**Start, end and reset**

15. There is no reset and no restart. After any cut-off a person must start a new run.
16. With no sender at all and every end marker lost, `guardd` waits for ever (output off).
17. Ending a run always leaves the output off, including a run closed by 1000 ms of silence.

**Meaning of the numbers**

18. 2.0 mm, 20 ms, 50 packets and 5 lost packets are our own assumptions. N = 5 in particular has no measurement behind it yet.
19. Distance is from the tool tip to the nerve centreline. There is no nerve radius, tool radius or tracking uncertainty in the model.
20. The cut-off removes handpiece power in the model. It does not stop the hand.
21. All timings are QEMU emulator timings, not hardware. Nothing in this spec had been run when it was written.
