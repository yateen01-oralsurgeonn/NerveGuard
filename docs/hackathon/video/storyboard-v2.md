# NerveGuard demo video: storyboard v2 + recording guide

Written 2026-11-29 with the Kallaway method. Replaces v1 (`storyboard.html`, kept).
Simulation only. Synthetic data. Not a medical device. QEMU emulator timings.

| | |
|---|---|
| Format | Hackathon demo, **under 3:00** (target 2:45), public YouTube, English |
| Goal | QNX judges (four equal criteria: implementation, design, impact, innovation) + the "Best Use of QNX-specific Technologies" bonus |
| Viewer | A QNX engineer judging many entries. Believes (A): "priorities on QNX just work; a demo on an emulator proves little" |
| Target emotion | **Shock/curiosity**: "I did not know the default channel does that" |
| One subject | A QNX safety guard that cuts a simulated dental drill's power near a nerve, and the one channel flag that decides whether it reacts in 20 ms or in 2 s |
| One question (after the hook) | "Why would the same QNX code take 2 seconds instead of 20 ms?" |
| Title (YouTube) | NerveGuard: one QNX flag, 20 ms vs 2 seconds |
| Thumbnail | Live view frame with the red POWER OFF banner + "20 ms vs 2 s" in large type. No face. |
| Voice | His own live voice, recorded line by line. Face on camera once (shot 3). |
| Words | 420, at about 155 per minute = about 2:43 |

## The storyboard

Picture = what is on screen. Voice = what he says (it is also the caption). Text = large on-screen words.
Every number comes from a real run on 2026-11-29 (source column).

