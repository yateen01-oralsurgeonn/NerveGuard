# NerveGuard demo video: storyboard v4 + recording guide

Written 2026-11-30. Replaces v3 (`storyboard-v3.md`, kept). v4 adds the **upper jaw**: the same guard protecting the sinus floor (scenario `sinus`, commit `0716aec`; `guardd.c` unchanged at `833bc70`).
Simulation only. Synthetic data. Not a medical device. QEMU emulator timings.

## As recorded (1 Dec 2026)

- All takes recorded and checked. Picks: A-breach-2, J, D, B-uname-2, C, I, E-verify-2, F, G; face H-face-3 (cropped).
- Voice: ElevenLabs clone of Dr. Yatin (disclose "AI voice cloned from the developer" on YouTube). Pauses capped, tempo 1.10.
- Shot 4's second sentence is cut (the planned fallback). Final cut 2:57.7.
- Edit adds an original synthesised music bed (no third-party music), highlighter sweeps, push-ins and staged cards (Kallaway edit rules).

## What changed from v3

| # | v3 | v4 | Why |
|---|---|---|---|
| 1 | Shot 3: "In wisdom-tooth and implant surgery, a nerve to the lip runs just below the roots." | "In the lower jaw, a nerve runs just below the roots. In the upper jaw, the sinus sits just above them." | Dr. Yatin, 30 Nov: the guard must cover both jaws. |
| 2 | Lower jaw only | New shot 6, upper jaw (take J, `./run.sh sinus`): cut-off at packet 4445 | Built and verified 30 Nov (11/11 PASS). |
| 3 | Shot 5 says "The bur stops. The hand doesn't…" (51 words) | Shorter (45 words); starts "Lower jaw first." | Room for the upper-jaw shot under 3:00. |
| 4 | Shot 7 crash line (40 words) | 37 words | Same reason. |
| 5 | "Ten scenarios, ten passes" | "Eleven scenarios, eleven passes" | `sinus` is now in `tools/verify.sh`. |
| 6 | Architecture card: one nerve | `guardd` loads `nerve.csv` **or** `sinus.csv` | One program, two structures. |
| 7 | — | Recording warning: the live view + browser add host load | One `sinus` run in 30 had a false watchdog stop with the view and a browser running (TIMING_STUDY section 5). |

## Brief

| | |
|---|---|
| Format | Hackathon demo, **under 3:00** (target 2:54), public YouTube, English |
| Goal | QNX judges (four equal criteria: implementation, design, impact, innovation) + the "Best Use of QNX-specific Technologies" bonus |
| Viewer | A QNX engineer judging many entries. Believes (A): "priorities on QNX just work; a demo on an emulator proves little" |
| Target emotion | **Shock/curiosity**: "I did not know the default channel does that" |
| One subject | A QNX safety guard that cuts a simulated dental drill's power near a nerve or the sinus, and the one channel flag that decides whether it reacts in 20 ms or in 2 s |
| One question (after the hook) | "Why would the same QNX code take 2 seconds instead of 20 ms?" |
| Title (YouTube) | NerveGuard: one QNX flag, 20 ms vs 2 seconds |
| Thumbnail | Live view frame with the red POWER OFF banner + "20 ms vs 2 s" in large type. No face. |
| Voice | His own live voice, recorded line by line. Face on camera once (shot 3). |
| Words | 443, at about 155 per minute = about 2:51, plus a 3 s end-card hold = about 2:54. **Tight**: if the voice takes run long, cut shot 4's second sentence first. |

## The storyboard

Picture = what is on screen. Voice = what he says (it is also the caption). Text = large on-screen words.
Every number comes from a real run on the final `guardd.c` (commit `833bc70`), 2026-11-29 or 2026-11-30 (source column).

