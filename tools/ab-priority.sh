#!/bin/bash
# A/B: default QNX channel (priority inheritance) vs _NTO_CHF_FIXED_PRIORITY. Prints the priority
# the safety thread actually ran at while handling packets.
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
ssh_g() { ssh -p 2222 $OPT qnxuser@127.0.0.1 "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
mkdir -p "$HERE/build"; python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv" >/dev/null
for v in 0 1; do
    qcc -Vgcc_ntox86_64 -Wall -O2 -DFIXED_PRIO=$v -o "$HERE/build/guardd_fp$v" "$HERE/qnx/guardd.c" -lm -lsocket
done
scp -P 2222 $OPT "$HERE/build/guardd_fp0" "$HERE/build/guardd_fp1" "$HERE/build/nerve.csv" qnxuser@127.0.0.1:/data/home/qnxuser/ >/dev/null
for v in 0 1; do
    echo "===== FIXED_PRIO=$v"
    ssh_g "sudo slay -f guardd_fp0 2>/dev/null; sudo slay -f guardd_fp1 2>/dev/null; cd ~; chmod +x guardd_fp$v; (sudo ./guardd_fp$v nerve.csv latency.csv > run.out 2> run.err &)"
    sleep 2
    python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 breach --hz 1000 --seconds 5 >/dev/null
    sleep 2
    ssh_g "cat ~/run.out"
done
