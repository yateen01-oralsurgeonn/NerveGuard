# Timing study: 30 runs x 2 conditions

**Setup:** `tools/timing-study.sh` (30 runs of the 5 s breach scenario, 5000 packets at 1 kHz each = 150,000 packets per condition), analysed with `tools/analyze.py`.
**Baseline:** `guardd` alone. **Loaded:** `guardd` while `gfx` runs 4 busy threads on all 4 guest CPUs at ordinary priority.
**Latency** = packet arrival inside the QNX guest (`ClockCycles()` right after `recvfrom`) to the safety decision. It excludes the network hop and the sender.
**All numbers are QNX-on-QEMU emulator timings (KVM, WSL2 host), not hardware timings.**

| | baseline | loaded (all CPUs busy) |
|---|---|---|
| packets | 150,000 | 150,000 |
| p50 | 3.8 us | 2.4 us |
| p99 | 34.2 us | 15.8 us |
| p99.9 | 133.7 us | 79.4 us |
| p99.99 | 323.7 us | 408.3 us |
| max (any packet) | 5,228 us | 8,787 us |
| worst run's p99 | 68.4 us | 47.5 us |
| packets > 100 us | 297 (0.198 %) | 89 (0.059 %) |
| packets > 1 ms | 5 (0.003 %) | 4 (0.003 %) |
| packets > 20 ms (the target) | **0** | **0** |
| decision latency at the cut-off packet (seq 4444), n = 30 | median 4.1 us, p95 19.4 us, **max 20.9 us** | median 2.8 us, p95 4.7 us, **max 6.5 us** |

## What this does and does not show
- **Shows:** in 300,000 packets across 60 runs, nothing approached the 20 ms budget, and the cut-off decision itself never exceeded 21 us. The behaviour is the same with all CPUs saturated by a lower-priority process.
- **Does not show a hard real-time guarantee.** Rare tail events exist (max 5 to 9 ms, about 0.003 % of packets above 1 ms). On a QEMU guest those are probably caused by the host (WSL2/Windows scheduling the emulator), not by QNX, but we have not isolated the cause. A hard-real-time claim needs real hardware and a proper worst-case analysis.
- **The loaded case is not "faster because of load".** It looks slightly better than baseline. A plausible but **untested** explanation is that busy CPUs never go idle, so the guest avoids idle-wake-up delays under virtualisation. Treat the two columns as "similar", not as a ranking.
- The measured quantity excludes the UDP path; end-to-end latency from a real sensor would be larger.