| # | Time | Beat | Picture | Voice line = caption | Text | Source |
|---|---|---|---|---|---|---|
| 1 | 0:00-0:10 | **Hook** | Live view, full screen, lower jaw. Green POWER ON, spokes turning, tip descending, distance falling. The banner turns red at about 0:05. | This drill is heading for a nerve. A QNX thread has twenty milliseconds to cut its power. But one QNX default made it take two seconds. | **20 ms vs 2 seconds** | F4 (`build/ab225/`, `build/ab-midprio-final.txt`) |
| 2 | 0:10-0:15 | Hook confirm | Terminal: `uname -sr` printing `QNX 8.0.0`. Label bar: "Simulation only. Synthetic data. QEMU emulator timings." | Everything here runs on real QNX 8.0, on an emulator, with synthetic data. | QNX 8.0 on QEMU | take B |
| 3 | 0:15-0:29 | **Lock-in** (trust) | **His face**, to camera. Lower third: "Dr. Yatin Shinde, BDS, India". No clinic name, no registration number. | I'm Yatin Shinde, a dentist in India. In the lower jaw, a nerve runs just below the roots. In the upper jaw, the sinus sits just above them. NerveGuard is my simulation of a safety layer for both. | | Dr. Yatin, 2026-11-30 |
| 4 | 0:29-0:40 | Lock-in (plan) | Architecture card (see "Cards"). | Linux draws the picture. QNX makes the decision, and a supervisor watches the guard. ~~I'll show the cut-off, the failures, and the default that nearly broke it.~~ (cut in the edit, 1 Dec: voice ran long) | Linux draws it. QNX guards it. | README |
| 5 | 0:40-0:57 | **Loop 1a**: lower jaw | Split screen: live view (left, "LOWER JAW"), terminal `./run.sh breach` (right). Zoom on the `CUTOFF (proximity): latched at seq=4444, distance=2.00 mm, decision latency=… us` line. | Lower jaw first. The tip walks toward the nerve, a thousand positions a second. A priority-250 safety thread checks the distance on every packet. At two millimetres, packet 4444, it cuts the power in a few microseconds. It cuts power; it can't stop the hand. | lower jaw · packet 4444 · 2.00 mm | take A; F2b: 60/60 at 4444, max 8.3 us |
| 6 | 0:57-1:07 | **Loop 1b**: upper jaw (new) | Split screen: live view (left, "UPPER JAW", sinus floor above, tool rising from below), terminal `./run.sh sinus` (right). Zoom on `nerve points 861`, then `CUTOFF (proximity): latched at seq=4445, distance=2.00 mm`. | Upper jaw: the same guard, given the sinus floor instead. The tip rises toward it. At two millimetres, packet 4445, the power goes off. | upper jaw · packet 4445 · 2.00 mm | take J; `sinus` 30/30 at 4445, max 23.2 us (TIMING_STUDY 5) |
| 7 | 1:07-1:11 | Turn | Same frame, frozen on POWER OFF. | But a demo that works when nothing breaks proves very little. | | |
| 8 | 1:11-1:25 | **Loop 2**: crash | `./run_isolation.sh`, second case. Zoom: `gfx exit status=139 (139/11 = SIGSEGV)`, then `CUTOFF (proximity): latched at seq=4444`. | So I crash the renderer on purpose, a stand-in process on the same QNX system. It eats every CPU, then dies with a segmentation fault. The guard is a separate process. It still cuts off at packet 4444. | renderer crashed · cut-off still 4444 | take C; `build/isolation-final.txt` (30 Nov) |
| 9 | 1:25-1:39 | **Loop 3**: kill the guard | Split: live view + terminal `./run.sh kill`. Zoom: `CUTOFF (guardd exited): guardd killed by signal 9; output OFF`. View shows POWER OFF, "no fresh status". | Therefore I killed the guard itself, in the middle of a run. A supervisor process sees it die and holds the output off. And the screen drops the power too, because the guard stopped reporting. | guard killed · output OFF | take D |
| 10 | 1:39-1:47 | **Status file** | Terminal `bash tools/dev-status.sh`. Zoom 1: `state: CUTOFF`, `reason: proximity`. Zoom 2: `echo on > /dev/nerveguard  ->  Permission denied`. | While it runs, any program can read the guard's state as a QNX device file. Nothing can write it back on. | /dev/nerveguard · read-only | take I; BUILD_AND_RUN |
| 11 | 1:47-1:53 | Proof montage | `tools/verify.sh`, sped up (label "8x"), ending on `11/11 PASS`. | Corrupted readings, a silent tracker, lost packets, a frozen sender. Eleven scenarios, eleven passes on QNX. | 11/11 PASS | take E |
| 12 | 1:53-1:59 | **Re-hook** | Black card, white text. | But when I first built it, the safety thread was not running at priority 250. | It wasn't 250 | v1 study, README |
| 13 | 1:59-2:15 | **Loop 4**: the QNX lesson | `tools/ab-priority.sh`. Zoom: `200..200 (channel default, inherits sender priority)` beside `250..250 (channel fixed-priority)`. | By default, a QNX thread that receives a message borrows the sender's priority. My safety thread was quietly running at 200, the priority of the thread feeding it. Think of a lifeguard who takes the rank of whoever spoke to him last. | 200, not 250 | take F; `build/ab-priority-final.txt` (30 Nov) |
| 14 | 2:15-2:33 | **Payoff** (the twist) | `tools/ab-midprio.sh` output (zoom on both `measured silence when it fired` lines), then the comparison card. | So I added a load at priority 225, between the two. It starves the thread feeding the guard, so packets stop arriving. With QNX's default channel, the watchdog fired after about two thousand milliseconds. With one flag, fixed priority, about twenty. About a hundred times faster. | **≈2,000 ms vs ≈20 ms** | take G; 3 runs each: 1,999.5 / 1,999.4 / 1,997.1 ms vs 20.3 / 20.7 / 20.7 ms |
| 15 | 2:33-2:46 | Honest limit | The comparison card stays; label bar. | These are emulator timings from a simulation, not a medical device. In thirty more runs, the watchdog always fired within about twenty-one milliseconds. On QNX, priority is something you set, not something you assume. | 30/30 within 21.2 ms | TIMING_STUDY row 2 (F2b) |
| 16 | 2:46-2:51 (+3 s hold) | **End** | End card, held 3 s: "NerveGuard. Linux draws it. QNX guards it." + repo URL + "QNX SDP 8.0 · QEMU · C · MIT · Simulation only". | Twenty milliseconds, not two seconds. Linux draws it. QNX guards it. NerveGuard. | repo link | |

