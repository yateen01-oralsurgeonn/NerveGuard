#!/bin/bash
# Build guardd for QNX 8.0 (x86_64), copy to the QEMU guest, run a scenario, fetch the log.
# Usage: ./run.sh [breach|safe]     Run as the normal user (the QNX licence is per-user), inside WSL.
# Needs: QNX SDP at ~/qnx/qnx800, VM up with SSH on :2222 (key ~/.ssh/qnx_vm) and UDP 5005 forwarded.
set -e
MODE=${1:-breach}
HERE="$(cd "$(dirname "$0")" && pwd)"
KEY=$HOME/.ssh/qnx_vm
SSHO="-p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
G="qnxuser@127.0.0.1"
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
mkdir -p "$HERE/build"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv"
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
scp -P 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes \
    "$HERE/build/guardd" "$HERE/build/nerve.csv" $G:/data/home/qnxuser/
ssh $SSHO $G "sudo slay -f guardd 2>/dev/null; cd ~ && chmod +x guardd && (sudo ./guardd nerve.csv latency.csv > run.out 2> run.err &)"
sleep 2
python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 "$MODE" --hz 1000 --seconds 5
sleep 2
echo "---- guardd stderr ----";  ssh $SSHO $G "cat ~/run.err"
echo "---- guardd result ----";  ssh $SSHO $G "cat ~/run.out"
scp -P 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes \
    $G:/data/home/qnxuser/latency.csv "$HERE/build/latency_$MODE.csv"
echo "latency log: $HERE/build/latency_$MODE.csv"
