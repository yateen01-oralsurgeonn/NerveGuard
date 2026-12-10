# Build and run NerveGuard (for judges)

**Target:** QNX SDP **8.0** (`com.qnx.qnx800` 8.0.0.00141T202311271501L), x86_64, running in **QEMU** using QNX's own *Quick Start Target Image for QEMU* (`com.qnx.qnx800.quickstart.qemu`, build 20260902).
**Toolchain:** `qcc -Vgcc_ntox86_64` (`x86_64-pc-nto-qnx8.0.0` GCC from the SDP). **Host:** Ubuntu 24.04 (we used WSL2 on Windows 11), QEMU 8.2.2, Python 3.
**Scope:** simulation only: synthetic geometry, no patient data, not a medical device. Timings are **QEMU emulator timings**, not hardware.

Downloads total roughly 6 GB (SDP plus the QEMU image). If you already have SDP 8.0 and the QEMU quick-start image, skip to step 3.

**What we tested:** steps 3 and 4 end to end on our machine (Windows 11 + WSL2 Ubuntu 24.04, KVM), step 5 in full on the final code (all eleven `run.sh` scenarios at commit `833bc70`, then all twelve after the heartbeat through `tools/verify.sh`, `run_isolation.sh`, `tools/ab-priority.sh`, `tools/dev-status.sh`; see the note under step 5); and the step 1-2 commands as we ran them on that machine. **Not tested:** QNX's own `unpack_qemu_image.sh` (we unpacked the same archive parts with `cat ... | tar xz`), and a full install on a clean second machine.

## 0. Host prerequisites
```
sudo apt install qemu-system-x86 qemu-utils python3 openssh-client
```
Optional but recommended: KVM (`/dev/kvm` writable by you). Without it the scripts fall back to software emulation, which still works but boots slowly.
Run everything **as your normal user, not root**: the QNX licence and `qcc` are tied to the user who installed the SDP.

## 1. Install QNX SDP 8.0 (free non-commercial licence)
1. Create a myQNX account and request the free *QNX SDP 8.0 non-commercial* licence at https://www.qnx.com/products/everywhere/. In the myQNX License Manager, accept and deploy it to your own account email.
2. Install QNX Software Center from https://www.qnx.com/download/group.html?programid=29178.
3. Install the SDP. Either use the Software Center GUI, or the command line (replace `PW` handling to suit; the `read -s` keeps it out of shell history):
```
cd ~/qnx/qnxsoftwarecenter
read -s -p "myQNX password: " PW; echo
./qnxsoftwarecenter_clt -myqnx.user YOU@EXAMPLE.COM -myqnx.password "$PW" -syncLicenseKeys
./qnxsoftwarecenter_clt -myqnx.user YOU@EXAMPLE.COM -myqnx.password "$PW" -addLicenseKey <KEY>     # only if the install below says the key is not activated
./qnxsoftwarecenter_clt -myqnx.user YOU@EXAMPLE.COM -myqnx.password "$PW" -mirrorBaseline qnx800
./qnxsoftwarecenter_clt -myqnx.user YOU@EXAMPLE.COM -myqnx.password "$PW" -installBaseline com.qnx.qnx800 -destination $HOME/qnx/qnx800
```
(See *Troubleshooting* if the install complains about a licence or a missing `com.qnx.qnx800.target`.)

## 2. Install and unpack the QEMU quick-start image
```
./qnxsoftwarecenter_clt -myqnx.user YOU@EXAMPLE.COM -myqnx.password "$PW" -installPackage com.qnx.qnx800.quickstart.qemu -destination $HOME/qnx/qnx800
cd $HOME/qnx/qnx800/images/qemu && ./unpack_qemu_image.sh       # about 2.5 GB, a few minutes
```
This produces a `qemu/` folder holding `output/ifs.bin` and `output/disk-qemu.vmdk`. Note its path, `IMG`. **Do not run `mkqnximage --build` on it**: it needs files only QNX's build server has and will overwrite the image.