### Claims the video must not make
- No "zero false stops". The study had one false watchdog stop in twelve 300 s safe runs (laptop short of memory) and one in 30 `sinus` runs with the live view and a browser running. Both were in the safe direction. The video makes no false-stop claim at all.
- No "response time" or "real-time guarantee". The microseconds are decision time inside the guest.
- No end-to-end figure. Host and guest timings are never added or subtracted.
- "About a hundred times" is the rounded ratio of the A/B runs (96 to 98 times). Do not say "exactly".
- No clinical claim about the sinus or the nerve: both shapes are synthetic, and 2 mm is our own assumption for both.

## Cards (Claude makes these)

| Card | Content |
|---|---|
| Architecture (shot 4) | Left box **Linux host**: `sim.py` (tool positions, 1 kHz) and the live view. Arrow "UDP" to right box **QNX 8.0 guest**: `guardsup` (supervisor, priority 251) around `guardd` [io thread 200 → `MsgSend`, fixed-priority channel → safety thread 250 → cut-off], a small file icon "`nerve.csv` or `sinus.csv`" feeding `guardd`, `/dev/nerveguard` (read-only status) on `guardd`, and a separate grey box `gfx` (stand-in renderer, ordinary priority). Caption: "Linux draws it. QNX guards it." |
| Re-hook (shot 12) | Black, white text: "It wasn't 250". |
| Comparison (shots 14-15) | Two bars: "Default channel ≈2,000 ms" (long, red) and "Fixed-priority channel ≈20 ms" (short, green). Small line under each: the exact figure from take G. Label: "Load at priority 225 · QNX 8.0 on QEMU · emulator timings · 3 runs each". |
| End (shot 16) | "NerveGuard. Linux draws it. QNX guards it." + repo URL + "QNX SDP 8.0 · QEMU · C · MIT · Simulation only". |
| Label bar (shots 2, 15) | "Simulation only. Synthetic data. QEMU emulator timings." |

## Recording guide

