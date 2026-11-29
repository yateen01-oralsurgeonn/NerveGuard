# NerveGuard: remaining work (handoff brief, 2026-11-11)

Read THIS file first in a new session; do not re-read the whole history. Code repo: `Desktop\NerveGuard`
(private github.com/yateen01-oralsurgeonn/NerveGuard, public before 15 Dec). Its README.md, docs/BUILD_AND_RUN.md and
docs/TIMING_STUDY.md hold all facts and numbers. Deadline: 15 Dec 2026 2:00 pm EST (= 00:30 IST 16 Dec). Category: Robotics & Medical.

## 0. Judge-review fixes (added 2026-11-15, do these first, in this order)
Source: `docs/hackathon/JUDGE-REVIEW.md` (score 6/10; reasons and honest wordings are there). Each is sized for Sonnet in one session.
Rule for all five: simulation only, not a medical device, no clinical claims; emulator timings labelled.

- [x] **F1. Doc wording + LICENSE (30 min).** *Done 2026-11-29 on `fable-safety`: MIT LICENSE, TIMING_STUDY "Shows" line reworded, "decision time" notes. Set the licence in GitHub About after the merge.* Apply the six rewordings in JUDGE-REVIEW section 3 to README.md and docs/TIMING_STUDY.md. Add two README notes: the input chain runs at 200 (io thread) so only the watchdog covers a starved input path; "latency" is decision time, not response time. State where the 20 ms budget comes from (our own assumption). Add a LICENSE file (MIT or Apache-2.0: his choice).
  **Done when:** searching README.md and docs/ finds none of "designed for hard-real-time use", "came near", "nothing approached", "cannot delay it", "Behaviour is the same"; LICENSE exists at the repo root.
- [ ] **F2. Rerun the timing study on the watchdog build (1 h, mostly his machine).** `bash tools/timing-study.sh baseline 30` and `loaded 30`, then `python3 tools/analyze.py build/study/baseline build/study/loaded`. Also count watchdog expiries across all 60 runs. Replace the tables in docs/TIMING_STUDY.md and the README summary. This replaces item 1 below.
  **Done when:** TIMING_STUDY.md shows 30 + 30 runs, says the build includes the watchdog, and reports the watchdog expiry count; the README line "The timing study predates the watchdog" is removed.
- [x] **F3. Fail-safe on `guardd` death and at start (2 h).** *Done: `tools/verify.sh` printed `10/10 PASS` on QNX on 2026-11-29; isolation and ab-priority also as expected.* A supervisor process latches the cut-off when `guardd` exits for any reason. `guardd` starts latched-off and only enables after a valid input stream is seen. Add a `./run.sh kill` scenario that kills `guardd` mid-run.
  **Done when:** `./run.sh kill` prints a cut-off with reason "guardd exited"; `guardd` started with no sender reports the cut-off state as latched; breach, safe, nan and dropout still give their expected lines from BUILD_AND_RUN.md; README has a row for the new scenario.
- [x] **F4. Mid-priority load A/B (2 h).** *Done 2026-11-29 (`tools/ab-midprio.sh`, `qnx/load225.c`, branch `f4-midprio`): default channel cut off 1,999.5 / 1,999.4 ms after input stopped; fixed-priority 20.3 / 20.7 ms. Fable's prediction confirmed; README table added. This is the video's closing shot and the "Best Use of QNX-specific Technologies" case.* Run a CPU load at SCHED_FIFO 225 (between the io thread at 200 and the safety thread at 250) against both channel variants from `tools/ab-priority.sh`. Record for each: did the cut-off latch, at which packet, and why. The outcome is unknown: report it either way.
  **Done when:** README has a two-row table (default channel, fixed-priority channel) with measured results, and the "Why the fixed-priority channel matters" paragraph matches what was measured. If there is no difference, the paragraph says so.
- [x] **F5. Sequence checks (2 h).** *Done: `10/10 PASS` on QNX on 2026-11-29.* Count sequence gaps; cut off on N consecutive lost packets or a repeated sequence number (frozen sender). Add `./run.sh gap` and `./run.sh frozen`.
  **Done when:** both new scenarios print a cut-off with their own reason; `./run.sh safe` still prints `CUTOFF: not triggered` and reports the gap count; the README "Known limits" line about undetected lost packets is updated.

After F3 to F5, rerun F2's study once so the published numbers match the final build.

- [x] **S1 + V1. Status feed and live view (DEMO-SPEC section 1).** *Done 2026-11-29 on branch `v1-view` (2a4c2f6 + docs). Run on QNX: status return path works (5000 of 5000 statuses); breach -> `power: ... OFF at seq=4444 (proximity)`; kill -> `no fresh status`; `verify.sh` still 10/10 PASS. Not merged yet.* Next for the video: `tools/clip-isolation.sh` (DEMO-SPEC 4.2) or type the three commands by hand.
- [x] **R2. `/dev/nerveguard` resource manager** (added 2026-11-29 after the rival scan: three medical rivals have one, and the QNX-specific bonus names resource managers). Read-only status file; `tools/dev-status.sh`; on QNX: STARTUP -> ENABLED -> CUTOFF (proximity), write refused, file gone after exit; `verify.sh` 10/10, ab-priority 200 vs 250 unchanged.
- Rules (2026-11-29) make "Design" a quarter of the score, so V1 is no longer first to drop. New drop order: G1, then F4.

