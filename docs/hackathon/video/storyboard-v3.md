# NerveGuard demo video: storyboard v3 + recording guide

Written 2026-11-30. Replaces v2 (`storyboard-v2.md`, kept), which was written on 2026-11-29 before `/dev/nerveguard`, the final timing study (F2b), the docs pass (D1) and the extra soak batch.
Simulation only. Synthetic data. Not a medical device. QEMU emulator timings.

## What changed from v2

| # | v2 | v3 | Why |
|---|---|---|---|
| 1 | Shot 10: "Every one of those runs assumed the safety thread really runs at 250. It didn't." | "But when I first built it, the safety thread was not running at priority 250." | The runs shown in shots 5 to 10 did run at 250: the fix is in the code. The 200 problem was the first version. |
| 2 | Shot 12: "added a load at priority 225 … and stopped the input" | The load starves the io thread, so packets stop arriving. | Nobody stopped the sender. The load did it. |
| 3 | Shot 7: "I crash the graphics" (and shot 4 says Linux draws) | "a stand-in renderer on the same QNX system" | `gfx` runs inside QNX, beside the guard. |
| 4 | Shot 9: "Ten fault scenarios" | "Ten scenarios" | `breach`, `safe` and `idle` are not faults. |
| 5 | Shot 12 card: "1,999 ms vs 20 ms" | "≈2,000 ms vs ≈20 ms" + the exact figures of the take used | Every take prints new decimals (30 Nov: 1,997.1 / 20.7). The card must never disagree with the terminal on screen. |
| 6 | No `/dev/nerveguard` | New shot 9 (take I) | Strongest QNX-specific feature for the bonus; all three rival entries have a resource manager. |
| 7 | Architecture card without the supervisor | Card shows `guardsup` (251), `gfx` and `/dev/nerveguard` | Shot 8 depends on the supervisor. |
| 8 | Shot 13: "two runs each" | Adds the F2b watchdog figure (30 runs, within 21.2 ms) | Strong, measured, and not a "zero false stops" claim. |
| 9 | Shot 5: "about two microseconds" | "in a few microseconds" | F2b: median 2.1 to 2.5 us, max 8.3 us in 60 runs. The take may print anything in that range. |
| 10 | Recording guide: Windows + Shift + R; close Chrome | Snipping Tool by hand; close Chrome **and Edge**; at least 2.5 GB free | Win+Shift+R did not work on this laptop. The one false stop came with 1.4 GB free. |

## Brief

| | |
|---|---|
| Format | Hackathon demo, **under 3:00** (target 2:48), public YouTube, English |
| Goal | QNX judges (four equal criteria: implementation, design, impact, innovation) + the "Best Use of QNX-specific Technologies" bonus |
| Viewer | A QNX engineer judging many entries. Believes (A): "priorities on QNX just work; a demo on an emulator proves little" |
| Target emotion | **Shock/curiosity**: "I did not know the default channel does that" |
| One subject | A QNX safety guard that cuts a simulated dental drill's power near a nerve, and the one channel flag that decides whether it reacts in 20 ms or in 2 s |
| One question (after the hook) | "Why would the same QNX code take 2 seconds instead of 20 ms?" |
| Title (YouTube) | NerveGuard: one QNX flag, 20 ms vs 2 seconds |
| Thumbnail | Live view frame with the red POWER OFF banner + "20 ms vs 2 s" in large type. No face. |
| Voice | His own live voice, recorded line by line. Face on camera once (shot 3). |
| Words | 422, at about 155 per minute = about 2:43, plus a 3 s end-card hold = about 2:46 |

## The storyboard

Picture = what is on screen. Voice = what he says (it is also the caption). Text = large on-screen words.
Every number comes from a real run on the final `guardd.c` (commit `833bc70`), 2026-11-29 or 2026-11-30 (source column).

