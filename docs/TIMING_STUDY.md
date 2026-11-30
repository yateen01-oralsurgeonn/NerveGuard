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
| soak | 6 | `safe`, 300 s, 300,000 packets | `guardd` alone |

**How the soak was run.** Soak run 1 ran with the other labels. Claude Code then stopped the study part way through the first attempt at run 2, because the Windows host ran low on memory. That attempt never wrote a guest report, so it is not counted (its sender log is kept in `build/study/soak-stopped/`). Runs 2 to 6 were then run one at a time (labels `soak-r2` to `soak-r6` in `BUILD_INFO.txt`, repo at `b53bd87`, `guardd.c` still `833bc70`) and filed as `soak/run_2` to `run_6`. Dropout was meant to run before the soak; its first attempt failed at the copy step (a `gfx` from the loaded runs was still closing), no run started, and it was run after the fix. No completed run was repeated or replaced.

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
| 66 (30 baseline + 30 loaded + 6 soak) | **1** (soak run 2, below) |

### 4. False stops in a long safe run

QNX guest on QEMU, emulator timings.

| | soak, 6 runs of 300 s |
|---|---|
| packets received | 1,799,108 of 1,800,000 (all 892 lost in soak run 2) |
| guard false stops | **1** of 6: soak run 2, `CUTOFF (watchdog): no input for 20 ms after seq=65221; measured silence when it fired = 21.6 ms` |
| host false stops | **1** of 6, the same event: `power: ON at seq=50, OFF at seq=65222 (watchdog)`. The host power followed the guard's cut-off. |
| largest `max_gap` | 49 (soak run 2, after the cut-off) |
| largest gap between sends (host) | 16.3 ms (soak run 2); 2.7 to 7.0 ms in the other five |

**The false stop in soak run 2, about 65 s into the run.**

- No packet was lost before the cut-off. The first lost packet is 65,382, 160 packets after it. Packet 65,222 reached the guest late, and the watchdog fired after 21.6 ms of silence. So the watchdog did what it is built to do: silence over 20 ms latches the cut-off, whatever the cause.
- A disturbance of about 1.3 s followed, after the cut-off: 892 packets lost in 73 gaps (up to 49 in a row), the slowest decisions of the whole study (14.3 ms, 12.0 ms, 11.8 ms, 9.3 ms; still under 20 ms), and a host round trip of 733 ms. The sender's own largest gap between sends was 16.3 ms, against 2.7 to 7.0 ms in the other runs, so the host was disturbed too.
- The cause is not isolated. The Windows host was short of memory at the time (1.4 GB free just after this run, 2.7 to 3.3 GB after the later runs). A host stall that holds up the emulator is the likely cause, but no measurement proves it.
- This is a false trip in the safe direction. The output went OFF and stayed OFF. A rate of false stops cannot be taken from 6 runs.

**Extra batch: 6 more safe runs with more free memory (2026-11-30).** This batch was run after the main study to test the memory guess. It is **added to** the soak above, **not a replacement**: soak run 2 stays in the table. Same `guardd.c` (`833bc70`), `safe`, 300 s each, labels `extra-r1` to `extra-r6` in `BUILD_INFO.txt`, files in `build/study/soak-extra/`. The browser and other large programs were closed. Windows free memory, read at the start and end of every run with QEMU running: 2,333 to 2,920 MB (`soak-extra/MEMORY.txt`). For comparison, it was 1,362 MB just after soak run 2. QNX guest on QEMU, emulator timings.

| | extra batch, 6 runs of 300 s |
|---|---|
| packets received | 1,800,000 of 1,800,000 |
| guard false stops | **0** of 6 |
| host false stops | **0** of 6 |
| watchdog expiries | 0 in every run |
| largest `max_gap` | 0 (no packet lost) |
| decision time, all packets | p99 17.6 us, slowest 0.73 ms, none over 1 ms |
| largest gap between sends (host) | 9.2 ms |

This is consistent with the guess that the false stop in soak run 2 came from host memory pressure. It does not prove it: one false stop in six runs and none in six more is too few to show a difference. Across all 12 safe runs of 300 s (one hour, 3.6 million packets sent), there was one false stop.

**Packet loss.** Apart from soak run 2, no packet was lost in any run (`sequence: gaps=0 lost=0 max_gap=0` in 95 of 96 reports). The one burst of loss (up to 49 in a row) came after the cut-off, during a host disturbance. It does not show what `GAP_LIMIT` should be; it shows that losses come in bursts when the host stalls.

