# NerveGuard

A real-time **proximity safety monitor** on **QNX 8.0**: when a (simulated) handpiece tip comes within 2.0 mm of a protected structure, the "handpiece" is cut off and the cut-off latches. Two synthetic structures are built: in the **lower jaw**, the nerve canal that runs below the roots; in the **upper jaw**, the sinus floor that lies above the back teeth. The same `guardd` program protects both: it is given the structure as a shape and measures the distance to it. It uses QNX real-time scheduling, but it has only been run on an emulator, so nothing here is a hard-real-time result.

> **Simulation only.** Synthetic geometry, no patient data, not a medical device, no clinical claims.
> Timings are measured **inside a QNX 8.0 guest on QEMU**, so they are **emulator timings, not hardware timings.**

**Demo video (2:58):** https://youtu.be/6_NEcdH3Xfc

![Simulated lower jaw: power ON as the drill tip approaches the nerve, then power OFF](docs/img/power-on-off.png)

![Linux draws it, QNX guards it: the host sends positions, guardd decides on QNX 8.0](docs/img/architecture.png)

## Where to look

| What to check | In the video | In the repository |
|---|---|---|
| Cut-off near the nerve (lower jaw) | 0:35 | `./run.sh breach`, `qnx/guardd.c` |
| The same guard on the sinus floor (upper jaw) | 1:00 | `./run.sh sinus` |
| A crashing neighbour does not stop the guard | 1:12 | `./run_isolation.sh`, `qnx/gfx.c` |
| The guard is killed: output stays OFF | 1:30 | `qnx/guardsup.c` (`posix_spawn`, `waitpid`) |
| The guard hangs: output goes OFF | added after the video | `./run.sh hang`, `qnx/heartbeat.h`, `qnx/guardsup.c` |
| Local AI explains a finished run | added after the video | `tools/explain.py` |
| Read-only status device `/dev/nerveguard` | 1:40 | `qnx/guardd.c` (`resmgr_attach`) |
| All scenarios checked (11 in the video, 12 now) | 1:50 | `tools/verify.sh`, `docs/hackathon/expected/` |
| Fixed-priority channel and why it matters | 1:55 | `qnx/guardd.c` (`_NTO_CHF_FIXED_PRIORITY`), `tools/ab-priority.sh` |
| Message passing and input watchdog | 0:25 (diagram) | `qnx/guardd.c` (`MsgSend`, `MsgReceive`, `TimerTimeout`) |

## Architecture

```
 Linux host                              QNX 8.0 guest (QEMU)
 sim/sim.py  --UDP 16-byte packets-->   guardsup (SCHED_FIFO 251): starts guardd, waits for it to end
 (synthetic tool path @ 1 kHz)            |
                                          +-- guardd
                                              io thread (SCHED_FIFO 200)
                                                 | MsgSend -> fixed-priority channel (QNX native IPC)
                                                 v
                                              safety thread (SCHED_FIFO 250, stays 250 while working)
                                                output starts OFF; ON after 50 valid in-sequence packets
                                                distance to nerve polyline
                                                < 2.0 mm, a non-finite reading, no packet for 20 ms (watchdog),
                                                5 packets lost in a row, or a repeated sequence number
                                                  -> latched cut-off (simulated output)
                                                ClockCycles() latency log
```

QNX features used: a read-only resource manager, `/dev/nerveguard` (`resmgr_attach`, `iofunc`, `dispatch_*`), native message passing (`MsgSend`/`MsgReceive`/`MsgReply`) on a `_NTO_CHF_FIXED_PRIORITY` channel, `TimerTimeout` kernel timeouts for the input watchdog, `SCHED_FIFO` priorities, `ClockCycles()` + `SYSPAGE` for cycle-accurate timing, `posix_spawn` + `waitpid` for the supervisor, `libsocket`.

**Why the fixed-priority channel matters:** by default a QNX thread receiving a message runs at the *sender's* priority. Our first design used a default channel, and its safety thread ran at **200** (the io thread's priority) while handling every packet, not 250. `tools/ab-priority.sh` builds both variants; `guardd` prints the priority it actually ran at.

**What that costs, measured (`tools/ab-midprio.sh`, 2026-11-29 and 2026-11-30).** A load of 4 threads at SCHED_FIFO **225** (between the io thread at 200 and the safety thread at 250) starts about 1 s into a breach run and stops by itself after 2 s. It starves the io thread, so input stops reaching the safety thread, and only the 20 ms watchdog can cut off.

