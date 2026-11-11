# NerveGuard

A real-time **proximity safety monitor** on **QNX 8.0**: when a (simulated) handpiece tip comes within 2.0 mm of a (synthetic) nerve centreline, the "handpiece" is cut off and the cut-off latches. It is designed for hard-real-time use; here it is demonstrated on an emulator.

> **Simulation only.** Synthetic geometry, no patient data, not a medical device, no clinical claims.
> Timings are measured **inside a QNX 8.0 guest on QEMU**, so they are **emulator timings, not hardware timings.**

## Architecture

```
 Linux host                              QNX 8.0 guest (QEMU)
 sim/sim.py  --UDP 16-byte packets-->   io thread (SCHED_FIFO 200)
 (synthetic tool path @ 1 kHz)                 | MsgSend -> fixed-priority channel (QNX native IPC)
                                               v
                                        safety thread (SCHED_FIFO 250, stays 250 while working)
                                          distance to nerve polyline
                                          < 2.0 mm, or a non-finite reading -> latched cut-off (simulated GPIO)
                                          ClockCycles() latency log
```

QNX features used: native message passing (`MsgSend`/`MsgReceive`/`MsgReply`) on a `_NTO_CHF_FIXED_PRIORITY` channel, `SCHED_FIFO` priorities, `ClockCycles()` + `SYSPAGE` for cycle-accurate timing, `libsocket`.

**Why the fixed-priority channel matters:** by default a QNX thread receiving a message runs at the *sender's* priority. We measured it: with a default channel the safety thread ran at **200** (the io thread's priority) while handling every packet, not 250. `tools/ab-priority.sh` builds both variants; `guardd` prints the priority it actually ran at.

## Run

**Judges: see [docs/BUILD_AND_RUN.md](docs/BUILD_AND_RUN.md)** for the full build and run instructions (it lists exactly which steps we tested).

Short version, once QNX and the VM are set up (WSL2 or Ubuntu): `tools/boot-qemu.sh <image dir>`, then
- `./run.sh breach`: tool ends 1.0 mm from the nerve, cut-off expected at packet 4444
- `./run.sh safe`: tool stops 4.0 mm away, no cut-off
- `./run.sh nan`: safe path with one corrupted (non-finite) reading at packet 2500, cut-off expected there
- `./run_isolation.sh`: a CPU-saturating "renderer" crashes mid-run, cut-off must still fire

## Results (QEMU, 5000 packets at 1 kHz per run)

| scenario | cut-off | decision latency at cut-off | mean | p99 | max |
|---|---|---|---|---|---|
| breach | packet 4444, 2.00 mm | 3.4 us | 4.3 us | 34.7 us | 162 us |
| safe | none (correct) | n/a | 3.5 us | 19.8 us | 98 us |
| nan | packet 2500 (the corrupted reading) | 2.8 us | 4.4 us | 20.3 us | 319 us |

Latency = packet arrival in the guest to decision made. It excludes network and sender time.

## Isolation demo (`./run_isolation.sh`)

`qnx/gfx.c` stands in for the AR renderer: 4 threads pin all 4 guest CPUs at ordinary priority, then it **crashes with a null-pointer write (SIGSEGV)** 2 s into the 5 s procedure. `guardd` is a separate process with its own address space, so the crash cannot corrupt it (memory protection, which any protected-memory OS gives). The QNX-specific part is timing: the safety thread is `SCHED_FIFO` 250 on a fixed-priority channel, so the CPU-saturating renderer cannot delay it.

| case | gfx process | cut-off | decision latency | mean | p99 | max |
|---|---|---|---|---|---|---|
| baseline | none | packet 4444 | 1.9 us | 2.9 us | 17.5 us | 118 us |
| loaded + crash | all CPUs busy, SIGSEGV at 2 s (exit 139) | packet 4444 | 2.2 us | 3.3 us | 26.8 us | 215 us |

## Timing study

[docs/TIMING_STUDY.md](docs/TIMING_STUDY.md): about 280,000 packets over 56 runs, with and without the CPU-saturating process. No packet came near the 20 ms budget; the cut-off decision never exceeded 12.2 us. Rare 2-10 ms tail events exist, so this is behaviour on an emulator, **not** a hard-real-time guarantee.

## Known limits / not built yet
- **No input watchdog yet:** if packets stop arriving, nothing trips. UDP loss is real (one study condition received 149,718 of 150,000 packets).
- Hardware numbers (needs a board); the demo video (< 3 min).
