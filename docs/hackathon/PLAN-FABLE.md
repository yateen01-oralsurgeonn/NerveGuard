# NerveGuard: merged work plan (Fable, 2026-11-16)

Inputs read: `NEXT.md`, `JUDGE-REVIEW.md`, `qnx/guardd.c`, `README.md`, `ref/chatgpt-review.md`, plus `run.sh`, `sim/sim.py` and `tools/ab-priority.sh` for facts.
Nothing was run. Every statement about behaviour below comes from reading the source, and every prediction is marked as one.

Rules for every item: simulation only, not a medical device, no clinical claims, emulator timings labelled.

## 1. What reading the code showed (neither review has these)

These change the plan, so they come first. Line numbers are in `qnx/guardd.c`.

| # | Fact | Consequence |
|---|---|---|
| A | `guardd` prints its result only after both threads end (lines 235-263). During a run it prints one "listening" line and nothing else. | A killed `guardd` leaves no `run.out` and no `latency.csv`. The "guardd still printing" shot in JUDGE-REVIEW section 4 does not match the code. F3 and the video both need a live line at each state change. |
| B | If a real-time priority cannot be set, `start_rt` prints a warning and carries on at default priority (lines 207-209). `ChannelCreate`, `ConnectAttach` and `malloc` results are not checked. | The monitor runs in a weaker state than the docs describe, with only a stderr warning. Fix inside F3: refuse to enable. |
| C | A datagram of the wrong size is dropped silently and not counted (line 189). | Malformed input is invisible. Count it inside F5. |
| D | The latency log holds 400,000 samples (`MAX_SAMPLES`), which is 400 s at 1 kHz. Later samples are dropped without a message. | A soak run must be at most 300 s per run. |
| E | The reply to the io thread already carries `tripped` and `dist` (lines 56, 168, 190). | A status feed to the host costs nothing in the safety thread: the io thread can send it after `MsgSend` returns. |
| F | The guest has 4 CPUs. A single thread at priority 225 starves nothing. Four threads at 225 also starve `sshd` and the network stack. | The F4 load must use 4 threads and must stop by itself after about 2 s, or the VM will look dead. |
| G | The cut-off removes handpiece power. It does not stop the hand. | ChatGPT's "the approaching tool visibly stops" is the wrong picture. The display should show power ON / OFF while the tip keeps moving. |

**Prediction for F4 (not verified, I cannot run it).** With the default channel, the safety thread may be left at the last sender's priority (200) while it waits. A 225 load would then hold back the watchdog timeout, and the cut-off would latch only when the load ends (about 2 s, not 20 ms). With the fixed-priority channel it should wake at 250 and latch at about 20 ms. If the measurement shows this, it is the first measured consequence of the fix and the best closing shot for the video. If both variants latch at about 20 ms, the README says there is no measured difference.

## 2. Verdict on every idea in `ref/chatgpt-review.md`

That review never ran the code. Its claims about the hackathon rules (QEMU allowed, four equal criteria) are also unchecked here: item R1 checks them.

### Its section 2 (four focus points)

| Idea | Verdict | Reason |
|---|---|---|
| Strengthen failure handling: start-up, guard crash, frozen updates | ACCEPT | Same as F3 + F5. |
| Repeat measurements on the final build, labelled emulator decision times | ACCEPT | Same as F2. |
| Clear demonstration video | ACCEPT | Required for entry; week 4. |
| Finish submission requirements before hardware or new features | ACCEPT | Matches the NEXT.md checklist. |

### 3.1 Guard handles its own failure

