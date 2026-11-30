# Timing study

**All numbers are QNX guest on QEMU, emulator timings (KVM, WSL2 host), not hardware timings.**

## Final study (F2b, 2026-11-30)

**Build.** `guardd.c` at commit `833bc70` (the final safety code: start-up state, supervisor, sequence checks, watchdog, `/dev/nerveguard`). Compiler `qcc` gcc 12.2.0 for `ntox86_64`, guest QNX 8.0.0, QEMU with KVM, 4 CPUs, 2 GB. Details for every condition are in `build/study/BUILD_INFO.txt`. Baseline, loaded and soak ran with `tools/timing-study.sh` at `ed0a65d`. Dropout ran at `d961f70`, which adds one line to that script (stop `gfx` before copying the builds); `guardd.c` is the same. `BUILD_INFO.txt` counts one changed file under `sim/`: `sim/view.html`, line endings only (Windows checkout), not used by the study.

**Conditions.**

| Label | Runs | Each run | What runs in the guest |
|---|---|---|---|
| baseline | 30 | `breach`, 5 s, 5,000 packets at 1 kHz | `guardd` alone |
| loaded | 30 | `breach`, 5 s | `guardd` and `gfx`: 4 busy threads on all 4 CPUs at ordinary priority (no crash) |
| dropout | 30 | `dropout`, 5 s (sender silent for 200 ms after packet 2499) | `guardd` alone |
| soak | **1** (of 6 planned) | `safe`, 300 s, 300,000 packets | `guardd` alone |

**The soak is one run, not six.** Claude Code stopped the study during soak run 2 because the Windows host ran low on memory. Run 2 is incomplete and is not counted (its sender log is kept in `build/study/soak-stopped/`). One run of 300 s is the smallest soak that DEMO-SPEC 3.2 accepts. Dropout was meant to run before the soak; its first attempt failed at the copy step (a `gfx` from the loaded runs was still closing), no run started, and it was run after the fix. No run was repeated or replaced.

### 1. Decision time (packet arrival in the guest to decision)

Decision time = `ClockCycles()` right after `recvfrom` in the guest to the safety decision. It excludes the sender, the network, the guest network stack and any actuator. QNX guest on QEMU, emulator timings.

| | baseline (30 runs) | loaded, all CPUs busy (30 runs) |
|---|---|---|
| packets received | 150,000 of 150,000 | 150,000 of 150,000 |
| cut-off | proximity at packet 4444, 2.00 mm, in all 30 | proximity at packet 4444, 2.00 mm, in all 30 |
| **at the cut-off packet** | median 2.5 us, **max 8.3 us** | median 2.1 us, **max 3.9 us** |
| all packets: p50 | 2.3 us | 2.0 us |
| all packets: p99 | 19.8 us | 9.8 us |
| all packets: max | 456.5 us | 1,632.1 us |
| packets over 1 ms | 0 | 2 (0.001 %) |
| **packets over 20 ms** | **0** | **0** |

### 2. Fault-detection time (silence before the watchdog cut-off)

Measured in the guest with `ClockCycles()`: the silence since the last packet when the 20 ms watchdog fired. This is detection of silence only. Detection of a killed `guardd` is not measured. QNX guest on QEMU, emulator timings.

| runs | cut-off by watchdog after packet 2499 | min | median | max |
|---|---|---|---|---|
| 30 | 30 of 30 | 20.3 ms | 20.7 ms | 21.2 ms |

### 3. Watchdog expiries with a healthy sender

QNX guest on QEMU, emulator timings.

| runs | runs with at least one expiry |
|---|---|
| 61 (30 baseline + 30 loaded + 1 soak) | **0** |

### 4. False stops in a long safe run

QNX guest on QEMU, emulator timings.

| | soak, 1 run of 300 s |
|---|---|
| packets received | 300,000 of 300,000 |
| guard false stops | **0** of 1 (`CUTOFF: not triggered`, `watchdog (20 ms): 0 expiry(ies)`) |
| host false stops (the `FRESH_MS` rule) | **0** of 1 (`power: ON at seq=50, still ON at end`) |
| largest `max_gap` | 0 (no packet lost) |
| largest gap between sends (host) | 7.0 ms |

**No packet was lost in any of the 91 runs** (`sequence: gaps=0 lost=0 max_gap=0` in every report). So the `GAP_LIMIT` = 5 rule still has no measured gap behind it.

## What this does and does not show

- **Shows:** across 750,000 packets in 91 runs, every cut-off came where it should (60 proximity, 30 watchdog), and no healthy run had a watchdog expiry or a false stop. The cut-off decision never took more than 8.3 us. The slowest packet of all took 1.6 ms, under the 20 ms budget. The watchdog fired 20.3 to 21.2 ms after the last packet. The 20 ms budget is our own assumption, not a clinical or standards figure.
- **Decision time, not response time.** It excludes the sender, the network, the guest network stack and any actuator.
- **Guest and host figures are never subtracted.** Host and guest share no clock.
- **Not a hard real-time guarantee.** Rare tail events exist (2 packets over 1 ms under load). On a QEMU guest these are probably caused by the host scheduling the emulator, not by QNX, but we have not isolated the cause. A hard real-time claim needs real hardware and a worst-case analysis.
- **The loaded column is not "faster because of load".** It is close to baseline. A plausible but untested reason: busy CPUs never go idle, so the guest avoids idle wake-up delays under virtualisation. Read the two columns as "similar", not as a ranking.
- **The soak is short.** One 300 s run cannot give a false-stop rate. It shows only that one five-minute safe run had none.

## Earlier studies (superseded)

- **v2 (2026-11-11)**, safety thread at 250 on the fixed-priority channel, before the start-up state, the supervisor, the sequence checks and the watchdog: 30 baseline + 26 loaded runs (stopped early for host memory). Cut-off decision max 12.2 us; slowest packet 9.9 ms; no packet over 20 ms; 282 of 150,000 baseline packets lost. Kept locally under `build/study-v2-2026-11-11/`.
- **v1**, default channel, so the safety thread ran at the io thread's priority (200): cut-off decision max 20.9 us baseline, 6.5 us loaded; no packet over 20 ms. Kept under `build/study-v2-2026-11-11/*-v1-inherited-prio200/`.
