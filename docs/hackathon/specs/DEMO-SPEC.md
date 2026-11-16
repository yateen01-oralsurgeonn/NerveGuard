# NerveGuard demo spec (display, scenario table, measurements, isolation clip)

Written 2026-11-16 from `PLAN-FABLE.md`, `specs/SAFETY-SPEC.md`, `sim/sim.py`, `qnx/gfx.c`, `qnx/guardd.c`, `run.sh`, `run_isolation.sh` and `tools/timing-study.sh` at commit `8d7fc14`.
Simulation only. Synthetic geometry, no patient data, not a medical device, no clinical claims. All timings are QEMU emulator timings.

**Nothing here has been run on QNX.** The scripts below are written, not tested. Three facts were checked on this laptop: WSL has Python 3.12 without `tkinter`, WSL has `tmux`, and Windows has `ffmpeg`.

This spec covers plan items S1 (status feed), V1 (view), T1 (`run-all.sh`), F2b (final study) and the isolation clip. It needs SAFETY-SPEC steps 3 and 6 (the `STATE` lines and `guardsup`) to exist first.

## 0. One point where the request and the plan differ

The request says "the tool visibly stopping". Plan fact G says the cut-off removes handpiece power and does not stop the hand.

Decision: **what stops on screen is the bur's rotation.** The tip marker keeps following the positions `sim.py` sends, because `sim.py` plays a hand and the guard has no control over a hand. `sim.py` stays open-loop, so packet 4444, the 5000-packet log and every recorded number are unchanged.

Freezing the tip was rejected: it would need `sim.py` to react to the guard, and it would show something the modelled system cannot do.

## 1. The display

### 1.1 Technology

A browser page on Windows, served by a small Python program in WSL.

| Part | File | Size (estimate) | Needs |
|---|---|---|---|
| Server | `sim/view.py` | 70 lines | Python standard library only |
| Page | `sim/view.html` | 110 lines | one `<canvas>`, no libraries |

Run: `python3 sim/view.py` in WSL, then open `http://localhost:8765` in a Windows browser. WSL forwards `localhost` TCP ports to Windows by default (there is no `.wslconfig` on this laptop to change that). Not tested yet.

Why this one: it installs nothing, it runs where `sim.py` already runs, and a browser window is easy to put beside a terminal and record. `tkinter` needs `apt install python3-tk` plus WSLg. A terminal-only display cannot show a spinning bur.

### 1.2 How the display receives the guard's state

```
QNX guest                          WSL                               Windows
safety thread
  MsgReply {state, reason, dist}
io thread (after MsgSend returns)
  sendto: 12-byte status   --UDP-->  sim.py (same socket it sends from)
                                       power rule (1.3)
                                       relay, 1 per packet  --UDP 127.0.0.1:5006-->  view.py
                                                                       /events (50 per second)  --HTTP-->  page
```

1. **Safety thread.** `rep_t` gains `state` (0 STARTUP, 1 ENABLED, 2 CUTOFF) and `reason` (0 none, 1 proximity, 2 bad input, 3 watchdog, 4 sequence gap, 5 repeated sequence). It already carries `dist`. No other change in the safety thread.
2. **io thread.** `recvfrom` keeps the sender's address. After `MsgSend` returns, it sends one status datagram back to that address: `<IBBHf` = seq, state, reason, 0, dist (12 bytes). Not sent for wrong-size datagrams or the end marker. This runs at priority 200, after the decision, so decision time is not affected.
3. **Return path.** QEMU user networking should carry the reply back to `sim.py`'s source port. **Prove this in the first 30 minutes** (plan S1). If replies do not arrive, send the status to `10.0.2.2:5006` instead (QEMU's address for the host) and have `sim.py` listen there.
4. **`sim.py`.** Reads statuses without blocking inside its existing wait loop. After each packet it sends one relay datagram to `127.0.0.1:5006`: `<IfffBBBf` = seq sent, x, y, z sent, guard state, guard reason, power (1.3), guard distance.
5. **`view.py`.** One thread keeps the latest relay. `GET /` returns the page. `GET /events` is a server-sent-event stream that pushes the latest values every 20 ms. `GET /state` returns the same values once as JSON (used by the check in 1.5).

