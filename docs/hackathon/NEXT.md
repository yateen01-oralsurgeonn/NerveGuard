# NerveGuard: status and remaining work (updated 2026-12-01)

Read THIS file first in a new session. Code repo: `Desktop\NerveGuard` (github.com/yateen01-oralsurgeonn/NerveGuard, private until submission). The facts and numbers are in `README.md`, `docs/BUILD_AND_RUN.md` and `docs/TIMING_STUDY.md`; this file only tracks the work. Deadline: 15 Dec 2026 2:00 pm ET (= 00:30 IST 16 Dec); submit by 14 Dec evening. Category: Robotics & Medical.

Simulation only, synthetic data, not a medical device, no clinical claims. All timings are QEMU emulator timings.

**Code freeze since 2026-11-30.** Final `qnx/guardd.c`: commit `833bc70`. Any code change from now on means running `tools/verify.sh` again and may make the recorded video takes out of date.

## Done

| Item | Result | Where |
|---|---|---|
| F1 doc wording + MIT licence | Done 2026-11-29 | `LICENSE`, README |
| F3 fail-safe on `guardd` death and at start (`guardsup`, start-up state, `kill` scenario) | Done 2026-11-29 | README "The simulated output" |
| F4 mid-priority load A/B | Default channel ≈2,000 ms, fixed-priority ≈20 ms (3 runs each) | README "What that costs" |
| F5 sequence checks (`gap`, `frozen`) | Done 2026-11-29 | README scenario table |
| S1 + V1 status feed and live view | Done 2026-11-29; merged to `main` | BUILD_AND_RUN "Live view" |
| R2 `/dev/nerveguard` resource manager | Done 2026-11-29 (`833bc70`) | BUILD_AND_RUN "The status file" |
| F2 / F2b final timing study on the final build | Done 2026-11-30: 96 runs + extra soak batch | `docs/TIMING_STUDY.md` |
| D1 final docs pass | Done 2026-11-30 | README, BUILD_AND_RUN |
| Upper jaw: sinus floor (`./run.sh sinus`) | Done 2026-11-30 (`0716aec`); `guardd.c` unchanged; `verify.sh` 11/11 PASS | README, TIMING_STUDY section 5 |
| Video storyboard | v4, 2026-11-30 | `docs/hackathon/video/storyboard-v4.md` |
| Devpost story | Written 2026-11-30 | `docs/hackathon/DEVPOST.md` |

Dropped on purpose: G1; the Best Codelab/Tutorial bonus (only one bonus per project; "Best Use of QNX-specific Technologies" fits F4 and R2).

## Remaining

- [x] **Video** from storyboard v4: built 2026-12-01 (v3, 2:58), uploaded to the Enamel YouTube channel: https://youtu.be/6_NEcdH3Xfc. Title, description, tags, AI-use = Yes set.
- [ ] **Make the YouTube video PUBLIC before submitting** (it is Private by his choice, 2026-12-01). The rules require public.
- [x] "Inspiration" section of `DEVPOST.md` written in his voice, at his request (2026-11-30).
- [x] YouTube link in README and `DEVPOST.md` (2026-12-01).
- [ ] Make the repo public (his click), then check that the end-card link and the licence in the About box show.
- [ ] Devpost form: Robotics & Medical, story from `DEVPOST.md`, repo link, YouTube link, built-with tags, image gallery.
- [ ] Decide: commit `docs/hackathon/ref/` (ChatGPT review) or keep it local.

## Rules checked 2026-11-29 (https://qnx.devpost.com/rules, all answers from that page)
- **Licence:** any open-source licence file; it must be detectable and visible in the repo's About section. No licence is named. Chosen: MIT (GitHub detects it, 2026-11-30).
- **QEMU:** allowed ("on any target hardware QNX supports, including QEMU"). Build/run instructions must state the QNX version, the target (hardware or QEMU) and the toolchain.
- **Judging:** Stage 1 pass/fail on theme and QNX use. Stage 2, four equal criteria: Technological Implementation; Design ("a complete, coherent product experience not just a technical proof of concept"); Potential Impact (why a real-time OS like QNX is the right choice); Innovation & AI Creativity. Judges may judge from the text, images and video alone.
- **Video:** under 3 minutes, public on YouTube, must show the project running on its target, no third-party trademarks or copyrighted music without permission.
- **Evidence of QNX use:** the description must name the QNX-specific files and functions (MsgSend/MsgReceive, `_NTO_CHF_FIXED_PRIORITY`, TimerTimeout, ClockCycles, `guardsup`).
- **Existing code:** a project started before 2 Nov must be "significantly updated" in the period, and the entry must explain how. (NerveGuard's first commit is 10 Nov 2026; say so.)
- **Bonus prizes ($3,500 each, one bonus per project):** Best Codelab/Tutorial and Best Use of QNX-specific Technologies (message passing, real-time services and others). We aim for the second.
- **Dates:** submissions close 15 Dec 2026 2:00 pm ET. Judging and community voting 15-29 Jan 2027. Winners around 4 Feb 2027.
- **Eligibility:** individuals 18+; India is not excluded.

## History
The earlier versions of this file (handoff briefs from 11 to 29 Nov) are in git history. The other files in `docs/hackathon/` are dated planning notes; see `docs/hackathon/README.md`.