| channel | cut-off | silence when the watchdog fired (3 runs) | safety thread priority |
|---|---|---|---|
| first design (default channel) | watchdog, after seq 1142 / 1139 / 1457 | **1,999.5 ms / 1,999.4 ms / 1,997.1 ms** | 200..200 |
| fixed design (`_NTO_CHF_FIXED_PRIORITY`) | watchdog, after seq 1140 / 1152 / 1130 | **20.3 ms / 20.7 ms / 20.7 ms** | 250..250 |

In our first design (default channel) the safety thread was left at the io thread's priority (200) while it waited, so the load at 225 held its watchdog back until the load ended: the cut-off came after 2 seconds instead of 20 ms. In our fixed design (fixed-priority channel) it stayed at 250 and fired on time. QEMU emulator timings; three runs per variant (two on 2026-11-29, the third on the final `guardd.c` `833bc70` on 2026-11-30). In these runs the io thread, starved for 2 s, closed the run by silence (`END: no end marker`) as soon as the load ended, so no later packets were handled.

## The simulated output

There is no real output pin. The output is two values and the lines printed when they change:

- `enable`, a flag inside `guardd`. Only the safety thread writes it. It is set to ON in one place and never again in the life of the process.
- `permit`, held by the supervisor `guardsup`. It is ON while the `guardd` process is alive and its heartbeat arrives.

The output is ON only when both are ON.

| State | Output | How it is left |
|---|---|---|
| STARTUP | OFF | 50 valid in-sequence packets in a row turn the output ON. A bad packet or 20 ms of silence starts the count again; it does not latch. |
| ENABLED | **ON** | Any fault below latches the cut-off. |
| CUTOFF | OFF, latched | Only by the end of the process. There is no reset. |
| guardd gone | OFF | `guardsup` prints the final line and exits. Nothing restarts `guardd`. |
| guardd hung | OFF | No heartbeat from the safety thread for 50 ms: `guardsup` prints the cut-off line and kills `guardd`. |

`guardd` refuses to start (one `REFUSED:` line, exit status 2, 3 or 4) if the nerve file is not valid, a real-time priority is refused, or the channel or UDP port cannot be set up. Each state change writes one live line to stderr (`guardd: STATE ...`), so the line exists even if the process is killed later.

To use the system again after a cut-off, a person starts a new run. The new `guardd` begins in STARTUP with the output OFF.

## Run

**Judges: see [docs/BUILD_AND_RUN.md](docs/BUILD_AND_RUN.md)** for the full build and run instructions (it lists exactly which steps we tested).

Short version, once QNX and the VM are set up (WSL2 or Ubuntu): `tools/boot-qemu.sh <image dir>`, then `./run.sh <scenario>`, or `tools/verify.sh` to run all of them and compare each with `docs/hackathon/expected/<scenario>.txt`.

| Scenario | What the sender does | Line it must print |
|---|---|---|
| `breach` | path ends 1.0 mm from the centreline | `CUTOFF (proximity): latched at seq=4444, distance=2.00 mm` |
| `safe` | path stops 4.0 mm away | `CUTOFF: not triggered` and `watchdog (20 ms): 0 expiry(ies)` |
| `nan` | safe path, one non-finite reading at packet 2500 | `CUTOFF (bad input): latched at seq=2500` |
| `dropout` | safe path, silent for 200 ms after packet 2499 | `CUTOFF (watchdog): no input for 20 ms after seq=2499` |
| `gap` | safe path; packet 1000 is never sent (one lost: tolerated), then 2500 to 2504 (five in a row) | `CUTOFF (sequence gap): 5 packets lost before seq=2505 (limit 5)` |
| `frozen` | safe path to packet 2499, then that same packet again and again at 1 kHz | `CUTOFF (repeated sequence): seq=2499 arrived after seq=2499` |
| `idle` | sends nothing for 3 s, then the end marker | `ENABLE: never enabled (packets=0, startup resets=0)` |
| `badnerve` | nothing; the nerve file is the single line `1.0,2.0,nan` | `REFUSED: invalid nerve file` and `SUPERVISOR: guardd refused to start (status 2)` |
| `noend` | 200 packets of the safe path, then stops with no end marker | `END: no end marker; run closed after 1000 ms of silence` |
| `kill` | safe path; `guardd` gets SIGKILL about 2.5 s in | `CUTOFF (guardd exited): guardd killed by signal 9; output OFF` |
| `hang` | safe path; `guardd` is frozen (`SIGSTOP`) about 2.5 s in | `CUTOFF (guardd hung): no heartbeat for 50 ms; output OFF`, then `SUPERVISOR: hung guardd was killed; output OFF` |
| `sinus` | **upper jaw**: `guardd` is given the sinus floor (`sinus.csv`); the tip rises toward it from 10 mm below and ends 1.0 mm from it | `CUTOFF (proximity): latched at seq=4445, distance=2.00 mm` |

