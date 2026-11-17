# NerveGuard: remaining work (handoff brief, 2026-11-11)

Read THIS file first in a new session; do not re-read the whole history. Code repo: `Desktop\NerveGuard`
(private github.com/yateen01-oralsurgeonn/NerveGuard, public before 15 Dec). Its README.md, docs/BUILD_AND_RUN.md and
docs/TIMING_STUDY.md hold all facts and numbers. Deadline: 15 Dec 2026 2:00 pm EST (= 00:30 IST 16 Dec). Category: Robotics & Medical.

## 0. Judge-review fixes (added 2026-11-15, do these first, in this order)
Source: `docs/hackathon/JUDGE-REVIEW.md` (score 6/10; reasons and honest wordings are there). Each is sized for Sonnet in one session.
Rule for all five: simulation only, not a medical device, no clinical claims; emulator timings labelled.

- [ ] **F1. Doc wording + LICENSE (30 min).** Apply the six rewordings in JUDGE-REVIEW section 3 to README.md and docs/TIMING_STUDY.md. Add two README notes: the input chain runs at 200 (io thread) so only the watchdog covers a starved input path; "latency" is decision time, not response time. State where the 20 ms budget comes from (our own assumption). Add a LICENSE file (MIT or Apache-2.0: his choice).
  **Done when:** searching README.md and docs/ finds none of "designed for hard-real-time use", "came near", "nothing approached", "cannot delay it", "Behaviour is the same"; LICENSE exists at the repo root.
- [ ] **F2. Rerun the timing study on the watchdog build (1 h, mostly his machine).** `bash tools/timing-study.sh baseline 30` and `loaded 30`, then `python3 tools/analyze.py build/study/baseline build/study/loaded`. Also count watchdog expiries across all 60 runs. Replace the tables in docs/TIMING_STUDY.md and the README summary. This replaces item 1 below.
  **Done when:** TIMING_STUDY.md shows 30 + 30 runs, says the build includes the watchdog, and reports the watchdog expiry count; the README line "The timing study predates the watchdog" is removed.
- [ ] **F3. Fail-safe on `guardd` death and at start (2 h).** *Implemented 2026-11-17 on branch `fable-safety` (SAFETY-SPEC steps 1 to 6), NOT yet run on QNX. Tick only after `tools/verify.sh` prints `10/10 PASS` on QNX; the commands are in `docs/hackathon/TEST-NOW.md`.* A supervisor process latches the cut-off when `guardd` exits for any reason. `guardd` starts latched-off and only enables after a valid input stream is seen. Add a `./run.sh kill` scenario that kills `guardd` mid-run.
  **Done when:** `./run.sh kill` prints a cut-off with reason "guardd exited"; `guardd` started with no sender reports the cut-off state as latched; breach, safe, nan and dropout still give their expected lines from BUILD_AND_RUN.md; README has a row for the new scenario.
- [ ] **F4. Mid-priority load A/B (2 h).** Run a CPU load at SCHED_FIFO 225 (between the io thread at 200 and the safety thread at 250) against both channel variants from `tools/ab-priority.sh`. Record for each: did the cut-off latch, at which packet, and why. The outcome is unknown: report it either way.
  **Done when:** README has a two-row table (default channel, fixed-priority channel) with measured results, and the "Why the fixed-priority channel matters" paragraph matches what was measured. If there is no difference, the paragraph says so.
- [ ] **F5. Sequence checks (2 h).** *Implemented 2026-11-17 on branch `fable-safety` (SAFETY-SPEC steps 7 and 8), NOT yet run on QNX. Tick only after `tools/verify.sh` prints `10/10 PASS` on QNX.* Count sequence gaps; cut off on N consecutive lost packets or a repeated sequence number (frozen sender). Add `./run.sh gap` and `./run.sh frozen`.
  **Done when:** both new scenarios print a cut-off with their own reason; `./run.sh safe` still prints `CUTOFF: not triggered` and reports the gap count; the README "Known limits" line about undetected lost packets is updated.

After F3 to F5, rerun F2's study once so the published numbers match the final build.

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

## Before submitting (checklist)
- [ ] Add LICENSE file + set licence in GitHub About
- [ ] Make the NerveGuard repo public (his click)
- [ ] YouTube video public, < 3 min
- [ ] Devpost: one category (Robotics & Medical), story, links, built-with tags
- [ ] Optional: tutorial submitted for the bonus
