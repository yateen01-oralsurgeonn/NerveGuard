# Build and run NerveGuard (for judges)

**Target:** QNX SDP **8.0** (`com.qnx.qnx800` 8.0.0.00141T202311271501L), x86_64, running in **QEMU** using QNX's own *Quick Start Target Image for QEMU* (`com.qnx.qnx800.quickstart.qemu`, build 20260902).
**Toolchain:** `qcc -Vgcc_ntox86_64` (`x86_64-pc-nto-qnx8.0.0` GCC from the SDP). **Host:** Ubuntu 24.04 (we used WSL2 on Windows 11), QEMU 8.2.2, Python 3.
**Scope:** simulation only: synthetic geometry, no patient data, not a medical device. Timings are **QEMU emulator timings**, not hardware.

Downloads total roughly 6 GB (SDP plus the QEMU image). If you already have SDP 8.0 and the QEMU quick-start image, skip to step 3.

**What we tested:** steps 3 to 5 end to end on our machine (Windows 11 + WSL2 Ubuntu 24.04, KVM), and the step 1-2 commands as we ran them on that machine. **Not tested:** QNX's own `unpack_qemu_image.sh` (we unpacked the same archive parts with `cat ... | tar xz`), and a full install on a clean second machine.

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
./run_isolation.sh     # CPU-saturating "graphics" process crashes mid-run; the cut-off must still fire
```
If your SDP is not in `~/qnx/qnx800`, set `QNX_ROOT=/path/to/qnx800` first.
Each script builds `qnx/guardd.c` with `qcc`, copies it to the guest, runs it as root (needed for the real-time priorities), streams a simulated tool path from `sim/sim.py` at 1 kHz over UDP, and prints the result. Per-packet logs land in `build/latency_*.csv`.

### What a correct `./run.sh breach` looks like
```
guardd: safety thread started at SCHED_FIFO priority 250
guardd: io thread started at SCHED_FIFO priority 200
packets=5000  latency_us: min=~1 mean=~5 p50=~2 p99=~20-90 max=hundreds-to-thousands
CUTOFF (proximity): latched at seq=4444, distance=2.00 mm, decision latency=~2-15 us (< 20000 us target: YES)
watchdog (20 ms): 0 expiry(ies)
safety thread priority while handling packets: 250..250 (channel fixed-priority)
```
Other scenarios: `./run.sh nan` must print `CUTOFF (bad input): latched at seq=2500`; `./run.sh dropout` must print `CUTOFF (watchdog): no input for 20 ms after seq=2499`; `./run.sh safe` must print `CUTOFF: not triggered` and `watchdog (20 ms): 0 expiry(ies)`.
The last line is the check that the safety thread really runs at 250 while working. With QNX's default channel it would show `200..200`: the receiving thread inherits the sending I/O thread's priority. `tools/ab-priority.sh` builds both variants and shows the difference.
The cut-off packet (**4444**) is deterministic because the synthetic path is. The microsecond figures vary run to run on QEMU. If you see `WARNING cannot set ... priority`, `guardd` is not running as root in the guest.
`./run_isolation.sh` prints two cases; in the second the `gfx` process exits with status 139 (SIGSEGV) and the cut-off still latches at packet 4444.

## 6. Where to look in the code
- `qnx/guardd.c`: the QNX part. I/O thread (SCHED_FIFO 200) receives UDP and `MsgSend`s to the safety thread (SCHED_FIFO 250), which computes distance-to-nerve and latches the simulated cut-off. `ClockCycles()` timing.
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
