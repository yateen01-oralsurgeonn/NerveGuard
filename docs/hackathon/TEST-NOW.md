# TEST-NOW: run the `fable-safety` branch on QNX

Written 2026-11-17. Simulation only: synthetic geometry, no patient data, not a medical device, no clinical claims. All timings are QEMU emulator timings.

## What you are testing

Branch `fable-safety`, 11 commits on top of `main` (`db28215`). `main` is untouched.

| Commit | SAFETY-SPEC step | Change |
|---|---|---|
| `9e3ad14` | 1 | `latch()` replaces the `cutoff_seq == 0` sentinel |
| `b6f697e` | 2 | `REFUSED:` lines and exit codes; `run.sh badnerve` |
| `64aa0be` | 3 | output starts OFF, ON after 50 valid in-sequence packets; `run.sh idle` |
| `23bdf11` | 4 | watchdog cannot be postponed by non-data wake-ups |
| `ad436b4` | 5 | a lost end marker no longer hangs the run; `run.sh noend` |
| `5430c18` | 6 | `qnx/guardsup.c` supervisor; `run.sh kill` |
| `6319f69` | 7 | sequence counters; oversize datagrams no longer accepted |
| `f4cb764` | 8 | cut-off on 5 lost in a row or a repeated number; `run.sh gap`, `frozen` |
| `2244114` | - | `tools/verify.sh` and `docs/hackathon/expected/` |
| `e4ee22f` | 9 | README, BUILD_AND_RUN, NEXT.md |
| `1f486bb` | - | this file; sender-stall line in `sim.py` |

After those 11, a review on 2026-11-17 added four small commits (scripts and documents only; `guardd.c`, `guardsup.c` and `expected/` are unchanged). None of them has been run on QNX either:

| Commit | Change | What to look at when you run it |
|---|---|---|
| `3afff76` | `verify.sh`: the measured watchdog silence is hidden only from 20.0 to 24.9 ms; `run.sh` is started with `bash` | `dropout` and `noend` must still PASS |
| `b7ed7e8` | `run.sh`: the guest's old `latency.csv` is removed with `sudo rm -f` before the start and fetched only if it exists; an old `guardd` is slain before `guardsup` (`run_isolation.sh` too) | every scenario except `badnerve` and `kill` must still end with `latency log: .../build/latency_<scenario>.csv` |
| `404a8e9` | `run.sh`, `run_isolation.sh` and `tools/*.sh` are marked executable in git | nothing on WSL |
| (documents) | README, BUILD_AND_RUN and this file | nothing |

## What has and has not been run

- **Run:** every commit was compiled with `qcc -Vgcc_ntox86_64 -Wall -Wextra` against the real QNX 8.0 headers in your WSL (also with `-DFIXED_PRIO=0` and `-DWATCHDOG_MS=50`). No warning, no error. That is a compile check only.
- **Run:** the logic of all ten scenarios, and each `REFUSED` path, on **Linux**, with small stand-ins for `MsgSend`, `MsgReceive`, `MsgReply`, `TimerTimeout` and `ClockCycles`. The files in `expected/` come from those runs and were then read against SAFETY-SPEC section 2.
- **Not run:** anything on QNX. The VM was never booted. Nothing below is a result until you run it.

Things only QNX can answer, in the order I expect trouble:

1. `sudo kill -9 <pid>` inside the guest (`run.sh kill`). If the image has no `kill` program, the script falls back to `slay -f -9 guardd`.
2. Whether QNX `sscanf("%f")` reads `nan`. If it does not, `badnerve` still refuses but with `(line 1: not three numbers)`, and `verify.sh` shows a one-line diff.
3. `SO_RCVTIMEO` on the QNX socket (step 5). If it is refused, the code uses `poll()` instead; `noend` tests both paths the same way.
4. `pthread_setschedparam` to 251 for `guardsup`.
5. Sender stalls. On Linux the Python sender showed gaps of 10 to 18 ms between sends under WSL. The watchdog is 20 ms. A stall above 20 ms gives a watchdog cut-off that is the sender's doing. `sim.py` now prints `largest gap between sends`, and `verify.sh` copies that line into the report for a failed scenario.

## Commands, in order

Run everything in a WSL terminal as `dr_yatin`. Close Chrome and other heavy programs first.

```
cd "/mnt/c/Users/Dr Yatin/Desktop/NerveGuard"
git branch --show-current
```
Must print `fable-safety`. If it prints `main`, run `git switch fable-safety`.

```
tools/boot-qemu.sh ~/qnx/qemu-img2/qemu
tools/wait-for-vm.sh
```
`~/qnx/qemu-img2/qemu` is the image folder with the most recent boot log on this machine. Use the other one if that is not the one you use. `wait-for-vm.sh` must print `QNX 8.0.0`.

```
bash tools/verify.sh 2>&1 | tee build/verify-run1.txt
```
About 3 minutes. Prints one `PASS` or `FAIL` line per scenario, then `N/10 PASS`. For each failed scenario it prints the diff and the raw output.

If one or two scenarios fail, run only those once more (example for `safe` and `gap`):
```
bash tools/verify.sh safe gap 2>&1 | tee build/verify-run2.txt
```

Then the two existing scripts, which must still work:
```
./run_isolation.sh 2>&1 | tee build/isolation-run1.txt
bash tools/ab-priority.sh 2>&1 | tee build/ab-run1.txt
```
- `run_isolation.sh`: both cases must print `CUTOFF (proximity): latched at seq=4444` and end with `SUPERVISOR: guardd exited normally (status 0); output OFF`.
- `ab-priority.sh`: `FIXED_PRIO=0` must print `safety thread priority while handling packets: 200..200`, and `FIXED_PRIO=1` must print `250..250`. Both must print `ENABLE: enabled at seq=50`.

