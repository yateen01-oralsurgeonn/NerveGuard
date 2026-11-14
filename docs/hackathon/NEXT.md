# NerveGuard: remaining work (handoff brief, 2026-11-11)

Read THIS file first in a new session; do not re-read the whole history. Code repo: `Desktop\NerveGuard`
(private github.com/yateen01-oralsurgeonn/NerveGuard, public before 15 Dec). Its README.md, docs/BUILD_AND_RUN.md and
docs/TIMING_STUDY.md hold all facts and numbers. Deadline: 15 Dec 2026 2:00 pm EST (= 00:30 IST 16 Dec). Category: Robotics & Medical.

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
