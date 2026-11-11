# NerveGuard

A hard-real-time **proximity safety monitor** simulated on **QNX 8.0**: when a (simulated) handpiece tip comes within 2.0 mm of a (synthetic) nerve centreline, the "handpiece" is cut off and the cut-off latches.

> **Simulation only.** Synthetic geometry, no patient data, not a medical device, no clinical claims.
> Timings are measured **inside a QNX 8.0 guest on QEMU**, so they are **emulator timings, not hardware timings.**

## Architecture

```
 Linux host                              QNX 8.0 guest (QEMU)
 sim/sim.py  --UDP 16-byte packets-->   io thread (SCHED_FIFO 200)
 (synthetic tool path @ 1 kHz)                 | MsgSend / MsgReceive (QNX native IPC)
                                               v
                                        safety thread (SCHED_FIFO 250)
                                          distance to nerve polyline
                                          < 2.0 mm -> latched cut-off (simulated GPIO)
                                          ClockCycles() latency log
```

QNX features used: native message passing (`MsgSend`/`MsgReceive`/`MsgReply`), `SCHED_FIFO` priorities, `ClockCycles()` + `SYSPAGE` for cycle-accurate timing, `libsocket`.

## Run

**Judges: see [docs/BUILD_AND_RUN.md](docs/BUILD_AND_RUN.md)** for the full, tested build and run instructions (QNX SDP 8.0, QEMU quick-start image, scripts).

Short version, once QNX and the VM are set up (WSL2 or Ubuntu):

1. Boot the QNX QEMU image with SSH forwarded to host port 2222 and UDP 5005.
2. `./run.sh breach` (tool ends 1.0 mm from the nerve: cut-off expected) or `./run.sh safe` (stops 4.0 mm away: no cut-off).

`run.sh` builds `qnx/guardd.c` with `qcc -Vgcc_ntox86_64 ... -lm -lsocket`, copies it to the guest, runs it as root (for real-time priorities), streams the simulated path, and fetches `build/latency_<scenario>.csv`.

## First results (QEMU, 5000 packets at 1 kHz)

| scenario | cut-off | packets | mean | p99 | max |
|---|---|---|---|---|---|
| breach | at packet 4444, 2.00 mm | 5000 | 5.2 us | 18.8 us | 9466 us (one emulator/host scheduling spike) |
| safe | none | 5000 | 3.5 us | 18.4 us | 166 us |

Latency = packet arrival in the guest to decision made. It excludes network and sender time. The worst-case spikes show why real hardware numbers would matter.

## Isolation demo (`./run_isolation.sh`)

`qnx/gfx.c` stands in for the AR renderer: 4 threads pin all 4 guest CPUs at ordinary priority, then it **crashes with a null-pointer write (SIGSEGV)** 2 s into the 5 s procedure. `guardd` is a separate process, so on QNX's microkernel the crash cannot reach it.

| case | gfx process | cut-off | decision latency | packets | mean | p99 | max |
|---|---|---|---|---|---|---|---|
| baseline | none | seq 4444, 2.00 mm | 3.5 us | 5000 | 13.1 us | 89.6 us | 2128 us |
| loaded + crash | all CPUs busy, SIGSEGV at 2 s (exit 139) | seq 4444, 2.00 mm | 14.6 us | 5000 | 11.4 us | 68.7 us | 1646 us |

The cut-off fires at the same packet with and without the load and the crash. Run-to-run variation on QEMU is large (the baseline mean was 5.2 us in the first run and 13.1 us here), so these numbers show *behaviour*, not a latency guarantee. All timings are **emulator timings**.

## 30-run timing study

[docs/TIMING_STUDY.md](docs/TIMING_STUDY.md): 150,000 packets per condition, with and without a CPU-saturating graphics process. No packet came near the 20 ms budget; the cut-off decision never exceeded 21 us. Rare 5-9 ms tail events exist, so this is behaviour on an emulator, **not** a hard-real-time guarantee.

## Not built yet
Hardware numbers (needs a board) and the demo video (< 3 min).