| # | Time | Beat | Picture | Voice line = caption | Text | Source |
|---|---|---|---|---|---|---|
| 1 | 0:00-0:09 | **Hook** | Live view, full screen. Green POWER ON, spokes turning, tip descending, distance falling. The banner turns red at about 0:05. | This drill is heading for a nerve. A QNX thread has twenty milliseconds to cut its power. But one QNX default made it take two seconds. | **20 ms vs 2 seconds** | F4 (`build/ab225/`, `build/ab-midprio-final.txt`) |
| 2 | 0:09-0:14 | Hook confirm | Terminal: `uname -sr` printing `QNX 8.0.0`. Label bar: "Simulation only. Synthetic data. QEMU emulator timings." | Everything here runs on real QNX 8.0, on an emulator, with synthetic data. | QNX 8.0 on QEMU | take B |
| 3 | 0:14-0:28 | **Lock-in** (trust) | **His face**, to camera. Lower third: "Dr. Yatin Shinde, BDS, India". No clinic name, no registration number. | I'm Yatin Shinde, a dentist in India. In wisdom-tooth and implant surgery, a nerve to the lip runs just below the roots. NerveGuard is my simulation of a safety layer for that moment. | | **OPEN: he confirms or rewrites the clinical sentence** |
| 4 | 0:28-0:39 | Lock-in (plan) | Architecture card (see "Cards"). | Linux draws the picture. QNX makes the decision, and a supervisor watches the guard. I'll show the cut-off, the failures, and the default that nearly broke it. | Linux draws it. QNX guards it. | README |
| 5 | 0:39-0:58 | **Loop 1**: the cut-off | Split screen: live view (left), terminal `./run.sh breach` (right). Zoom on the `CUTOFF (proximity): latched at seq=4444, distance=2.00 mm, decision latency=… us` line. | Here the simulated tip walks toward the nerve, a thousand positions a second. A priority-250 safety thread checks the distance on every packet. At two millimetres, packet 4444, it cuts the power, in a few microseconds. The bur stops. The hand doesn't: the guard removes power, it can't stop a hand. | packet 4444 · 2.00 mm | take A; F2b: 60/60 at 4444, max 8.3 us |
| 6 | 0:58-1:02 | Turn | Same frame, frozen on POWER OFF. | But a demo that works when nothing breaks proves very little. | | |
| 7 | 1:02-1:17 | **Loop 2**: crash | `./run_isolation.sh`, second case. Zoom: `gfx exit status=139 (139/11 = SIGSEGV)`, then `CUTOFF (proximity): latched at seq=4444`. | So I crash the renderer on purpose, a stand-in process on the same QNX system. Four threads eat every CPU, then it dies with a segmentation fault. The guard is a separate process. It still cuts off at packet 4444. | renderer crashed · cut-off still 4444 | take C; `build/isolation-final.txt` (30 Nov) |
| 8 | 1:17-1:31 | **Loop 3**: kill the guard | Split: live view + terminal `./run.sh kill`. Zoom: `CUTOFF (guardd exited): guardd killed by signal 9; output OFF`. View shows POWER OFF, "no fresh status". | Therefore I killed the guard itself, in the middle of a run. A supervisor process sees it die and holds the output off. And the screen drops the power too, because the guard stopped reporting. | guard killed · output OFF | take D |
| 9 | 1:31-1:39 | **Status file** (new) | Terminal `bash tools/dev-status.sh`. Zoom 1: `state: CUTOFF`, `reason: proximity`. Zoom 2: `echo on > /dev/nerveguard  ->  Permission denied`. | While it runs, any program can read the guard's state as a QNX device file. Nothing can write it back on. | /dev/nerveguard · read-only | take I; `build/verify-resmgr.txt`, BUILD_AND_RUN |
| 10 | 1:39-1:46 | Proof montage | `tools/verify.sh`, sped up (label "8x"), ending on `10/10 PASS`. | Corrupted readings, a silent tracker, lost packets, a frozen sender. Ten scenarios, ten passes on QNX. | 10/10 PASS | take E |
| 11 | 1:46-1:52 | **Re-hook** | Black card, white text. | But when I first built it, the safety thread was not running at priority 250. | It wasn't 250 | v1 study, README |
| 12 | 1:52-2:09 | **Loop 4**: the QNX lesson | `tools/ab-priority.sh`. Zoom: `200..200 (channel default, inherits sender priority)` beside `250..250 (channel fixed-priority)`. | By default, a QNX thread that receives a message borrows the sender's priority. My safety thread was quietly running at 200, the priority of the thread feeding it. Think of a lifeguard who takes the rank of whoever spoke to him last. | 200, not 250 | take F; `build/ab-priority-final.txt` (30 Nov) |
| 13 | 2:09-2:27 | **Payoff** (the twist) | `tools/ab-midprio.sh` output (zoom on both `measured silence when it fired` lines), then the comparison card. | So I added a load at priority 225, between the two. It starves the thread feeding the guard, so packets stop arriving. With QNX's default channel, the watchdog fired after about two thousand milliseconds. With one flag, fixed priority, about twenty. About a hundred times faster. | **≈2,000 ms vs ≈20 ms** | take G; 3 runs each: 1,999.5 / 1,999.4 / 1,997.1 ms vs 20.3 / 20.7 / 20.7 ms |
| 14 | 2:27-2:40 | Honest limit | The comparison card stays; label bar. | These are emulator timings from a simulation, not a medical device. In thirty more runs, the watchdog always fired within about twenty-one milliseconds. On QNX, priority is something you set, not something you assume. | 30/30 within 21.2 ms | TIMING_STUDY row 2 (F2b) |
| 15 | 2:40-2:48 (+3 s hold) | **End** | End card, held 3 s: "NerveGuard. Linux draws it. QNX guards it." + repo URL + "QNX SDP 8.0 · QEMU · C · MIT · Simulation only". | Twenty milliseconds, not two seconds. Linux draws it. QNX guards it. NerveGuard. | repo link | |