| Idea | Verdict | Reason |
|---|---|---|
| Start with the tool disabled | ACCEPT | F3. Today the watchdog is armed only by the first packet (line 125). |
| Enable only after valid geometry and a healthy stream | ACCEPT | F3: enable after 50 valid in-sequence packets; reject non-finite nerve points. |
| Supervisor watches process exit | ACCEPT | F3. |
| Supervisor watches a heartbeat (hang detection) | LATER | A second IPC path costs about 3 h; the host-side "no fresh status means power off" rule in S1 covers a hang for the demo. Listed as a known limit. |
| Supervisor owns the enable output | ACCEPT | In reduced form: the supervisor prints the final output state; the host treats power as ON only while fresh "enabled" statuses arrive. |
| Latch across guard restart, explicit reset | REJECT | The supervisor never restarts `guardd`, so there is nothing to keep latched. One README line says so. |
| Document that a supervisor on the same computer is not an independent hardware circuit | ACCEPT | One "Known limits" line, in D1. |

### 3.2 Old data that looks normal

| Idea | Verdict | Reason |
|---|---|---|
| Repeated or backward sequence numbers | ACCEPT | F5. |
| Stale samples (age of data) | REJECT | Needs a clock shared by host and guest. Sequence checks plus the watchdog cover the demo. |
| Missing packets with a documented tolerance | ACCEPT | F5: cut off on N consecutive lost packets, N stated in the README. |
| Malformed messages | ACCEPT | Fact C: count and report them, inside F5. |
| Invalid nerve geometry | ACCEPT | Small check in `load_nerve`, inside F3. |
| Failure to set priorities or channels | ACCEPT | Fact B: exit non-zero instead of running degraded, inside F3. |
| Test suite that injects each fault and reports the stop reason | ACCEPT | Item T1 (`tools/run-all.sh`). |
| Do not treat unchanged coordinates as a fault | ACCEPT | F5 "frozen" means a repeated sequence number, never a repeated position. |

### 3.3 Visible stop

| Idea | Verdict | Reason |
|---|---|---|
| Display with nerve, tool tip, exclusion region, distance, state, reason | ACCEPT | Cut down to a host-side live view (V1), read-only, no interaction. Fixes the "nothing visible happens" weakness for the video. |
| Data freshness and event history on the display | LATER | Nice, not needed for a 3-minute video. |
| Connect the simulated tool to the real QNX enable signal | ACCEPT | S1 status feed (fact E). |
| Show commanded movement against allowed movement | REJECT | Fact G: the cut-off removes power, it does not stop the hand. Show power ON / OFF. |
| Unplug and reconnect the display, state still correct | LATER | `run_isolation.sh` already shows a crashing display process. |
| The display must show live decisions, not a recording | ACCEPT | Constraint on V1: it draws only from the S1 event stream. |

### 3.4 What the distance means

| Idea | Verdict | Reason |
|---|---|---|
| Nerve radius, tool radius, uncertainty allowance in the model | LATER | Changes every recorded result (packet 4444, 2.00 mm) and invites clinical-sounding numbers. |
| Simulated movement during the stopping delay | REJECT | It would be a number about our own Python loop. |
| Say that distance is to the centreline, and that 2 mm and 20 ms are our assumptions | ACCEPT | Two sentences in F1. |

### 3.5 Why QNX matters

| Idea | Verdict | Reason |
|---|---|---|
| Default against fixed-priority channel | ACCEPT | Exists (`tools/ab-priority.sh`); F4 extends it. |
| Ordinary background load | ACCEPT | Exists (`gfx`); remeasured in F2. |
| Load between the two priorities | ACCEPT | F4. |
| Guard hang scenario | LATER | Same reason as the heartbeat. |
| Input starvation scenario | ACCEPT | F4 does this as a side effect (fact F): the 225 load starves the io thread. |
| Measure the complete input chain | LATER | Guest-side timing of the network stack is out of reach. S1 gives one honest substitute: send-to-status round trip on the host clock only. |
| Report honestly if the two channels behave the same | ACCEPT | Already the rule in F4. |

### 3.6 Trustworthy measurements