## 1. Last 4 loaded timing runs (optional, ~0 tokens: he runs it)
Close Chrome/other heavy apps first (the earlier run was stopped at ~2 GB free RAM). VM must be up (`tools/boot-qemu.sh`).
In a WSL terminal as dr_yatin:
```
cd "/mnt/c/Users/Dr Yatin/Desktop/NerveGuard"
bash tools/timing-study.sh loaded 30          # redoes all 30 loaded runs (~5 min), overwrites the 26
python3 tools/analyze.py build/study/baseline build/study/loaded
```
Then a session only needs to paste the new "loaded" numbers into docs/TIMING_STUDY.md + README (one small edit). Skipping it is fine: the docs already say n = 26 honestly.

## 2. Devpost write-up (cheap: Sonnet, one session)
Devpost "Story" sections: Inspiration / What it does / How we built it / Challenges / Accomplishments / What we learned / What's next.
Build it ONLY from README.md + docs/*.md + the storyboard. Must keep:
- Simulation only, synthetic data, not a medical device, no clinical claims; emulator timings labelled everywhere.
- Challenges = the real ones: QNX licence activation/stale metadata; KVM + WSL; the priority-inheritance bug (safety thread really at 200 until `_NTO_CHF_FIXED_PRIORITY`, proven by tools/ab-priority.sh); NaN fail-dangerous bug; adding the 20 ms watchdog after seeing UDP loss.
- Built with: QNX SDP 8.0, QEMU, C, Python, MsgSend/MsgReceive, SCHED_FIFO, TimerTimeout, ClockCycles.
- Also required on Devpost: public repo link, OSS licence in repo About (NOT ADDED YET: pick MIT or Apache-2.0), YouTube link (< 3 min), build/run instructions (= docs/BUILD_AND_RUN.md).
Dr. Yatin reviews the clinical wording ("Inspiration") himself.

## 3. Best Codelab/Tutorial bonus (cheap: Sonnet, one session)
Any QNX 8.0 tutorial written in the hackathon period; need not be about the project. Proposed title:
"QNX 8.0 on QEMU from zero on Windows (WSL2): install, licence, boot, first real-time program".
Source material already exists: docs/BUILD_AND_RUN.md (steps + troubleshooting table) + the priority-inheritance lesson
(tools/ab-priority.sh) as the "first real-time program" chapter. Publish as a separate public markdown repo or a blog post (check the bonus rules on qnx.devpost.com for where it must live).

## 4. Video (no tokens until he approves)
Storyboard v1: `video/storyboard.png` (9 shots, 2:50). Waiting on him: his wording for shot 2, and whether "The QNX lesson" moves up after shot 4.
Then a session writes a shot-by-shot recording guide; he records screen + own voice. No Opus/HyperFrames video build, no copyrighted music.

## Rules checked 2026-11-29 (https://qnx.devpost.com/rules, all answers from that page)
- **Licence:** any open-source licence file; it must be detectable and visible in the repo's About section. No licence is named. Chosen: MIT.
- **QEMU:** allowed ("on any target hardware QNX supports, including QEMU"). Build/run instructions must state the QNX version, the target (hardware or QEMU) and the toolchain.
- **Judging:** Stage 1 pass/fail on theme and QNX use. Stage 2, four equal criteria: Technological Implementation; Design ("a complete, coherent product experience not just a technical proof of concept"); Potential Impact (why a real-time OS like QNX is the right choice); Innovation & AI Creativity. Judges may judge from the text, images and video alone.
- **Video:** under 3 minutes, public on YouTube, must show the project running on its target, no third-party trademarks or copyrighted music without permission.
- **Evidence of QNX use:** the description must name the QNX-specific files and functions (MsgSend/MsgReceive, `_NTO_CHF_FIXED_PRIORITY`, TimerTimeout, ClockCycles, `guardsup`).
- **Existing code:** a project started before 2 Nov must be "significantly updated" in the period, and the entry must explain how. (NerveGuard started after 2 Nov; say so.)
- **Bonus prizes ($3,500 each, one bonus per project):** Best Codelab/Tutorial (a URL in the submission form; tutorial authored in the period, on any QNX 8.0 task) and Best Use of QNX-specific Technologies (message passing, real-time services and others). We are eligible for the second without extra work.
- **Dates:** submissions close 15 Dec 2026 2:00 pm ET. Judging and community voting 15-29 Jan 2027. Winners around 4 Feb 2027.
- **Eligibility:** individuals 18+; India is not excluded.

## Before submitting (checklist)
- [x] Add LICENSE file (MIT, 2026-11-29)
- [ ] Set licence in GitHub About (shows only after LICENSE is on `main`)
- [ ] Make the NerveGuard repo public (his click)
- [ ] YouTube video public, < 3 min
- [ ] Devpost: one category (Robotics & Medical), story, links, built-with tags
- [ ] Optional: tutorial submitted for the bonus