### Claims the video must not make
- No "zero false stops". The study had one false watchdog stop in twelve 300 s safe runs (in the safe direction, while the laptop was short of memory). The video makes no false-stop claim at all.
- No "response time" or "real-time guarantee". The microseconds are decision time inside the guest.
- No end-to-end figure. Host and guest timings are never added or subtracted.
- "About a hundred times" is the rounded ratio of the A/B runs (96 to 98 times). Do not say "exactly".

## Cards (Claude makes these)

| Card | Content |
|---|---|
| Architecture (shot 4) | Left box **Linux host**: `sim.py` (tool positions, 1 kHz) and the live view. Arrow "UDP" to right box **QNX 8.0 guest**: `guardsup` (supervisor, priority 251) around `guardd` [io thread 200 → `MsgSend`, fixed-priority channel → safety thread 250 → cut-off], `/dev/nerveguard` (read-only status) on `guardd`, and a separate grey box `gfx` (stand-in renderer, ordinary priority). Caption: "Linux draws it. QNX guards it." |
| Re-hook (shot 11) | Black, white text: "It wasn't 250". |
| Comparison (shot 13-14) | Two bars: "Default channel ≈2,000 ms" (long, red) and "Fixed-priority channel ≈20 ms" (short, green). Small line under each: the exact figure from take G. Label: "Load at priority 225 · QNX 8.0 on QEMU · emulator timings · 3 runs each". |
| End (shot 15) | "NerveGuard. Linux draws it. QNX guards it." + repo URL + "QNX SDP 8.0 · QEMU · C · MIT · Simulation only". |
| Label bar (shots 2, 14) | "Simulation only. Synthetic data. QEMU emulator timings." |

## Recording guide