| Idea | Verdict | Reason |
|---|---|---|
| Repeat the study after the final changes | ACCEPT | F2b. |
| Decision time as its own figure | ACCEPT | Already measured. |
| Output acknowledgement time | ACCEPT | S1 round trip, host clock, labelled "includes QEMU user networking". |
| Simulated stopping time | REJECT | No physical meaning in this simulation. |
| Fault-detection time | ACCEPT | Watchdog silence is already printed (`wd_gap_ms`); F4 adds it under load. Kill-detection time is LATER. |
| Comparable timestamps or stated clock uncertainty | ACCEPT | One sentence: guest figures use `ClockCycles`, the round trip uses the host clock, the two are never subtracted. |
| Repeated runs, worst case, packet loss, long safe runs counting unexpected stops | ACCEPT | F2b: 30 + 30 runs plus a 6 x 300 s safe soak (fact D). |
| Preserve the exact build and configuration | ACCEPT | F2b writes the git commit, `qcc` version and QEMU command into the study output. |

### 3.7 Easy to evaluate

| Idea | Verdict | Reason |
|---|---|---|
| One command that runs all scenarios and prints expected against observed | ACCEPT | T1. It is also the mechanical check for F3, F5 and S1. |
| "No input at start stays disabled" scenario | ACCEPT | F3 `idle` scenario. |
| "Guard restarts after a fault" scenario | REJECT | No restart exists. |
| "Invalid configuration refuses to enable" scenario | ACCEPT | F3 `badnerve` scenario. |
| Geometry checks at known distances | ACCEPT | G1: Python recomputes every distance in `latency_*.csv`. |
| Test the install steps on a fresh environment | REJECT | The QNX licence is per user and activation already cost days. BUILD_AND_RUN keeps its "which steps we tested" list. |

### 3.8 Video and later

| Idea | Verdict | Reason |
|---|---|---|
| Six-beat video: motivation, safe, breach with visible stop, display crash, guard killed, results and limits | ACCEPT | Merge into the existing storyboard in week 4. Beat 5 depends on F3. |
| Keep "synthetic data, simulation" visible throughout | ACCEPT | Already the standing rule. |
| Physical indicator or bench actuator | REJECT | QEMU cannot drive one; no board; no time. |
| Postpone AI features, real scans, augmented reality | ACCEPT | All cut. |

## 3. Ranked work list

Time budget assumed: 15 evenings x 2 h = 30 h between 16 Nov and 6 Dec. Planned work is 20.5 h. The other 9.5 h is reserve for QNX and WSL surprises.

"Hours" is your evening time for the whole item. "Machine" is the part of it that needs your WSL + QEMU.
Order is value per hour, adjusted so that each item's check exists before the item that needs it.