`./run_isolation.sh`: a CPU-saturating "renderer" crashes mid-run, cut-off must still fire.

**The upper-jaw structure.** The sinus floor is a surface, not a line. `sim/sim.py sinus` writes a synthetic floor (a shallow bowl, 20 mm by 10 mm) as lines 0.5 mm apart, joined into one polyline, so the unchanged `guardd` measures the distance to it. Each run protects one structure: the nerve file or the sinus file.

**Status of this table.** All eleven rows were run on QNX 8.0 on QEMU with the final `guardd.c` (commit `833bc70`): `tools/verify.sh` printed `10/10 PASS` on 2026-11-29 and `11/11 PASS` with `sinus` on 2026-11-30. The final timing study (2026-11-30) ran `breach`, `dropout` and `safe` 96 more times on the same code; see Results. One early test run (17 Nov) measured a watchdog cut-off at 120 ms and one false trip in `safe`. The 120 ms reading did not repeat: every later watchdog cut-off we measured, including the 30 dropout runs of the final study, fired 20 to 25 ms after the last packet, and its cause is not known.

The heartbeat was added on 10 Dec 2026. After it, `tools/verify.sh` printed `12/12 PASS` (the eleven rows and `hang`) and `run_isolation.sh` cut off at packet 4444 in both cases. The timing study was not repeated: it starts `guardd` without the supervisor, so no heartbeat runs in it.

## Constants

Every number here is our own assumption for a simulation. None is a clinical figure.

| Name | Value | Meaning |
|---|---|---|
| `THRESHOLD_MM` | 2.0 mm | Distance from the tool tip to the nerve centreline below which the cut-off latches. Not a surface clearance. |
| `WATCHDOG_MS` | 20 ms | While enabled, this long with no packet latches the cut-off. |
| `STARTUP_PACKETS` | 50 | Valid in-sequence packets needed before the output comes on (50 ms at 1 kHz). |
| `GAP_LIMIT` | 5 | This many or more packets lost in a row latches the cut-off. Smaller gaps are counted and tolerated. **Not backed by data:** the final study saw losses in one run only, a burst of up to 49 in a row during a host disturbance (after a watchdog cut-off). That does not show what the limit should be. |
| Frozen-sender rule | first one | The first sequence number that is equal to or lower than the one before latches the cut-off. |
| `END_SILENCE_MS` | 1000 ms | After at least one packet, this long with no datagram closes the run and writes the report. |
| `SUP_PRIO` | 251 | Supervisor priority, one above the safety thread. |

## Results (final build, 2026-11-30)

Measured on the final `guardd` (commit `833bc70`), 96 runs, about 2.25 million packets at 1 kHz. QNX guest on QEMU, emulator timings. Full tables and method: [docs/TIMING_STUDY.md](docs/TIMING_STUDY.md).

