# NerveGuard: Devpost submission text

Written 2026-11-30 from README.md, docs/BUILD_AND_RUN.md, docs/TIMING_STUDY.md and storyboard v4; "Inspiration" in Dr. Yatin's voice, at his request.

---

## Form fields

| Field | Value |
|---|---|
| Project name | NerveGuard |
| Tagline (short) | A QNX safety guard that cuts a simulated dental drill's power near a nerve or the sinus, and the one channel flag that decides 20 ms or 2 s. |
| Category | Robotics & Medical |
| Bonus | Best Use of QNX-specific Technologies |
| Repository | https://github.com/yateen01-oralsurgeonn/NerveGuard |
| Video | https://youtu.be/6_NEcdH3Xfc (2:58) |
| Licence | MIT |
| Built with | qnx, qnx-sdp-8.0, qemu, c, python, message-passing, resource-manager, sched-fifo, real-time, wsl2 |
| Target | QNX SDP 8.0 on QEMU (x86_64, KVM), toolchain `qcc -Vgcc_ntox86_64` |

---

## Inspiration

I'm a dentist in India. Two places in the mouth make every surgeon slow down.

In the **lower jaw**, the nerve that gives feeling to the lip and chin runs in a canal just below the roots of the back teeth. In the **upper jaw**, the maxillary sinus, an air space, sits just above them, often separated by only a thin floor of bone. Wisdom-tooth removal and implant placement both mean drilling close to one of them. If the drill goes a little too deep, the patient can be left with a numb lip, sometimes for good, or with an opening into the sinus that needs another procedure to close.

Today the only thing between the drill and those structures is the surgeon's hand and judgement. Guided surgery and navigation systems can already tell where the drill tip is. What I wanted to explore was the next step: a separate safety layer that **removes drill power** when the tip comes too close, keeps it off, and fails safe when its own inputs or programs fail. A layer like that has to answer on time, every time, even when the computer is busy with graphics or something crashes. That is exactly the job of a real-time operating system, so I built a simulation of that layer on QNX.

NerveGuard is that simulation: synthetic jaws, a simulated drill, and a real QNX 8.0 guard. It is not a medical device and makes no clinical claims.

## What it does

NerveGuard is a simulation. A Linux host streams a synthetic drill-tip position at 1,000 packets a second. On QNX 8.0, `guardd` measures the distance from the tip to a protected structure on every packet and cuts the (simulated) handpiece power when it comes within 2.0 mm. The cut-off latches; only a new run turns the power on again.

- **Two structures, one guard.** Lower jaw: a synthetic nerve canal. Upper jaw: a synthetic sinus floor. The same unchanged `guardd` protects either one; it is given the structure as a shape.
- **Fail-safe by design.** The output starts OFF and comes ON only after 50 valid packets in sequence. It latches OFF on: proximity, a non-finite reading, 20 ms of silence (watchdog), 5 packets lost in a row, or a repeated sequence number.
- **A supervisor.** `guardsup` (priority 251) starts `guardd` and holds the output OFF the moment `guardd` dies for any reason. If `guardd` hangs, its heartbeat stops and the supervisor cuts the output after 50 ms and kills it.
- **A case explainer (local AI, outside the safety path).** After a run, a model on the same computer (Ollama, `gemma4:e2b`) puts the events into easier words. Code writes the facts from the guard's log first; the model only rewords them, and its text is hidden if it adds a number or misstates the power. QNX decides; the AI never does.
- **Isolation.** A stand-in renderer runs on the same QNX system, eats every CPU and then crashes with a segmentation fault; in our runs the cut-off still came at the same packet.
- **A read-only status device.** Any program can `cat /dev/nerveguard`; nothing can write it back on.
- **A live view** in the browser: the structure, the 2 mm region, the tip and POWER ON / OFF.
- **12 scenarios, checked automatically** by `tools/verify.sh` against exact expected outputs: `12/12 PASS` on QNX (the video shows 11; the hang scenario and the explainer were added after it).

Simulation only: synthetic geometry, no patient data, not a medical device, no clinical claims.

## How we built it

Everything that decides runs on QNX SDP 8.0, on the QNX quick-start image in QEMU (KVM, WSL2 on Windows 11), in C built with `qcc`. The host side (simulator and live view) is Python with the standard library only.

QNX-specific parts, all in `qnx/guardd.c` and `qnx/guardsup.c`:

- **Native message passing**: the io thread (`SCHED_FIFO` 200) receives UDP and passes each packet with `MsgSend` to the safety thread (`SCHED_FIFO` 250), which uses `MsgReceive` / `MsgReply`.
- **`_NTO_CHF_FIXED_PRIORITY`** on that channel, so the safety thread keeps priority 250 while it works (see Challenges).
- **`TimerTimeout`** kernel timeout on `MsgReceive`: the 20 ms input watchdog.
- **`ClockCycles()` + `SYSPAGE`**: cycle-level decision timing inside the guest.
- **Resource manager** (`resmgr_attach`, `iofunc`, `dispatch_*`): the read-only `/dev/nerveguard`, served on its own channel and thread at ordinary priority.
- **`posix_spawn` + `waitpid`** in `guardsup`, the supervisor at priority 251.
- **QNX pulses as a heartbeat**: a `timer_create` pulse reaches the safety thread every 10 ms; the safety thread answers with `MsgSendPulse` to `guardsup`, which waits with `MsgReceivePulse` and `TimerTimeout`. See `qnx/heartbeat.h`.

## Challenges we ran into

- **Our first design ran the safety thread at the wrong priority.** A QNX thread receiving a message runs at the *sender's* priority. Our safety thread, meant to run at 250, was running at 200 the whole time. `tools/ab-priority.sh` proves it (`200..200` against `250..250`). To show what that costs, `tools/ab-midprio.sh` adds a load at priority 225, between the two. It starves the io thread, so packets stop arriving. In our first design (default channel), the watchdog fired after **1,999.5 / 1,999.4 / 1,997.1 ms**. In our fixed design (`_NTO_CHF_FIXED_PRIORITY`): **20.3 / 20.7 / 20.7 ms**. One flag, about a hundred times faster (three runs each, emulator timings).
- **A fail-dangerous bug.** A corrupted reading gives a NaN distance, and `NaN < 2.0` is false, so bad input would never trip. A non-finite distance is now treated as distance 0 (the `nan` scenario).
- **UDP loss is real.** An early timing study lost 282 of 150,000 packets. That led to the 20 ms watchdog and the sequence checks.
- **False stops, reported, not hidden.** In the final study, one five-minute safe run in twelve cut off falsely when a packet reached the guest more than 20 ms late while the laptop was short of memory, and one `sinus` run in 30 did the same while a browser was redrawing the live view on the same laptop. Both were in the safe direction. Neither was rerun or replaced.
- **Setting up QNX on Windows**: licence activation that only showed the key inside an error message, stale package metadata, and KVM inside WSL2. The fixes are in BUILD_AND_RUN's troubleshooting table.

## Accomplishments that we're proud of

All figures: QNX guest on QEMU, emulator timings, decision time inside the guest (not response time). The timing study ran on `guardd.c` at commit `833bc70`, before the heartbeat was added.

- **Decision time at the cut-off packet: max 8.3 µs** over 60 breach runs (30 with every CPU saturated by a lower-priority process). No packet in 300,000 took more than 20 ms.
- **Watchdog: 30 of 30** dropout runs cut off, 20.3 to 21.2 ms after the last packet.
- **Upper jaw: 30 of 30** `sinus` runs cut off at the same packet; max 23.2 µs at the cut-off.
- **The renderer crash** (SIGSEGV, all CPUs busy) and **killing the guard** both leave the output OFF.
- **Every limit is written down**: 24 known limits in the README, from "the supervisor runs on the same computer, not an independent hardware circuit" to "host and guest timings are never subtracted".

## What we learned

- On QNX, priority is something you set, not something you assume. Priority inheritance through message passing is a feature, but a safety thread needs `_NTO_CHF_FIXED_PRIORITY`, and you need to measure the priority it actually ran at.
- A safety demo that only works when nothing breaks proves little. Most of the work went into the failures: bad input, silence, lost and frozen packets, a crashing neighbour, a killed guard.
- Report every run as it came out. The two false stops taught us more about the host than any clean run did.

## What's next for NerveGuard

- One `guardd` that loads several named structures, each with its own shape and margin, and reports which one tripped.
- A supervisor that is itself watched.
- Real hardware: a QNX board, a measured worst case, and an independent hardware interlock on the power line.
- Authenticated, time-stamped input from a real tracker, with tracking uncertainty in the distance.

## How the project was built during the hackathon

The first commit is on 10 Nov 2026, inside the submission period. All code and documents were written for this hackathon.

## Build and run

See `docs/BUILD_AND_RUN.md` in the repo: QNX SDP 8.0, the QNX quick-start image on QEMU, `qcc -Vgcc_ntox86_64`, then `./run.sh <scenario>` or `tools/verify.sh`.