| Rank | Item | Model | Hours | Machine | Done when (mechanical) |
|---|---|---|---|---|---|
| 1 | **F1. Doc wording + LICENSE.** NEXT.md F1, plus two sentences: distance is to the centreline, not surface clearance; 2 mm and 20 ms are our own assumptions. | Haiku | 0.5 | No | `grep -rE "designed for hard-real-time use\|came near\|nothing approached\|cannot delay it\|Behaviour is the same" README.md docs/*.md` prints nothing. `grep -c "our own assumption" README.md` is at least 1. `LICENSE` exists at the repo root. |
| 2 | **R1. Check the rules page.** Confirm on qnx.devpost.com: QEMU allowed, judging criteria, video limit, where the tutorial bonus must be published. Write the answers into NEXT.md section 3. | Haiku | 0.25 | No | NEXT.md has a "Rules checked 2026-11-xx" line with four answers and the page URL for each. |
| 3 | **F2a. Rerun the study on today's build.** NEXT.md F2 as written. Cheap insurance: if later items slip, the published numbers still include the watchdog. | Haiku | 0.75 | Yes (0.5) | `docs/TIMING_STUDY.md` contains "30 + 30", "includes the watchdog" and a watchdog expiry count. `grep -c "predates the watchdog" README.md` is 0. |
| 4 | **T1. `tools/run-all.sh`.** Runs breach, safe, nan, dropout and isolation; compares each result line with an expected pattern; prints one PASS/FAIL row per scenario; saves every output under `build/all/`. | Sonnet | 1.5 | Yes (0.5) | `bash tools/run-all.sh; echo $?` prints `5/5 PASS` and `0`. Editing one expected pattern to a wrong value makes it print `FAIL` and exit 1. |
| 5 | **F3. Fail-safe on death and at start.** New `qnx/guardsup.c` starts `guardd` and waits for it. `guardd` starts disabled and enables after 50 valid in-sequence packets. It exits non-zero if a priority, the channel, or the nerve file is invalid (fact B). It writes one stderr line at each state change (fact A). New scenarios: `kill`, `idle`, `badnerve`. | Sonnet | 3 | Yes (1) | `./run.sh kill` prints `CUTOFF (guardd exited)`. `./run.sh idle` prints `ENABLE: never enabled`. `./run.sh badnerve` prints `REFUSED: invalid nerve file` and the exit status is not 0. `./run.sh breach` still latches at `seq=4444`. `run-all.sh` prints `8/8 PASS`. README has one row per new scenario. |
| 6 | **F5. Sequence checks.** Count gaps; cut off on N consecutive lost packets (N in the README) or a repeated or backward sequence number; count wrong-size datagrams (fact C). New scenarios: `gap`, `frozen`. | Sonnet | 2 | Yes (0.5) | `./run.sh gap` prints `CUTOFF (sequence gap)`. `./run.sh frozen` prints `CUTOFF (repeated sequence)`. `./run.sh safe` prints `CUTOFF: not triggered` and a `gaps=` count. `run-all.sh` prints `10/10 PASS`. `grep -c "Single lost packets are not detected" README.md` is 0. |
| 7 | **F4. Load at priority 225, both channel variants.** Load: 4 threads, SCHED_FIFO 225, starts after packet 1000, stops by itself after 2 s (fact F). New `tools/ab-midprio.sh` saves `build/ab225/fp0.out` and `fp1.out`. Record for each: latched or not, at which packet, reason, measured silence. | Sonnet | 2.5 | Yes (1) | Both files exist and each has a `CUTOFF` line. README has a two-row table (default, fixed-priority) with packet, reason and silence in ms copied from those files. The "Why the fixed-priority channel matters" paragraph states the measured difference, or contains "no measured difference". |
| 8 | **S1. Status feed and power state.** The io thread sends (seq, enabled, distance) back to the sender after each `MsgSend` (fact E). `sim.py` holds power ON only while an "enabled" status newer than 20 ms exists, writes `build/events_<mode>.jsonl`, and prints the host-clock round trip. First 30 minutes: prove that replies come back through the QEMU port forward; if they do not, stop and report. | Sonnet | 3 | Yes (1) | `events_breach.jsonl` has exactly one `power_off` event before the end marker, reason `proximity`, seq from 4444 to 4494. `events_safe.jsonl` has none before the end marker. `./run.sh breach` prints a `round trip` line labelled `host clock, QEMU user networking`. `run-all.sh` still prints `10/10 PASS`. |
| 9 | **V1. Live view.** `sim/view.py` draws the nerve, the 2 mm region, the moving tip, the distance, and POWER ON / OFF with the reason, from the S1 event stream only. Permanent caption: "Simulation only. QEMU emulator timings." | Sonnet | 3 | Yes (0.5) | `python3 sim/view.py --replay build/events_breach.jsonl --check` exits 0 and prints `final: POWER OFF (proximity) seq=4444`. The same command on `events_safe.jsonl` prints `final: POWER ON`. `grep -c "Simulation only" sim/view.py` is at least 1. |
| 10 | **G1. Geometry cross-check.** `tools/check-dist.py` rebuilds the tool path from `sim.py`, recomputes each distance and compares it with the `dist_mm` column. Added to `run-all.sh`. | Haiku | 1 | No (uses saved CSVs) | `python3 tools/check-dist.py build/latency_safe.csv build/latency_breach.csv` exits 0 and prints `max error` of 0.002 mm or less. |
| 11 | **F2b. Final study + soak.** After the last code change: 30 baseline + 30 loaded runs, then 6 safe runs of 300 s. Output records the git commit, `qcc` version and QEMU command. Replace the tables in TIMING_STUDY.md and README. | Haiku | 1.5 | Yes (1.25) | `build/study/BUILD_INFO.txt` holds a commit hash equal to `git log -1 --format=%h -- qnx/guardd.c`. TIMING_STUDY.md reports 60 runs, the soak packet count and the number of unexpected cut-offs in the soak. |
| 12 | **D1. Final doc pass.** README and BUILD_AND_RUN list every scenario with its expected line. "Known limits" gains: supervisor shares the computer; a hung `guardd` is not detected inside QNX; guest and host clocks are never subtracted. | Sonnet | 1 | No | Every scenario name in `run-all.sh` appears in README.md and in docs/BUILD_AND_RUN.md (loop with `grep -q`). The F1 grep still prints nothing. |

