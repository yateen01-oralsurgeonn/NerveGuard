# Timing study

**Setup:** `tools/timing-study.sh` repeats the 5 s breach scenario (5000 packets at 1 kHz per run), analysed with `tools/analyze.py`.
**Baseline:** `guardd` alone. **Loaded:** `guardd` while `gfx` runs 4 busy threads on all 4 guest CPUs at ordinary priority (no crash).
**Latency** = packet arrival inside the QNX guest (`ClockCycles()` right after `recvfrom`) to the safety decision. It excludes the network hop and the sender.
**All numbers are QNX-on-QEMU emulator timings (KVM, WSL2 host), not hardware timings.**

## v2: safety thread verified at priority 250 (fixed-priority channel)

The loaded condition has **26 runs, not 30**: the study was stopped early because the host laptop ran low on memory.

| | baseline (30 runs) | loaded, all CPUs busy (26 runs) |
|---|---|---|
| packets received | 149,718 of 150,000 | 129,885 of 130,000 |
| p50 | 2.2 us | 1.7 us |
| p99 | 30.8 us | 9.0 us |
| p99.9 | 103.2 us | 40.3 us |
| p99.99 | 211.5 us | 117.0 us |
| max (any packet) | 1,849 us | 9,903 us |
| worst run's p99 | 71.2 us | 18.6 us |
| packets > 100 us | 169 (0.113 %) | 15 (0.012 %) |
| packets > 1 ms | 1 (0.001 %) | 4 (0.003 %) |
| packets > 20 ms (the target) | **0** | **0** |
| decision latency at the cut-off packet (seq 4444) | median 2.3 us, p95 4.9 us, **max 12.2 us** (n = 30) | median 1.7 us, p95 2.6 us, **max 3.9 us** (n = 26) |

## v1 (superseded): safety thread actually ran at 200

The first study (30 + 30 runs) used QNX's default channel, so the safety thread inherited the io thread's priority (200) while working. Results were in the same range (cut-off decision max 20.9 us baseline, 6.5 us loaded; no packet > 20 ms). Kept locally under `build/study/*-v1-inherited-prio200/` for comparison.

## What this does and does not show
- **Shows:** across about 280,000 packets, the worst packet took 9.9 ms, about half the 20 ms budget; none exceeded it. The cut-off decision itself never exceeded 12.2 us. With all CPUs saturated by a lower-priority process, typical latency was similar; the worst packet was 9.9 ms loaded against 1.8 ms baseline. The 20 ms budget is our own assumption, not a clinical or standards figure.
- **Latency here is decision time, not response time.** It excludes the sender, the network, the guest network stack and any actuator.
- **Does not show a hard real-time guarantee.** Rare tail events exist (max 2 to 10 ms, about 0.001-0.003 % of packets above 1 ms). On a QEMU guest these are probably caused by the host (WSL2/Windows scheduling the emulator), not by QNX, but we have not isolated the cause. A hard-real-time claim needs real hardware and a proper worst-case analysis.
- **The loaded case is not "faster because of load".** It looks slightly better than baseline. A plausible but **untested** explanation is that busy CPUs never go idle, so the guest avoids idle-wake-up delays under virtualisation. Treat the two columns as "similar", not as a ranking.
- **UDP loss exists** (282 of 150,000 baseline packets lost). `guardd` does not yet detect missing input; see "Known limits" in the README.