## 3. Boot the QNX guest
```
cd <this repo>
tools/boot-qemu.sh "$IMG"          # forwards host 127.0.0.1:2222 -> guest ssh, and UDP 5005 -> guardd
```
Stop it later with `tools/boot-qemu.sh "$IMG" stop`. First boot takes about a minute with KVM.

## 4. Set up SSH key login (one time)
```
ssh-keygen -t ed25519 -N "" -f ~/.ssh/qnx_vm
ssh -p 2222 -o StrictHostKeyChecking=no qnxuser@127.0.0.1 \
  "mkdir -p ~/.ssh && chmod 700 ~/.ssh && echo '$(cat ~/.ssh/qnx_vm.pub)' > ~/.ssh/authorized_keys && chmod 600 ~/.ssh/authorized_keys && sync"
tools/wait-for-vm.sh               # prints "QNX 8.0.0" when key login works
```
The quick-start image has a default `qnxuser` account with passwordless `sudo`; on our copy (build 20260902) its password was `qnxuser`. If that differs on yours, check the QNX Everywhere documentation for the image. It is a throwaway local VM reachable only from your own machine (forwarded to 127.0.0.1).

## 5. Run the demos
```
./run.sh breach        # tool ends 1.0 mm from the nerve: cut-off expected
./run.sh safe          # tool stops 4.0 mm away: no cut-off expected
./run.sh nan           # one corrupted reading at packet 2500: cut-off expected (fail-safe on bad input)
./run.sh dropout       # sender silent for 200 ms half-way: watchdog cut-off expected
./run.sh gap           # packet 1000 never sent (tolerated), then 2500 to 2504: sequence-gap cut-off expected
./run.sh frozen        # sender repeats packet 2499 for ever: repeated-sequence cut-off expected
./run.sh idle          # no packets at all: the output must never come on
./run.sh badnerve      # invalid nerve file: guardd must refuse to start
./run.sh noend         # stream stops with no end marker: guardd must close the run by itself
./run.sh kill          # guardd gets SIGKILL mid-run: the supervisor must report the output OFF
./run.sh hang          # guardd is frozen mid-run: the supervisor must notice the missing heartbeat
./run.sh sinus         # upper jaw: guardd gets the sinus floor; the tip rises toward it: cut-off expected
./run_isolation.sh     # CPU-saturating "graphics" process crashes mid-run; the cut-off must still fire
tools/verify.sh        # runs all twelve run.sh scenarios and prints PASS or FAIL for each (about 3.5 minutes)
```
If your SDP is not in `~/qnx/qnx800`, set `QNX_ROOT=/path/to/qnx800` first.
Each script builds `qnx/guardd.c` and `qnx/guardsup.c` with `qcc`, copies them to the guest, starts `guardsup` as root (needed for the real-time priorities; it starts `guardd`), streams a simulated tool path from `sim/sim.py` at 1 kHz over UDP, and prints the result. Per-packet logs land in `build/latency_*.csv`. What the guest printed is kept in `build/out/<scenario>.err`, `.out` and `.status`.

**Run on QNX 8.0 / QEMU with the final `guardd.c` (commit `833bc70`):** all scenarios (`tools/verify.sh`: `10/10 PASS` on 2026-11-29; `11/11 PASS` with `sinus` on 2026-11-30) and `run_isolation.sh` (both cases cut off at packet 4444, `gfx` exit 139, 2026-11-30). `tools/ab-priority.sh` (`200..200` with the default channel, `250..250` with the fixed-priority channel) ran on 2026-11-29 with the code just before `/dev/nerveguard` was added. The expected lines below are measured results.

After the heartbeat was added (10 Dec 2026): `tools/verify.sh` printed `12/12 PASS` and `run_isolation.sh` cut off at packet 4444 in both cases.