Total: 20.5 h, of which about 7.25 h on your machine.

### Calendar

| Week | Dates | Items | Hours |
|---|---|---|---|
| 1 | 16 to 22 Nov | F1, R1, F2a, T1, F3 | 6 |
| 2 | 23 to 29 Nov | F5, F4, S1 | 7.5 |
| 3 | 30 Nov to 6 Dec | V1, G1, F2b, D1. **Code freeze 6 Dec.** | 6.5 |
| 4 | 7 to 15 Dec | Video, Devpost, checklist. No code. | see below |

### Week 4 (not in the 20.5 h)

1. Recording guide from the storyboard plus the six beats (Sonnet, 1 h). You record screen and voice.
2. Devpost story, NEXT.md section 2 (Sonnet, 1.5 h). You review the "Inspiration" wording.
3. Checklist: licence in GitHub About, repo public, YouTube public and under 3 minutes.
4. Submit by the evening of 14 Dec IST. The deadline is 00:30 IST on 16 Dec; do not use the last day.

### If the plan slips, drop in this order

1. **V1.** Record the terminal instead: S1 already prints the power state live.
2. **G1.** Nothing depends on it.
3. **S1.** The video then uses the F3 state-change lines from `guardd`.
4. **F4.** README keeps the sentence "the fixed-priority channel has no measured consequence yet".

Never drop F1, T1, F3, F5 or F2b. F2b must always be the last thing run before the freeze.

## 4. Cut, and why

| Cut | Why |
|---|---|
| Heartbeat and hung-guard detection inside QNX | About 3 h for a case the video does not show. Stated as a limit. |
| Latch kept across a guard restart, reset command | The supervisor never restarts the guard. |
| Stale-sample age checks | No shared clock between host and guest. |
| Nerve radius, tool radius, uncertainty model | Reopens every recorded number and pulls toward clinical claims. |
| Simulated stopping distance and stopping time | No physical meaning here. |
| Timing of the full input chain inside the guest | Not measurable with the tools at hand; replaced by the host round trip in S1. |
| Display reconnect test, event history, freshness readout | Polish beyond a 3-minute video. |
| Fresh-machine install test | Licence activation risk is larger than the benefit. |
| Physical indicator, bench actuator, real board | Emulator-only entry. |
| AI features, real scans, augmented reality | Outside the project's claim. |
| NEXT.md section 1 (last 4 loaded runs) | Replaced by F2a. |
| Tutorial bonus (NEXT.md section 3) | Optional. Do it in week 4 only if the video and Devpost are finished by 12 Dec (Sonnet, 2 h); R1 decides where it must be published. |

## 5. Decisions needed from you

1. **Licence:** MIT or Apache-2.0. F1 uses MIT unless you say otherwise.
2. **Evenings:** the plan assumes 15 evenings of 2 h. If you have fewer, apply the drop order above from the start.