### Before you start
1. Close Chrome, **Edge** and other heavy programs. After the VM has booted, Task Manager → Performance → Memory must show **at least 2.5 GB available**. (The one false stop in the study came with 1.4 GB free.)
2. Windows display at 1920 x 1080 if possible. Terminal font **18 pt or larger** (Windows Terminal: Settings, Ubuntu profile, Appearance, Font size).
3. Open two WSL windows (Windows + R, `wsl`) and run in both: `cd "/mnt/c/Users/Dr Yatin/Desktop/NerveGuard"`.
4. Window 1: `python3 sim/view.py`. Open `http://localhost:8765` in the browser. (The browser is needed for takes A and D only; a single tab is fine.)
5. Window 2: `tools/boot-qemu.sh ~/qnx/qemu-img2/qemu`, then `tools/wait-for-vm.sh`.
6. Put the browser on the left half of the screen and window 2 on the right half (Windows + Left / Windows + Right).
7. Start each recording from the **Snipping Tool opened by hand** (Start menu → Snipping Tool → video-camera icon → **+ New**), drag over the whole screen, then press Start. (Windows + Shift + R did not work on this laptop.) Stop it from the Snipping Tool bar. Save each clip with the name below into `Desktop\NerveGuard-video\raw\` (a new folder outside the repo).

### Screen takes (no voice; the voice is recorded separately)

| Take | For shots | What to run in window 2 | File name |
|---|---|---|---|
| A | 1, 5, 6 | `./run.sh breach` (record from just before Enter until the run ends) | `A-breach.mp4` |
| B | 2 | `ssh -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -i ~/.ssh/qnx_vm qnxuser@127.0.0.1 uname -sr` | `B-uname.mp4` |
| C | 7 | `./run_isolation.sh` | `C-isolation.mp4` |
| D | 8 | `./run.sh kill` | `D-kill.mp4` |
| I | 9 | `bash tools/dev-status.sh` | `I-devstatus.mp4` |
| E | 10 | `bash tools/verify.sh` (about 3 min; it is sped up in the edit) | `E-verify.mp4` |
| F | 12 | `bash tools/ab-priority.sh` | `F-abprio.mp4` |
| G | 13 | `bash tools/ab-midprio.sh` (about 1 min) | `G-abmid.mp4` |

Do each take twice. Keep both. When done: `tools/boot-qemu.sh ~/qnx/qemu-img2/qemu stop`.

If take E prints a FAIL, do not hide it. One lost UDP packet makes a scenario fail (BUILD_AND_RUN); run `tools/verify.sh` again as a new take and tell Claude which take failed.

Note for take G: the live view shows power OFF within the host's 20 ms rule in **both** variants, because the host only sees the statuses stop. The ≈2,000 ms vs ≈20 ms difference is measured **inside the guest** and appears only in the terminal `CUTOFF (watchdog)` lines. So shot 13 uses the terminal and a card, not the view. The card's small exact figures are copied from the take that is used.

### Face take (shot 3)
- Phone in landscape on a stand, at eye level, about one metre away. Light from a window in front of you, not behind.
- Plain background: no clinic name, no certificates with numbers, no patients.
- Say the shot-3 line looking into the lens. Three takes. File: `H-face-1.mp4`, `-2`, `-3`.

### Voice (all shots except 3, which uses the face take's own sound)
- Quiet room, phone or headset microphone 15-20 cm from your mouth.
- Record **one line at a time** (each row's voice line), not the whole script in one go. Two takes per line.
- About 50% more energy than normal speech. Let each line end going down, not up. A short breath before the key numbers: "a few microseconds", "two thousand milliseconds", "about twenty".
- Files: `V01.m4a` to `V15.m4a` (skip V03). v3 renumbers: V09 is the new status-file line; v2's V09 to V14 are now V10 to V15.

### What I make, and the edit
- I make the cards above.
- After your recordings, I build the timeline from your voice lines: each shot cut to the length of its line, captions = your words in a bar below the screen recording, no silence over 1.5 s.
- Music: none, or a quiet royalty-free bed under the voice. No MusicGen, no copyrighted music (rule).
- The repo URL on the end card works only after the repo is made public at submission. Check it before upload.

## Gate audit (Kallaway step 9)

| Check | Result |
|---|---|
| One subject, one question | PASS: the guard + the one flag; "why 2 s instead of 20 ms?" |
| Hook alone, aligned picture/text/voice in 3 s | PASS: drill + nerve + "20 ms vs 2 seconds" said and shown |
| Topic in 1-2 s, value by about 12 s | PASS: drill and nerve at 0:00; QNX 8.0 proof at 0:09 |
| Lock-in confirms hook, real proof | PASS: real dentist + real QNX runs; no invented proof |
| But/therefore, no "and then" | PASS: shot 6 "But", shot 8 "Therefore", shot 11 "But", shot 13 "So" |
| Re-hooks every 25-30 s, 5-7 loops | PASS: turns at 0:58, 1:46 and 2:09; 5 loops + the status file |
| Reveal better than expected and logical | PASS: shot 12 plants the cause, shot 13 measures the cost |
| Hard idea said twice | PASS: priority inheritance said plainly, then as the lifeguard |
| Main loop closed, last line echoes hook | PASS: "Twenty milliseconds, not two seconds" |
| One CTA, by goal | PASS: end card with the repo only |
| Every claim sourced | PASS: source column; v2 wording errors fixed (table at top); clinical sentence in shot 3 needs his confirmation |
| House rules | PASS: no registration number, no clinic, no patients, no AI face, own voice, no MusicGen, no "zero false stops" |
| Under 3:00 | 422 words, about 2:43 + 3 s hold; must be checked after the voice takes |

**Open for him:** the shot-3 wording about the nerve.