### What a correct `./run.sh breach` looks like
```
---- stderr (live lines) ----
guardsup: started guardd pid=<pid>
guardd: safety thread started at SCHED_FIFO priority 250
guardd: io thread started at SCHED_FIFO priority 200
guardd: listening on UDP 5005, nerve points 200, threshold 2.0 mm
guardd: STATE STARTUP output=OFF
guardd: STATE ENABLED output=ON seq=50
guardd: STATE CUTOFF output=OFF seq=4444 reason=proximity
guardd: STATE ENDED output=OFF
---- result ----
packets=5000  latency_us: min=~1 mean=~5 p50=~2 p99=~20-90 max=hundreds-to-thousands
ENABLE: enabled at seq=50 after 50 valid in-sequence packets (startup resets=0)
CUTOFF (proximity): latched at seq=4444, distance=2.00 mm, decision latency=~2-15 us (< 20000 us target: YES)
watchdog (20 ms): 0 expiry(ies)
sequence: gaps=0 lost=0 max_gap=0 repeated=0 malformed=0
END: end marker received
safety thread priority while handling packets: 250..250 (channel fixed-priority)
NOTE: timings measured inside the QNX guest on QEMU = EMULATOR timings, not hardware.
SUPERVISOR: guardd exited normally (status 0); output OFF
---- guardsup exit status: 0 ----
```
The output starts OFF, comes ON after 50 valid in-sequence packets, and the cut-off at packet 4444 turns it OFF for the rest of the run.

Other scenarios, the line each must print:

| Scenario | Must print |
|---|---|
| `safe` | `CUTOFF: not triggered` and `watchdog (20 ms): 0 expiry(ies)` |
| `nan` | `CUTOFF (bad input): latched at seq=2500` |
| `dropout` | `CUTOFF (watchdog): no input for 20 ms after seq=2499` |
| `gap` | `CUTOFF (sequence gap): 5 packets lost before seq=2505 (limit 5)` and `sequence: gaps=2 lost=6 max_gap=5` |
| `frozen` | `CUTOFF (repeated sequence): seq=2499 arrived after seq=2499` |
| `idle` | `ENABLE: never enabled (packets=0, startup resets=0)` and `CUTOFF: not applicable (output was never enabled)` |
| `badnerve` | `REFUSED: invalid nerve file` and `SUPERVISOR: guardd refused to start (status 2); output OFF`; exit status 2 |
| `noend` | `END: no end marker; run closed after 1000 ms of silence` (and `CUTOFF (watchdog)`, which is correct: silence is silence) |
| `kill` | `CUTOFF (guardd exited): guardd killed by signal 9; output OFF`; exit status 137; no `packets=` line, because `guardd` never wrote its report |
| `hang` | `CUTOFF (guardd hung): no heartbeat for 50 ms; output OFF`; then `SUPERVISOR: hung guardd was killed; output OFF`; exit status 137 |
| `sinus` | `CUTOFF (proximity): latched at seq=4445, distance=2.00 mm` (upper jaw: `guardd` was given `sinus.csv`; start-up line `nerve points 861`). The live view draws the sinus floor, with the tool coming from below. |

The complete expected output of every scenario is in `docs/hackathon/expected/`. `tools/verify.sh` compares against it exactly, after replacing the measured values with `N`: the pid, the latency figures, a watchdog expiry count above 0, and the measured silence when it is 20.0 to 24.9 ms (a watchdog that fired later is a FAIL). One lost UDP packet shows as `gaps=1` and a FAIL for that scenario: run it again before reading anything into it.
The `safety thread priority while handling packets` line is the check that the safety thread really runs at 250 while working. With QNX's default channel it would show `200..200`: the receiving thread inherits the sending I/O thread's priority. `tools/ab-priority.sh` builds both variants and shows the difference.
The cut-off packet (**4444**) is deterministic because the synthetic path is. The microsecond figures vary run to run on QEMU. If you see `REFUSED: cannot set ... priority`, `guardd` is not running as root in the guest; it exits with status 4 instead of running at a wrong priority.
`./run_isolation.sh` prints two cases; in the second the `gfx` process exits with status 139 (SIGSEGV) and the cut-off still latches at packet 4444.

