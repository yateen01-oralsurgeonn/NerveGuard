#!/bin/bash
# /dev/nerveguard demo: read the guard's status file before, during and after a cut-off, as the
# ordinary user qnxuser, and show that writing to it is refused. A 10 s breach run is used so the
# cut-off (about 8.9 s in) is well clear of the end of the run, when guardd exits and the file goes.
# Same prerequisites as run.sh. Simulation only; QEMU emulator timings.
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
G="qnxuser@127.0.0.1"
ssh_g() { ssh -p 2222 $OPT $G "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
mkdir -p "$HERE/build"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv" >/dev/null
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardsup" "$HERE/qnx/guardsup.c"
scp -P 2222 $OPT "$HERE/build/guardd" "$HERE/build/guardsup" "$HERE/build/nerve.csv" $G:/data/home/qnxuser/ >/dev/null
ssh_g "sudo slay -f guardd 2>/dev/null; sudo slay -f guardsup 2>/dev/null; cd ~ && chmod +x guardd guardsup && rm -f run.out run.err && ( (sudo ./guardsup ./guardd nerve.csv latency.csv > run.out 2> run.err) > /dev/null 2>&1 < /dev/null & )"
sleep 2
echo "===== before any packet:  ls -l /dev/nerveguard; cat /dev/nerveguard"
ssh_g "ls -l /dev/nerveguard; cat /dev/nerveguard"
python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 breach --hz 1000 --seconds 10 > "$HERE/build/dev-status.host" &
SIM=$!
sleep 4
echo "===== about 4 s into the run (power on, tip approaching)"
ssh_g "cat /dev/nerveguard"
sleep 5.4
echo "===== about 9.4 s into the run (after the cut-off)"
ssh_g "cat /dev/nerveguard"
echo "===== try to switch it back on:  echo on > /dev/nerveguard"
ssh_g "echo on > /dev/nerveguard" 2>&1 && echo "WRITE ACCEPTED (unexpected)" || echo "write refused (expected: the file is read-only)"
wait $SIM
sleep 2
echo "===== after the run:  ls /dev/nerveguard"
ssh_g "ls /dev/nerveguard 2>&1 || true"
echo "===== guardd report"
ssh_g "grep -E '^(CUTOFF|ENABLE)' ~/run.out; grep -E 'nerveguard|STATE' ~/run.err"
echo; echo "NOTE: emulator timings (QEMU), not hardware. Simulation only."