| Measurement | Runs | Result |
|---|---|---|
| Decision time at the cut-off packet (breach) | 30 baseline + 30 loaded | all 60 cut off at packet 4444; median 2.5 / 2.1 us, **max 8.3 us** |
| Decision time, all packets | 300,000 packets (breach runs) | p99 19.8 us baseline, 9.8 us loaded; slowest 1.6 ms; **0 over 20 ms** |
| Fault-detection time (silence before the watchdog cut-off) | 30 dropout | all 30 cut off; min 20.3, median 20.7, **max 21.2 ms** |
| Watchdog expiries with a healthy sender | 66 | **1** run (soak run 2) |
| False stops in a long safe run | 6 x 300 s (1,800,000 packets sent) | **1 of 6**: a packet reached the guest more than 20 ms late and the watchdog cut off, in the safe direction. A host disturbance followed (892 packets lost, slowest decision 14.3 ms). The laptop was short of memory; the cause is not isolated. |
| Extra batch, more free memory (added, not a replacement) | 6 x 300 s (1,800,000 packets) | **0 of 6** false stops; no packet lost; slowest decision 0.73 ms. Consistent with the memory guess, not proof of it. |
| Upper jaw (`sinus`), decision time at the cut-off packet | 30 runs, browser closed | all 30 cut off at packet 4445; median 4.9 us, **max 23.2 us** (861 shape points against the nerve's 200); 0 packets over 1 ms |
| Upper jaw (`sinus`), with the live view and a browser running on the same laptop | 30 runs | 29 cut off at 4445; **1 false watchdog stop** (packet 3703, 29.3 ms silence) in a run where the host was slow throughout; 12 packets over 1 ms, slowest 9.9 ms |

Decision time = packet arrival in the guest to decision made. This is **decision time, not response time**: it excludes the sender, the network, the guest network stack and any actuator.

**Watchdog:** a 20 ms kernel timeout (`TimerTimeout`) on `MsgReceive`. It is armed while the start-up count is above 0, and on every `MsgReceive` once the output has been enabled. Before the output is enabled, silence only starts the start-up count again. Once enabled, silence (tracker unplugged, sender crashed, network stalled) latches the cut-off. The code is written so that a wake-up that is neither a packet nor a timeout does not push the watchdog back (the silence is measured from the last packet); no scenario produces such a wake-up, so this path has not been exercised on QNX. 20 ms is our own design choice. A false trip from a host stall is possible but safe-sided. In the final study, one of 72 healthy runs had one: in one of twelve 300 s safe runs, a packet reached the guest more than 20 ms late and the watchdog cut off. That is too few runs to give a false-trip rate.

## Isolation demo (`./run_isolation.sh`)

`qnx/gfx.c` stands in for the AR renderer: 4 threads pin all 4 guest CPUs at ordinary priority, then it **crashes with a null-pointer write (SIGSEGV)** 2 s into the 5 s procedure. `guardd` is a separate process with its own address space, so the crash cannot corrupt it (memory protection, which any protected-memory OS gives). The QNX-specific part is timing: the safety thread is `SCHED_FIFO` 250 on a fixed-priority channel, so the renderer, which runs at ordinary priority, does not get a CPU ahead of it. The table shows one run of each case on QEMU; the figures move from run to run, so read them as "similar", not as a ranking.

Run on the final build (`guardd.c` `833bc70`, under `guardsup`), 2026-11-30. QNX guest on QEMU, emulator timings. In both cases the supervisor ended with `guardd exited normally (status 0); output OFF`.

| case | gfx process | cut-off | decision latency at cut-off | mean | p99 | max |
|---|---|---|---|---|---|---|
| baseline | none | packet 4444 | 2.5 us | 3.0 us | 13.7 us | 153 us |
| loaded + crash | all CPUs busy, SIGSEGV at 2 s (exit 139) | packet 4444 | 2.1 us | 3.1 us | 18.9 us | 59 us |

## Timing study

[docs/TIMING_STUDY.md](docs/TIMING_STUDY.md): about 2.25 million packets over 96 runs on the final build, with and without the CPU-saturating process, including six 300 s safe runs. No packet took longer than the 20 ms target (the slowest took 14.3 ms, during a host disturbance); the cut-off decision never exceeded 8.3 us. One safe run had a false watchdog stop in the safe direction; an extra batch of six 300 s safe runs with more free host memory had none. Rare tail events over 1 ms exist, so this is behaviour on an emulator, **not** a hard-real-time guarantee.

## Known limits / not built yet

**The supervisor**

1. `guardsup` runs on the same computer, the same kernel, the same clock and the same power as `guardd`. It is **not an independent hardware circuit**. A kernel fault, a frozen VM or a paused QEMU stops both at once, and nothing is printed. Real equipment would need a separate hardware path; this project does not have one and does not claim one.
2. There is no physical output. `enable` and `permit` are a flag and a process state, and "output OFF" is a printed line. "The supervisor owns the output" describes the model, not a wire.
3. Hang detection is partial. The safety thread sends a QNX pulse every 10 ms and `guardsup` cuts the output after 50 ms of silence (`./run.sh hang` freezes the whole process). A hang of the io thread alone is covered by the input watchdog, not by the heartbeat. Both values are our own assumptions, and both processes still run on one computer.
4. Nobody watches `guardsup`. If it is killed, `guardd` runs on unsupervised and no line says so.
5. The time from `guardd` dying to the supervisor line is not measured.

**The input**

6. UDP is not authenticated. A host that can reach the port can end the run, force a cut-off, or replace a silenced sender with false far-away positions that keep the output on. In the demo the port is reachable only through the QEMU forward from host `127.0.0.1`.
7. There is no check on the age of a sample: host and guest share no clock. A sender that sends old positions under fresh sequence numbers is trusted.
8. Many small gaps never trip. Losing every second packet halves the real rate and only raises the `gaps` count. UDP loss is real: an earlier timing study (11 Nov) received 149,718 of 150,000 packets. The final study (30 Nov) lost packets in one run of 96: 892, in a burst during a host disturbance.
9. One duplicated or reordered datagram causes a cut-off. That is a false trip in the safe direction.
10. Sequence numbers do not wrap (49.7 days at 1 kHz).
11. The io thread and the safety thread share one address space. A memory fault in the code that handles network input could corrupt the safety thread's state.

**The watchdog**

12. It reports silence as the safety thread sees it. A silent sender, a starved io thread and a paused emulator look the same.
13. "20 ms" is the armed timeout. Detection is 20 ms plus scheduling and timer resolution: 20.3 to 21.2 ms in 30 runs on QEMU (final study).
14. False trips from host or emulator pauses happen. The final study had one in twelve 300 s safe runs (six in the main soak, six in an extra batch with more free memory; none in the 60 short healthy runs). The one came while the laptop was short of memory. Twelve runs cannot give a rate. A second one came in 30 `sinus` runs made with the live view and a browser running on the same laptop; 30 more `sinus` runs with the browser closed had none. Extra load on the host makes false trips more likely.
15. One early test run (17 Nov) measured a watchdog cut-off at 120 ms, not about 20 ms. It did not repeat, and its cause is not known.

**Start, end and reset**

16. There is no reset and no restart. After any cut-off a person must start a new run.
17. With no sender at all and every end marker lost, `guardd` waits for ever (output off).
18. Ending a run always leaves the output off, including a run closed by 1000 ms of silence.

**Meaning of the numbers**

19. 2.0 mm, 20 ms, 50 packets and 5 lost packets are our own assumptions. `GAP_LIMIT` = 5 in particular has no measurement behind it: the one burst of loss measured (up to 49 in a row) came during a host disturbance.
20. Distance is from the tool tip to the nerve centreline, or to the lines that stand for the sinus floor. There is no nerve radius, tool radius or tracking uncertainty in the model.
21. The cut-off removes handpiece power in the model. It does not stop the hand.
22. All timings are QEMU emulator timings, not hardware.
23. **The sinus floor** is synthetic and is given to `guardd` as lines 0.5 mm apart. Between two lines, the measured distance is up to 0.016 mm larger than the distance to the floor at 2 mm, so the cut-off can come up to 0.016 mm late. The floor is a 20 by 10 mm patch only. The same 2.0 mm margin is used for the nerve and the sinus (our assumption for both). Each run protects one structure. `guardd`'s start-up line still says "nerve points" for either file.
24. Guest timings (`ClockCycles()` in QNX) and host timings (the sender, the live view's round trip) come from different clocks. They are never added to or subtracted from each other, so there is no end-to-end figure from sensor to cut-off.

**Not done yet**

- Hardware numbers (needs a board).

## AI use

Claude Code helped write the code, tests and documents. ChatGPT did a review pass and Gemini was used for early brainstorming. The video narration is an AI clone of the developer's own voice (ElevenLabs). The safety decision in `guardd` uses no AI model.

### Case explainer (local AI, outside the safety path)

After a run, `python tools/explain.py breach` shows the guard's own lines, the same events as plain facts written by code, and then those facts in easier words from a model running on the same computer (Ollama, `gemma4:e2b`). QNX decides; the model only explains afterwards, and the protection is the same with it switched off.

- The model does not read the raw log, only the plain facts. Its text is hidden if it has a number that is not in the facts, or one of a list of wrong statements about the power. The checks cannot catch every wrong wording, so the facts stay on screen above it.
- The "What to check" sentence is fixed text, not written by the model.
- Without Ollama, or with `--no-ai`, you get the guard's lines, the facts and the fixed sentence.