Stop the VM when you are done:
```
tools/boot-qemu.sh ~/qnx/qemu-img2/qemu stop
```

## What to paste back

Paste the contents of these files, in this order:

1. `build/verify-run1.txt`
2. `build/verify-run2.txt` (only if you made it)
3. `build/isolation-run1.txt`
4. `build/ab-run1.txt`

If `verify.sh` stopped before printing `N/10 PASS`, also paste the last 30 lines of the newest file in `build/verify/` (`ls -t build/verify/*.log | head -1`).

Do not merge `fable-safety` into `main`, and do not tick F3 or F5 in `NEXT.md`, until `verify.sh` prints `10/10 PASS` on QNX.

## How to read a FAIL

| What the diff shows | Meaning |
|---|---|
| `gaps=1 lost=1` where `gaps=0` was expected, or `packets=4999` | One UDP packet was lost on the way. Run that scenario again. If it happens in most runs, tell me: the expected files are too strict for your link. |
| `CUTOFF (watchdog)` in `breach`, `safe`, `gap` or `frozen`, and the sender line shows a gap above 20 ms | The Python sender stalled on the host. Run again. Count how often it happens; that count is the false-trip figure the README does not have yet. |
| `CUTOFF (watchdog)` with a sender gap well below 20 ms | The silence was inside the guest or QEMU. Paste it; this one matters. |
| `startup resets=1` or more, or `enabled at seq=` above 50 | A packet was lost or late during the first 50. Safe direction. Run again. |
| `measured silence when it fired = 25.0 ms` or more in `dropout` or `noend` (a number where `N` was expected) | The watchdog fired late. `verify.sh` hides this figure only from 20.0 to 24.9 ms. Run again; if it repeats, paste it: this one matters. |
| `latency log: none (guardd wrote no report in this run)` at the end of a `run.sh` | `guardd` did not finish that run. The old log is no longer fetched in its place. |
| `(line 1: not three numbers)` in `badnerve` | Point 2 above. One-line fix on my side. |
| `running` as the exit status | `guardsup` had not ended when the script looked. Paste the raw output. |
| `kill` shows `SUPERVISOR: guardd exited normally` | The SIGKILL did not reach `guardd`. Paste `build/verify/kill.log`. |
| Anything else | Paste it as it is. |

## If the build itself fails, or nothing works

Find the first step that breaks. Each commit can be tested alone:

```
git switch --detach 9e3ad14      # step 1
./run.sh breach                  # must print: CUTOFF (proximity): latched at seq=4444
git switch --detach b6f697e      # step 2
./run.sh badnerve                # must print: REFUSED: invalid nerve file   and   exit status: 2
git switch --detach 64aa0be      # step 3
./run.sh idle                    # must print: ENABLE: never enabled
./run.sh breach                  # must print: ENABLE: enabled at seq=50   and still   seq=4444
git switch --detach 23bdf11      # step 4
./run.sh dropout                 # must print: CUTOFF (watchdog): no input for 20 ms after seq=2499
./run.sh safe                    # must print: watchdog (20 ms): 0 expiry(ies)
git switch --detach ad436b4      # step 5
./run.sh noend                   # must print: END: no end marker; run closed after 1000 ms of silence
git switch --detach 5430c18      # step 6
./run.sh kill                    # must print: CUTOFF (guardd exited): guardd killed by signal 9; output OFF
git switch --detach 6319f69      # step 7
./run.sh safe                    # must print: sequence: gaps=0 lost=0 max_gap=0 repeated=0 malformed=0
git switch --detach f4cb764      # step 8
./run.sh gap                     # must print: CUTOFF (sequence gap): 5 packets lost before seq=2505 (limit 5)
./run.sh frozen                  # must print: CUTOFF (repeated sequence): seq=2499 arrived after seq=2499
git switch fable-safety          # back to the branch when done
```
Paste the output of the first command that does not print its line, and stop there.

## Differences from the spec, so you can object

1. **Branch, not `main`.** The spec says "straight to `main`"; your instruction for this session said never to work on `main`.
2. **`noend` is an extra scenario.** The spec asked for a hand-made sender to test step 5. A scenario lets `verify.sh` check it every time.
3. **F3 and F5 are not ticked in NEXT.md.** The spec's step 9 says to tick them. They are marked "implemented, not yet run on QNX" instead.
4. **Oversize datagrams (found in step 7).** A datagram longer than 16 bytes used to be cut to 16 bytes and accepted as a position. It is now counted as `malformed` and dropped. Not in the spec; it is a fix in the safe direction.
5. **Step 4 does slightly more than the spec's one sentence.** After a wake-up that is not a packet, only the rest of the 20 ms window is armed, not a new 20 ms. Without that, one stray wake-up could still delay detection to almost 40 ms.
6. **The live `STATE` line is written after the decision time is taken and after the reply to the io thread.** So the write does not count in the cut-off packet's decision latency. It can add to the latency of the next packet (seen as `max`, once per state change).
7. **`sim.py` prints the largest gap between sends.** Not in the spec. It tells a sender stall from a guard fault.
8. **`verify.sh` compares exactly, not with the loose patterns of spec 2.4.** You asked for a diff against `expected/`. The cost is that one lost UDP packet is a FAIL; see the table above.
