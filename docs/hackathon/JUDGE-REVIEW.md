# Judge review (2026-11-15)

From the four docs only; source not read. Keep everywhere: simulation only, not a medical device, no clinical claims.

## 1. Score: 6/10

Honest docs, real QNX IPC and the priority-inheritance lesson carry it. **It would lose because nothing physical happens:** the headline number is a ~2 us distance calculation on an emulator, ending in a simulated GPIO, with no video yet. An entry on a real board that stops a real motor beats it.

## 2. Safety-design gaps

| Gap | Action |
|---|---|
| **If `guardd` dies, nothing asserts the cut-off.** | Code: supervisor that latches cut-off on `guardd` exit, plus a `kill` scenario. |
| **Starts enabled.** The watchdog is "armed by the first packet", so no input ever means no trip. | Code: start latched-off until a valid stream is seen. Or limitation. |
| **The chain runs at 200, not 250.** The safety thread is fed by the io thread (200), which is fed by the network stack (priority not stated). Only the watchdog covers a starved input path. | Docs. |
| **The fixed-priority channel has no measured consequence.** v1 at 200 gave "the same range"; `gfx` runs at ordinary priority, so 200 would beat it too. | Code: A/B with a load between 200 and 250. If no difference, say so. |
| **Watchdog exceeds its own budget.** It tripped 20.3 ms after the last packet against a 20 ms target, and the 20 ms figure has no stated source. | Docs: state the budget's origin, or set the watchdog below it. |
| **Frozen input passes.** A sender repeating the last position defeats the watchdog; lost packets are not detected. | Code: sequence checks. Limitation until then. |
| **Latency excludes most of the path:** sender, network, guest network stack, 1 ms sampling, actuator. | Docs: call it "decision time", never "response time". |
| **Timing study predates the watchdog; the results tables are single runs; loaded is n = 26.** | Rerun. |
| Not proven: worst case, hardware behaviour, cause of the 2 to 10 ms tails, watchdog false-trip rate. | Limitation. |

## 3. Overstated claims

- "It is designed for hard-real-time use" → "It uses QNX's hard-real-time mechanisms; no worst-case analysis has been done."
- "No packet came near the 20 ms budget" and "nothing approached the 20 ms budget" → "The worst packet took 9.9 ms, about half the 20 ms budget; none exceeded it."
- "so the CPU-saturating renderer cannot delay it" → "so the renderer should not be able to preempt it; in our one loaded run the max rose from 118 us to 215 us."
- "Behaviour is the same with all CPUs saturated" → "Typical latency was similar; the worst packet was 9.9 ms loaded against 1.8 ms baseline."
- "20 ms is a design choice matching the latency budget" → add "the budget is our own assumption, not a clinical or standards figure."

## 4. Strongest 30 seconds

The isolation run, split screen, no cuts.

- Left: `gfx` pinning all four CPUs, then `SIGSEGV`, exit 139.
- Right: `guardd` still printing, then `CUTOFF (proximity): latched at seq=4444`.
- Last five seconds: `200..200` beside `250..250`, voice-over: "QNX ran our safety thread at the wrong priority until we fixed the channel."
- Caption throughout: "QEMU emulator timings. Simulation only."

If fix 4 below shows a real difference, show that instead.

## 5. Top 5 fixes before 15 Dec (best score per hour first)

1. **Doc wording (30 min).** Apply section 3, add the "chain runs at 200" and "decision time" notes, add a LICENSE file.
2. **Rerun the timing study on the watchdog build (1 h, mostly his machine).** 30 + 30 runs; report watchdog expiries across all runs as the first false-trip figure; replace the tables.
3. **Fail-safe on death and at start (2 h).** Supervisor latches cut-off when `guardd` exits; start latched-off; `./run.sh kill` scenario; one README row.
4. **Mid-priority load A/B (2 h).** Run a load at priority 225 against both channel variants. Outcome unknown: report it either way.
5. **Sequence checks (2 h).** Cut off on N consecutive lost packets or a repeated sequence number; `gap` and `frozen` scenarios.

The video is not listed because it is not optional: without it there is no entry.