### 5. Upper jaw: the sinus floor (added 2026-11-30)

Same `guardd.c` (`833bc70`); `guardd` is given `sinus.csv` (the synthetic sinus floor as lines 0.5 mm apart: 861 points, against 200 for the nerve). `tools/timing-study.sh <label> 30 sinus`: the tip rises from 10 mm below the floor and ends 1.0 mm from it, 5 s, 5,000 packets at 1 kHz. Two batches. Neither replaces the other. QNX guest on QEMU, emulator timings.

| | `sinus`, 30 runs, browser closed | `sinus`, 30 runs, live view + browser running |
|---|---|---|
| Windows free memory | 2,117 MB before, 2,113 MB after | not recorded |
| cut-off | proximity at packet 4445, 2.00 mm, in all 30 | proximity at 4445 in 29; **watchdog in 1** (run 21) |
| **at the cut-off packet** | median 4.9 us, **max 23.2 us** | median 6.8 us, max 37.8 us |
| all packets: p50 / p99 / max | 4.9 us / 23.1 us / 0.28 ms | 6.2 us / 55.3 us / 9.9 ms |
| packets over 1 ms | 0 | 12 (0.008 %) |
| packets over 20 ms | **0** | **0** |
| watchdog expiries | 0 | 1 run |
| packets lost | 0 | 0 |
| largest gap between sends (host) | 2.3 ms | 19.2 ms |

- **Decision time is about twice the nerve's** (median 4.9 us against 2.1 to 2.5 us), because the shape has about four times as many segments. It is still microseconds.
- **The false stop in run 21 of the second batch.** `guardd` cut off at packet 3703 after 29.3 ms of silence. No packet was lost: packet 3704 reached the guest late. The whole run was slow: mean decision 19.7 us (4.9 us normally), host round trip median 0.59 ms (0.22 ms normally). The live view server and a browser page redrawing it 50 times a second were running on the same laptop. In the first batch, with both closed, there was no false stop. Extra host load makes false trips more likely; 30 runs cannot give a rate.
- The cut-off is at 4445, not 4444 as for the nerve, because the sinus path starts from a different height and the float rounding falls one packet later. It is the same in every run.

## What this does and does not show

- **Shows:** across about 2.25 million packets in 96 runs, every cut-off that should come came where it should (60 proximity, 30 watchdog). The cut-off decision never took more than 8.3 us. No packet took more than 20 ms; the slowest took 14.3 ms, during the host disturbance in soak run 2. The watchdog fired 20.3 to 21.2 ms after the last packet. Of 66 runs with a healthy sender, 65 had no watchdog expiry and one (soak run 2) had a false stop in the safe direction. The 20 ms budget is our own assumption, not a clinical or standards figure.
- **Decision time, not response time.** It excludes the sender, the network, the guest network stack and any actuator.
- **Guest and host figures are never subtracted.** Host and guest share no clock.
- **Not a hard real-time guarantee.** Rare tail events exist (2 packets over 1 ms under load, 11 in the soak runs). On a QEMU guest these are probably caused by the host scheduling the emulator, not by QNX, but we have not isolated the cause. A hard real-time claim needs real hardware and a worst-case analysis.
- **The loaded column is not "faster because of load".** It is close to baseline. A plausible but untested reason: busy CPUs never go idle, so the guest avoids idle wake-up delays under virtualisation. Read the two columns as "similar", not as a ranking.
- **The soak is short.** Twelve runs of 300 s (one hour, main soak plus the extra batch) cannot give a false-stop rate. They show one false stop in twelve five-minute runs on this laptop. The one false stop came when the host was short of memory.

## Earlier studies (superseded)

- **v2 (2026-11-11)**, safety thread at 250 on the fixed-priority channel, before the start-up state, the supervisor, the sequence checks and the watchdog: 30 baseline + 26 loaded runs (stopped early for host memory). Cut-off decision max 12.2 us; slowest packet 9.9 ms; no packet over 20 ms; 282 of 150,000 baseline packets lost. Kept locally under `build/study-v2-2026-11-11/`.
- **v1**, default channel, so the safety thread ran at the io thread's priority (200): cut-off decision max 20.9 us baseline, 6.5 us loaded; no packet over 20 ms. Kept under `build/study-v2-2026-11-11/*-v1-inherited-prio200/`.