### The status file `/dev/nerveguard`
While `guardd` runs, any user in the guest can read its state as a file: `cat /dev/nerveguard`. `guardd` serves it as a QNX resource manager on its own channel and thread, at ordinary priority, separate from the safety thread. It has no write handler, so nothing can switch the output back on through it, and it disappears when `guardd` exits. `bash tools/dev-status.sh` reads it before, during and after a cut-off. Run on QNX 8.0 / QEMU, 2026-11-29 (10 s breach run, cut-off at packet 8887):
```
nr--r--r--  1 root root 0 2026-11-29 14:18 /dev/nerveguard
output:      OFF
state:       CUTOFF
reason:      proximity
cutoff_seq:  8887
last_seq:    9710
distance_mm: 1.26
echo on > /dev/nerveguard   ->  Permission denied
```

### Live view (optional)
In a second WSL terminal: `python3 sim/view.py`, then open `http://localhost:8765` in a browser on Windows. Leave it open and run any scenario. The page shows the nerve centreline, the 2 mm region, the tool tip (from the simulator), `guardd`'s distance and state, and POWER ON / OFF. Power is ON only while `guardd` keeps sending fresh ENABLED statuses (20 ms, host clock), so a killed guard also turns it OFF (`no fresh status`). The cut-off stops the bur's spokes; the tip keeps moving, because the guard removes power and does not stop the hand.

Each run also prints three host lines (run on QNX 8.0 / QEMU, 2026-11-29):
```
status: 5000 received for 5000 sent; round trip (host clock, QEMU user networking): median 0.28 ms, max 3.81 ms
power: ON at seq=50, OFF at seq=4444 (proximity)
```
`kill` gives `power: ON at seq=50, OFF at seq=<n> (no fresh status)`. `dropout` also gives `no fresh status`: the host notices the silence before the guard's watchdog status can arrive; the guard state line still shows `CUTOFF (watchdog)`. The round trip measures QEMU user networking and Python, not the guard; it is never compared with guest timings.

## 6. Where to look in the code
- `qnx/guardd.c`: the QNX part. I/O thread (SCHED_FIFO 200) receives UDP and `MsgSend`s to the safety thread (SCHED_FIFO 250), which keeps the simulated output off until 50 valid in-sequence packets have arrived, then computes distance-to-nerve and latches the simulated cut-off. `ClockCycles()` timing.
- `qnx/guardsup.c`: the supervisor. Starts `guardd`, waits for it to end for any reason and prints the final output state. It runs on the same computer as `guardd`; it is not an independent hardware circuit.
- `qnx/gfx.c`: the stand-in for the AR renderer that saturates the CPUs and crashes.
- `sim/sim.py`: synthetic nerve curve and tool-path generator.

## Troubleshooting
| Symptom | Fix |
|---|---|
| Install fails: `License key check failed: KAVC-XXXX-...: License key is not activated` | Copy the key from that error line and run `-addLicenseKey <that key>` as in step 1, then install again. (On our machine `-syncLicenseKeys` printed nothing and `-listLicenseKeys` stayed empty; the key was only visible in this error.) |
| Install fails: `requires 'package; com.qnx.qnx800.target' ... could not be found` | Your cached package list predates licence activation. Re-run `-mirrorBaseline qnx800` with your credentials, then install again. |
| `qcc` prints `You don't have a valid license` | You ran it as a different user (for example root) than the one who installed the SDP. |
| `Authentication failed` from the command-line tool | Wrong or empty password: re-run `read -s -p ... PW`. |
| `boot-qemu.sh` says KVM not usable | Add yourself to the `kvm` group (log out and in), or accept slow software emulation. |
| `ssh` refused on port 2222 right after boot | The guest is still booting; run `tools/wait-for-vm.sh`. |
| Guest shows `no such file ... /dev/screen` in `output/qemu.out` | Expected: the image is booted headless. |