| # | Time | Beat | Picture | Voice line = caption | Text | Source |
|---|---|---|---|---|---|---|
| 1 | 0:00-0:09 | **Hook** | Live view, full screen. Green POWER ON, spokes turning, tip descending, distance falling. The banner turns red at about 0:05. | This drill is heading for a nerve. A QNX thread has twenty milliseconds to cut its power. But one QNX default made it take two seconds. | **20 ms vs 2 seconds** | F4 (`build/ab225/`) |
| 2 | 0:09-0:13 | Hook confirm | Terminal: `uname -sr` printing `QNX 8.0.0`. Label bar: "Simulation only. Synthetic data. QEMU emulator timings." | Everything here runs on real QNX 8.0, on an emulator, with synthetic data. | QNX 8.0 on QEMU | `wait-for-vm.sh` |
| 3 | 0:13-0:24 | **Lock-in** (trust) | **His face**, to camera. Lower third: "Dr. Yatin Shinde, BDS, India". No clinic name, no registration number. | I'm Yatin Shinde, a dentist in India. In wisdom-tooth and implant surgery, a nerve to the lip runs just below the roots. NerveGuard is my simulation of a safety layer for that moment. | | **he confirms the clinical sentence** |
| 4 | 0:24-0:30 | Lock-in (plan) | Architecture card: Linux host (tracking, graphics) → UDP → QNX: io thread 200 → MsgSend → safety thread 250 → cut-off. | Linux draws the picture. QNX makes the decision. I'll show you the cut-off, what happens when parts fail, and the default that nearly broke it. | Linux draws it. QNX guards it. | README |
| 5 | 0:30-0:52 | **Loop 1**: the cut-off | Split screen: live view (left), terminal `./run.sh breach` (right). Zoom on the `CUTOFF (proximity): latched at seq=4444, distance=2.00 mm, decision latency=2.3 us` line. | Here the simulated tip walks toward the nerve, a thousand positions a second. A priority-250 safety thread measures the distance on every packet. At two millimetres, packet 4444, it cuts the power. The decision took about two microseconds. The bur stops. The hand doesn't, because the guard removes power. It can't stop a hand. | packet 4444 · 2.00 mm | `run.sh breach` |
| 6 | 0:52-0:56 | Turn | Same frame, frozen on POWER OFF. | But a demo that works when nothing breaks proves very little. | | |
| 7 | 0:56-1:14 | **Loop 2**: crash | `./run_isolation.sh`, second case. Zoom: `gfx exit status=139 (139/11 = SIGSEGV)`, then `CUTOFF (proximity): latched at seq=4444`. | So I crash the graphics on purpose. Four threads eat every CPU, then the renderer dies with a segmentation fault. The guard is a separate process. It still cuts off at the same packet, 4444. | renderer crashed · cut-off still 4444 | `run_isolation.sh` |
| 8 | 1:14-1:34 | **Loop 3**: kill the guard | Split: live view + terminal `./run.sh kill`. Zoom: `CUTOFF (guardd exited): guardd killed by signal 9; output OFF`. View shows POWER OFF, "no fresh status". | Therefore I killed the guard itself, in the middle of a run. A supervisor process sees it die and holds the output off. And the screen drops the power too, because the guard stopped reporting. | guard killed · output OFF | `run.sh kill` |
| 9 | 1:34-1:44 | Proof montage | `tools/verify.sh`, sped up (label "8x"), ending on `10/10 PASS`. | Corrupted readings, a silent tracker, lost packets, a frozen sender. Ten fault scenarios, ten passes on QNX. | 10/10 PASS | `verify.sh` |
| 10 | 1:44-1:52 | **Re-hook** | Black card, white text. | But every one of those runs assumed the safety thread really runs at priority 250. It didn't. | It wasn't 250 | |
| 11 | 1:52-2:10 | **Loop 4**: the QNX lesson | `tools/ab-priority.sh`. Zoom: `200..200 (channel default)` beside `250..250 (channel fixed-priority)`. | By default, a QNX thread that receives a message borrows the sender's priority. Our safety thread was quietly running at 200, the priority of the thread feeding it. Think of a lifeguard who takes the rank of whoever spoke to him last. | 200, not 250 | `ab-priority.sh` |
| 12 | 2:10-2:30 | **Payoff** (the twist) | `tools/ab-midprio.sh` output, then a comparison card: default channel **1,999 ms** / fixed-priority **20 ms**. | So I added a load at priority 225, between the two, and stopped the input. With QNX's default channel, the watchdog fired after two thousand milliseconds. With one channel flag, fixed priority, it fired after twenty. Same code. About a hundred times faster. | **1,999 ms vs 20 ms** | F4, 2 runs each |
| 13 | 2:30-2:40 | Honest limit | The comparison card stays; label bar. | These are emulator timings, two runs each, and this is a simulation, not a medical device. But the lesson is real: on QNX, priority is something you set, not something you assume. | | TIMING_STUDY, README |
| 14 | 2:40-2:50 | **End** | End card, held 3 s: "NerveGuard. Linux draws it. QNX guards it." + repo URL + "QNX SDP 8.0 · QEMU · C · MIT · Simulation only". | Twenty milliseconds, not two seconds. Linux draws it. QNX guards it. NerveGuard. | repo link | |

## Recording guide