`view.py` is a separate process on purpose: an HTTP thread inside `sim.py` could delay the 1 kHz sender and cause a watchdog trip.

What comes from where, and the page says so in small print: tip position is the simulator's; state, reason and distance are `guardd`'s.

### 1.3 Power rule (in `sim.py`, about 12 lines)

- Power starts OFF.
- Power goes ON when a status with state ENABLED arrives.
- Power goes OFF when a status arrives with any other state (reason = the guard's reason), or when the newest ENABLED status is older than `FRESH_MS` = 20 ms on the host clock (reason = `no fresh status`).
- After ON then OFF, power stays OFF for the rest of the run.

The second OFF rule is what makes a killed or silent `guardd` visible: statuses stop, and the bur stops.

`sim.py` prints one last line, for example `power: ON at seq=50, OFF at seq=4444 (proximity)` or `power: ON at seq=50, still ON at end`.

`FRESH_MS` is a host-side display constant and our own assumption. The soak in section 3 counts how often it trips by itself. If it does, raise it once to 50 before the freeze and write that down.

### 1.4 What is drawn

A side view (x against z), 16 mm wide and 14 mm tall around the point the tool approaches. At that point the side view shows the true distance to within 0.2 %, and the number printed is always `guardd`'s own.

| Element | Drawing |
|---|---|
| Nerve centreline | one line |
| 2 mm region | pale band either side of the line |
| Tool | a shank and a disc with four spokes. Spokes turn while power is ON, stop when OFF. Disc turns from green to grey. |
| Banner | `POWER ON` (green), `POWER OFF` (red) with the reason and the sequence number, or `POWER OFF: waiting for guard` (grey) before the first enable |
| Readout | `distance (guardd): 2.00 mm`, `guard state: CUTOFF (proximity)` |
| Note when OFF | `bur stopped; hand position still tracked` |
| Caption, always | `Simulation only. QEMU emulator timings. Drawing is not to clinical scale.` |

The spoke speed is a drawing choice (about 2 turns per second so a 30 fps recording shows it). It is not a rotation speed of anything.

### 1.5 Done when

- With the page open, `./run.sh breach` shows spokes turning, then stopped, with `POWER OFF (proximity) seq=4444`.
- After that run, `curl -s localhost:8765/state` prints JSON with `"power": 0`, `"reason": "proximity"` and a `seq` of 4444 to 4446.
- After `./run.sh safe` the same command prints `"power": 1`.
- `./run.sh kill` stops the spokes with `no fresh status`.
- `grep -c "Simulation only" sim/view.html` is at least 1.

This replaces the plan's `--replay ... --check` test. Replay is cut (section 5).

## 2. The scenario table

### 2.1 The table

One table, three columns that matter. `tools/run-all.sh` writes it to `build/all/SCENARIOS.md`; the README shows that file's table, pasted, and nothing else per scenario.

"Expected" is a `grep -E` pattern for one line. "Observed" is the last line of the run output that starts with `CUTOFF` or `REFUSED`, copied as printed, so a failed row shows what happened instead.

| Scenario | Expected (words) | Expected (pattern) | Observed |
|---|---|---|---|
| `breach` | cut-off by distance at packet 4444 | `^CUTOFF \(proximity\): latched at seq=444[4-6], distance=[12]\.[0-9]{2} mm` | filled by the script |
| `safe` | no cut-off | `^CUTOFF: not triggered` | |
| `nan` | cut-off on the bad reading, packet 2500 | `^CUTOFF \(bad input\): latched at seq=2500` | |
| `dropout` | cut-off after 20 ms of silence | `^CUTOFF \(watchdog\): no input for 20 ms after seq=2499` | |
| `isolation` | cut-off at 4444 although the load process crashed | `^CUTOFF \(proximity\): latched at seq=444[4-6].*gfx exit status=139` | |
| `kill` | output off when the guard is killed while enabled | `^CUTOFF \(guardd exited\): guardd killed by signal 9; output OFF; guardd: STATE ENABLED` | |
| `idle` | never enabled with no input | `^CUTOFF: not applicable \(output was never enabled\)` | |
| `badnerve` | refuses to start | `^REFUSED: invalid nerve file` | |
| `gap` | cut-off after 5 packets lost in a row | `^CUTOFF \(sequence gap\): [5-9] packets lost before seq=250[5-9] \(limit 5\)` | |
| `frozen` | cut-off on a repeated sequence number | `^CUTOFF \(repeated sequence\): seq=2499 arrived after seq=2499` | |

The first five rows work on today's code. Each later row is added by the SAFETY-SPEC step that builds its scenario. The fuller must-print and must-not-print lists stay in SAFETY-SPEC 2.4 for whoever implements; the table needs one line per scenario.

### 2.2 The script (`tools/run-all.sh`, not run)

```bash
#!/bin/bash
# Run every scenario once; write build/all/SCENARIOS.md (scenario, expected, observed, result).
# Row: name ~ expected in words ~ grep -E pattern ~ optional fixed text; the last line holding it is appended to "observed".
HERE="$(cd "$(dirname "$0")/.." && pwd)"; OUT="$HERE/build/all"; mkdir -p "$OUT"
ROWS='breach~cut-off by distance at packet 4444~^CUTOFF \(proximity\): latched at seq=444[4-6], distance=[12]\.[0-9]{2} mm~
safe~no cut-off~^CUTOFF: not triggered~
nan~cut-off on the bad reading, packet 2500~^CUTOFF \(bad input\): latched at seq=2500~
dropout~cut-off after 20 ms of silence~^CUTOFF \(watchdog\): no input for 20 ms after seq=2499~
isolation~cut-off at 4444 although the load process crashed~^CUTOFF \(proximity\): latched at seq=444[4-6].*gfx exit status=139~gfx exit status'
pass=0; total=0
{
  echo "Commit $(git -C "$HERE" log -1 --format=%h), $(date +%F). One run per scenario. Simulation only; QNX guest on QEMU."
  echo; echo "| scenario | expected | observed | result |"; echo "|---|---|---|---|"
  while IFS='~' read -r name want pat extra; do
    [ -n "$name" ] || continue
    if [ "$name" = isolation ]; then bash "$HERE/run_isolation.sh"; else bash "$HERE/run.sh" "$name"; fi \
      > "$OUT/$name.txt" 2>&1 < /dev/null          # /dev/null: ssh inside run.sh must not eat the row list
    got=$(grep -aE '^(CUTOFF|REFUSED)' "$OUT/$name.txt" | tail -1)
    [ -n "$extra" ] && got="$got; $(grep -aF "$extra" "$OUT/$name.txt" | tail -1)"
    total=$((total + 1))
    if printf '%s\n' "$got" | grep -qE "$pat"; then res=PASS; pass=$((pass + 1)); else res=FAIL; fi
    echo "| $name | $want | \`${got:-no verdict line}\` | $res |"
  done <<< "$ROWS"
  echo; echo "$pass/$total PASS"
} > "$OUT/SCENARIOS.md"
cat "$OUT/SCENARIOS.md"
[ "$pass" -eq "$total" ]
```

Rows to add later use the patterns in 2.1. `kill` also takes the extra text `STATE ENABLED`, which proves the guard was enabled when it was killed.

Done when: `bash tools/run-all.sh; echo $?` ends with `5/5 PASS` and `0` (later `10/10`). Changing one pattern to a wrong value gives `FAIL` and `1`. About 15 s per scenario.

The single-run latency columns in the README "Results" and "Isolation demo" tables are removed. Latency figures come only from section 3.

## 3. Measurements to repeat

Run once, after the last code change, all on one commit, display closed, other heavy programs closed. A false stop or a failed run is reported, never rerun and replaced.

### 3.1 One change to `tools/timing-study.sh` (about 8 lines)

- New usage: `tools/timing-study.sh <label> [runs=30] [scenario=breach] [seconds=5]`. The `gfx` load runs only when the label is `loaded`, as today.
- Besides `run_NN.csv` it saves the guest's `run.out` as `run_NN.out` and `sim.py`'s output as `run_NN.host`.
- It writes `build/study/BUILD_INFO.txt`: `git log -1 --format=%h`, `qcc -v` and the QEMU command line.

### 3.2 The four runs (about 50 minutes of machine time)

```bash
bash tools/timing-study.sh baseline 30
bash tools/timing-study.sh loaded   30
bash tools/timing-study.sh dropout  30 dropout
bash tools/timing-study.sh soak      6 safe 300      # 300 s is the limit per run: the log holds 400 s
```

If the laptop runs short of memory again, the smallest acceptable soak is one run of 300 s. Say which was done.

### 3.3 What to report

| # | Measurement | From | Command | Figures for `TIMING_STUDY.md` |
|---|---|---|---|---|
| 1 | Decision time (packet arrival in the guest to decision) | 60 breach runs | `python3 tools/analyze.py build/study/baseline build/study/loaded` | at the cut-off packet: median and max; all packets: p50, p99, max; number over 20 ms |
| 2 | Fault-detection time (silence before the watchdog cut-off) | 30 dropout runs | `grep -ho 'fired = [0-9.]*' build/study/dropout/run_*.out \| awk '{print $3}' \| sort -n \| awk '{a[NR]=$1} END{print "n=" NR, "min=" a[1], "median=" a[int((NR+1)/2)], "max=" a[NR]}'` | n, min, median, max in ms |
| 3 | Watchdog expiries with a healthy sender | 60 breach runs + soak | `grep -h '^watchdog' build/study/{baseline,loaded,soak}/run_*.out \| grep -vc ': 0 expiry'` | runs with at least one expiry, out of 66 |
| 4 | False stops in a long safe run | soak | `grep -L '^CUTOFF: not triggered' build/study/soak/run_*.out` (each file listed is a false stop); `grep -hE '^(packets=\|sequence:)' build/study/soak/run_*.out`; `grep -L 'still ON at end' build/study/soak/run_*.host` | packets received out of 1,800,000; guard false stops out of 6, with the reason of each; host false stops (the `FRESH_MS` rule) out of 6; largest `max_gap` (the check on N = 5, SAFETY-SPEC 3.2) |

Wording rules for the write-up:

- Row 1 is "decision time", never "response time".
- Row 2 is measured in the guest with `ClockCycles`. It is detection of silence only. Detection of a killed `guardd` is not measured (SAFETY-SPEC limit 5).
- Guest figures and host figures are never subtracted from each other.
- Every table carries "QNX guest on QEMU, emulator timings".

Done when: `BUILD_INFO.txt` holds a commit equal to `git log -1 --format=%h -- qnx/guardd.c`, and `TIMING_STUDY.md` has the four rows with their run counts.

## 4. The 30-second isolation clip

One take, no cuts, real time. A take that goes wrong is shot again, never edited.

### 4.1 Screen

| Area | Content |
|---|---|
| Left half, top pane | the load process: `ssh` to the guest running `./gfx 3 4; echo "gfx exit status=$? (139 = SIGSEGV)"` |
| Left half, bottom pane | the guard: `ssh` to the guest running `sudo ./guardsup ./guardd nerve.csv latency.csv` in the foreground, so its live `STATE` lines and its final report appear by themselves |
| Left half, status bar | `Simulation only. QEMU emulator timings.` (tmux `status-left`) |
| Right half | the display from section 1 |

Terminal font 18 pt or larger. Record with the Windows Snipping Tool (Win+Shift+R). If that fails: `ffmpeg -f gdigrab -framerate 30 -i desktop -t 32 clip.mp4`.

### 4.2 Driver (`tools/clip-isolation.sh`, about 20 lines)

It builds and copies as `run_isolation.sh` does, opens the two tmux panes, starts `view.py` if it is not running, prints `READY: start recording, then press Enter`, and then:

| After Enter | Action |
|---|---|
| 0 s | bottom pane: start the guard |
| 2 s | top pane: start `gfx 3 4` (crashes 3 s after it starts) |
| 3 s | `sim.py stream 127.0.0.1 5005 breach --hz 1000 --seconds 5`, output hidden |

The run stays at 5 s so the cut-off is the same packet 4444 as everywhere else.

### 4.3 Shots

Press Enter at 0:06. Times after that are within about half a second (each `ssh` takes a moment to start).

| Time | Left top (load) | Left bottom (guard) | Right (display) | Voice, in your own words |
|---|---|---|---|---|
| 0:00 to 0:06 | empty | empty | grey disc, `POWER OFF: waiting for guard` | What the two sides are: a stand-in for a graphics program and the guard's own log on QNX; a drawing fed only by what the guard reports. |
| 0:06 | | `guardsup: started guardd`, `STATE STARTUP output=OFF` | unchanged | The output starts off. |
| 0:08 | `gfx: 4 render threads busy` | | unchanged | The stand-in now keeps all four processors busy. |
| 0:09 | | `STATE ENABLED output=ON seq=50` | spokes turn, `POWER ON`, distance falls from 10.00 | Fifty good packets, power on. |
| 0:11 | `gfx: simulated renderer bug - writing to NULL now`, then `gfx exit status=139` | no new line | **spokes still turning, distance still falling** | It crashes. The guard is a separate process and keeps deciding. |
| 0:13 | | `STATE CUTOFF output=OFF seq=4444 reason=proximity` | **spokes stop**, `POWER OFF (proximity) seq=4444`, `2.00 mm`; the tip drifts on to 1.00 mm | Two millimetres from the line, the guard removes power. The hand is not stopped; the bur is. |
| 0:14 | | final report: `CUTOFF (proximity): latched at seq=4444, distance=2.00 mm, decision latency=... us`, priority `250..250`, `SUPERVISOR: guardd exited normally` | holds | |
| 0:14 to 0:22 | hold | hold | hold | Read the report line: the packet, the distance, and the decision time, saying "on an emulator". |
| 0:22 to 0:30 | hold | hold | hold | The limit, plainly: simulation, emulator timings, the crash being contained is memory protection, and this is not a medical device. |

### 4.4 A take counts when

- the `gfx exit status=139` line appears before the `STATE CUTOFF` line;
- the cut-off line shows `seq=4444` to `4446` and `reason=proximity`;
- the spokes were turning between those two lines and stopped at the second.

The clip shows that the crash did not reach the guard and that the guard kept deciding while the processors were busy. It does not show that the load could never delay the guard; do not say that it does.

## 5. Cut, and why

| Cut | Why |
|---|---|
| Tip freezing at the cut-off | Section 0. |
| Replay mode in the view | The display must show live decisions. A replay is a recording, and it needs a per-packet log that nothing else uses. |
| 3D view, textures, a jaw outline | A flat side view shows the same distance. Anatomy pictures pull toward clinical claims. |
| Event history, status-age readout, a trail of the cut | Plan marked them LATER; none is needed to see the stop. |
| `tkinter`, `pygame`, a JavaScript library, websockets | Each needs an install; the standard library and one canvas do the job. |
| A CPU meter pane in the clip | Not known to refresh while four busy threads hold the processors; the `gfx` line and its exit status carry the point. |
| `200..200` beside `250..250` at the end of the clip | That is the priority lesson, a different shot in the storyboard. The report in the clip already prints `250..250`. |
| Host round-trip time as a headline figure | It measures QEMU user networking and a Python loop. `sim.py` may print it (plan S1); it is not in the table. |
| Time to detect a killed `guardd` | Needs a clock shared by host and guest. Stated as a limit. |
| Latency columns per scenario in the README | Single runs. The study in section 3 replaces them. |
| A separate "observed results" document | `build/all/SCENARIOS.md` is the table. |

## 6. Order and size

| Step | Files | Lines (estimate) | Needs |
|---|---|---|---|
| 1 | `tools/run-all.sh` with the first five rows | 30 | nothing; can be done today |
| 2 | `tools/timing-study.sh` (3.1) | 8 | nothing |
| 3 | `qnx/guardd.c` status datagram; `sim/sim.py` status read, power rule, relay | 15 + 35 | SAFETY-SPEC step 3. First 30 minutes: prove the return path (1.2 point 3). |
| 4 | `sim/view.py`, `sim/view.html` | 70 + 110 | step 3 |
| 5 | `tools/clip-isolation.sh` | 20 | step 4 and SAFETY-SPEC step 6 |
| 6 | The four runs in 3.2; fill `TIMING_STUDY.md` and the README | 0 | everything else finished; last thing before the freeze |

If time runs out, drop step 5 first (type the three commands by hand), then step 4 (record the terminal: the `STATE` lines and `sim.py`'s `power:` line still show the stop). Never drop steps 1, 2 and 6.