### Before you start
1. Close Chrome, **Edge** and other heavy programs. After the VM has booted, Task Manager → Performance → Memory must show **at least 2.5 GB available**. (The false stop in the soak came with 1.4 GB free.)
2. Windows display at 1920 x 1080 if possible. Terminal font **18 pt or larger** (Windows Terminal: Settings, Ubuntu profile, Appearance, Font size).
3. Open two WSL windows (Windows + R, `wsl`) and run in both: `cd "/mnt/c/Users/Dr Yatin/Desktop/NerveGuard"`.
4. Window 1: `python3 sim/view.py`. Open `http://localhost:8765` in the browser, **one tab only**. The view is needed for takes A, J and D only: **close the browser tab for the other takes**. (With the view and a browser running, one `sinus` run in 30 had a false watchdog stop.)
5. Window 2: `tools/boot-qemu.sh ~/qnx/qemu-img2/qemu`, then `tools/wait-for-vm.sh`.
6. Put the browser on the left half of the screen and window 2 on the right half (Windows + Left / Windows + Right).
7. Start each recording from the **Snipping Tool opened by hand** (Start menu → Snipping Tool → video-camera icon → **+ New**), drag over the whole screen, then press Start. (Windows + Shift + R did not work on this laptop.) Stop it from the Snipping Tool bar. Save each clip with the name below into `Desktop\NerveGuard-video\raw\` (a new folder outside the repo).

### Screen takes (no voice; the voice is recorded separately)

| Take | For shots | What to run in window 2 | Browser | File name |
|---|---|---|---|---|
| A | 1, 5, 7 | `./run.sh breach` (record from just before Enter until the run ends) | view open | `A-breach.mp4` |
| J | 6 | `./run.sh sinus` (new) | view open | `J-sinus.mp4` |
| B | 2 | `ssh qnx uname -sr` (needs `Host qnx` in WSL `~/.ssh/config`: 127.0.0.1 port 2222, user qnxuser, key ~/.ssh/qnx_vm; the long form was too long to copy) | closed | `B-uname.mp4` |
| C | 8 | `./run_isolation.sh` | closed | `C-isolation.mp4` |
| D | 9 | `./run.sh kill` | view open | `D-kill.mp4` |
| I | 10 | `bash tools/dev-status.sh` | closed | `I-devstatus.mp4` |
| E | 11 | `bash tools/verify.sh` (about 3.5 min; it is sped up in the edit) | closed | `E-verify.mp4` |
| F | 13 | `bash tools/ab-priority.sh` | closed | `F-abprio.mp4` |
| G | 14 | `bash tools/ab-midprio.sh` (about 1 min) | closed | `G-abmid.mp4` |

Do each take twice. Keep both. When done: `tools/boot-qemu.sh ~/qnx/qemu-img2/qemu stop`.

If a take shows something unexpected (a FAIL in E, or `CUTOFF (watchdog)` in A or J), do not hide it and do not delete it. Record a new take and tell Claude which take it was; it is written down like the study's false stops.

Note for take G: the live view shows power OFF within the host's 20 ms rule in **both** variants, because the host only sees the statuses stop. The ≈2,000 ms vs ≈20 ms difference is measured **inside the guest** and appears only in the terminal `CUTOFF (watchdog)` lines. So shot 14 uses the terminal and a card, not the view. The card's small exact figures are copied from the take that is used.

### Face take (shot 3)
- Phone in landscape on a stand, at eye level, about one metre away. Light from a window in front of you, not behind.
- Plain background: no clinic name, no certificates with numbers, no patients.
- Say the shot-3 line looking into the lens. Three takes. File: `H-face-1.mp4`, `-2`, `-3`.

### Voice (all shots except 3, which uses the face take's own sound)
- Quiet room, phone or headset microphone 15-20 cm from your mouth.
- Record **one line at a time** (each row's voice line), not the whole script in one go. Two takes per line.
- About 50% more energy than normal speech. Let each line end going down, not up. A short breath before the key numbers: "a few microseconds", "two thousand milliseconds", "about twenty".
- Files: `V01.m4a` to `V16.m4a` (skip V03). V numbers follow the shot numbers above (V06 is the new upper-jaw line).

### What I make, and the edit
- I make the cards above.
- After your recordings, I build the timeline from your voice lines: each shot cut to the length of its line, captions = your words in a bar below the screen recording, no silence over 1.5 s.
- Music: none, or a quiet royalty-free bed under the voice. No MusicGen, no copyrighted music (rule).
- The repo URL on the end card works only after the repo is made public at submission. Check it before upload.

## Gate audit (Kallaway step 9)

| Check | Result |
|---|---|
| One subject, one question | PASS: the guard (both jaws) + the one flag; "why 2 s instead of 20 ms?" |
| Hook alone, aligned picture/text/voice in 3 s | PASS: drill + nerve + "20 ms vs 2 seconds" said and shown |
| Topic in 1-2 s, value by about 12 s | PASS: drill and nerve at 0:00; QNX 8.0 proof at 0:10 |
| Lock-in confirms hook, real proof | PASS: real dentist + real QNX runs; no invented proof |
| But/therefore, no "and then" | PASS: shot 7 "But", shot 9 "Therefore", shot 12 "But", shot 14 "So" |
| Re-hooks every 25-30 s, 5-7 loops | PASS: turns at 1:07, 1:53 and 2:15; 6 loops + the status file. The 0:40-1:07 stretch is two short loops (lower, upper jaw) |
| Reveal better than expected and logical | PASS: shot 13 plants the cause, shot 14 measures the cost |
| Hard idea said twice | PASS: priority inheritance said plainly, then as the lifeguard |
| Main loop closed, last line echoes hook | PASS: "Twenty milliseconds, not two seconds" |
| One CTA, by goal | PASS: end card with the repo only |
| Every claim sourced | PASS: source column; shot 3 from Dr. Yatin (30 Nov) |
| House rules | PASS: no registration number, no clinic, no patients, no AI face, own voice, no MusicGen, no "zero false stops" |
| Under 3:00 | 443 words, about 2:51 + 3 s hold = 2:54; **tight**, must be checked after the voice takes (first cut: shot 4's second sentence) |

**Open items:** none.