### Before you start
1. Close Chrome tabs and other heavy programs (the VM needs about 2 GB).
2. Windows display at 1920 x 1080 if possible. Terminal font **18 pt or larger** (Windows Terminal: Settings, Ubuntu profile, Appearance, Font size).
3. Open two WSL windows (Windows + R, `wsl`) and run in both: `cd "/mnt/c/Users/Dr Yatin/Desktop/NerveGuard"`.
4. Window 1: `python3 sim/view.py`. Open `http://localhost:8765` in the browser.
5. Window 2: `tools/boot-qemu.sh ~/qnx/qemu-img2/qemu`, then `tools/wait-for-vm.sh`.
6. Put the browser on the left half of the screen and window 2 on the right half (Windows + Left / Windows + Right).
7. Start each recording with **Windows + Shift + R** (Snipping Tool), drag over the whole screen, then press Start. Stop it from the Snipping Tool bar. Save each clip with the name below into `Desktop\NerveGuard-video\raw\` (a new folder outside the repo).

### Screen takes (no voice; the voice is recorded separately)

| Take | For shots | What to run in window 2 | File name |
|---|---|---|---|
| A | 1, 5, 6 | `./run.sh breach` (record from just before Enter until the run ends) | `A-breach.mp4` |
| B | 2 | `ssh -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -i ~/.ssh/qnx_vm qnxuser@127.0.0.1 uname -sr` | `B-uname.mp4` |
| C | 7 | `./run_isolation.sh` | `C-isolation.mp4` |
| D | 8 | `./run.sh kill` | `D-kill.mp4` |
| E | 9 | `bash tools/verify.sh` (about 3 min; it is sped up in the edit) | `E-verify.mp4` |
| F | 11 | `bash tools/ab-priority.sh` | `F-abprio.mp4` |
| G | 12 | `bash tools/ab-midprio.sh` (about 1 min) | `G-abmid.mp4` |

Do each take twice. Keep both. When done: `tools/boot-qemu.sh ~/qnx/qemu-img2/qemu stop`.

Note for take G: the live view shows power OFF within the host's 20 ms rule in **both** variants, because the host only sees the statuses stop. The 1,999 ms vs 20 ms difference is measured **inside the guest** and appears only in the terminal `CUTOFF (watchdog)` lines. So shot 12 uses the terminal and a card, not the view.

### Face take (shot 3)
- Phone in landscape on a stand, at eye level, about one metre away. Light from a window in front of you, not behind.
- Plain background: no clinic name, no certificates with numbers, no patients.
- Say the shot-3 line looking into the lens. Three takes. File: `H-face-1.mp4`, `-2`, `-3`.

### Voice (all shots except 3, which uses the face take's own sound)
- Quiet room, phone or headset microphone 15-20 cm from your mouth.
- Record **one line at a time** (each row's voice line), not the whole script in one go. Two takes per line.
- About 50% more energy than normal speech. Let each line end going down, not up. A short breath before the key numbers: "two microseconds", "two thousand milliseconds", "twenty".
- Files: `V01.m4a` to `V14.m4a` (skip V03).

### What I make, and the edit
- I make the cards: architecture (shot 4), re-hook (shot 10), comparison (shot 12), end card (shot 14), and the label bar.
- After your recordings, I build the timeline from your voice lines: each shot cut to the length of its line, captions = your words in a bar below the screen recording, no silence over 1.5 s.
- Music: none, or a quiet royalty-free bed under the voice. No MusicGen, no copyrighted music (rule).

## Gate audit (Kallaway step 9)

| Check | Result |
|---|---|
| One subject, one question | PASS: the guard + the one flag; "why 2 s instead of 20 ms?" |
| Hook alone, aligned picture/text/voice in 3 s | PASS: drill + nerve + "20 ms vs 2 seconds" said and shown |
| Topic in 1-2 s, value by about 12 s | PASS: drill and nerve at 0:00; QNX 8.0 proof at 0:09 |
| Lock-in confirms hook, real proof | PASS: real dentist + real QNX runs; no invented proof |
| But/therefore, no "and then" | PASS: shot 6 "But", shot 8 "Therefore", shot 10 "But", shot 12 "So" |
| Re-hooks every 25-30 s, 5-7 loops | PASS: turns at 0:52, 1:44 and 2:10; 5 loops |
| Reveal better than expected and logical | PASS: shot 11 plants the cause, shot 12 measures the cost |
| Hard idea said twice | PASS: priority inheritance said plainly, then as the lifeguard |
| Main loop closed, last line echoes hook | PASS: "Twenty milliseconds, not two seconds" |
| One CTA, by goal | PASS: end card with the repo only |
| Every claim sourced | PASS: source column; clinical sentence in shot 3 needs his confirmation |
| House rules | PASS: no registration number, no clinic, no patients, no AI face, own voice, no MusicGen |
| Under 3:00 | 420 words, about 2:43 at his pace; must be checked after the voice takes |

**Open for him:** (1) the shot-3 wording about the nerve; (2) "about a hundred times faster": 1,999.5 / 20.3 = 98.5.
