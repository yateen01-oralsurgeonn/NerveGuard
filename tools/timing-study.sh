#!/bin/bash
# Repeat the breach scenario many times and keep every per-packet latency log.
# Usage: tools/timing-study.sh <baseline|loaded> [runs=30]
#   baseline : guardd alone
#   loaded   : guardd + gfx (4 threads pegging all CPUs; gfx never crashes here, pure CPU load)
# Output: build/study/<label>/run_NN.csv  (then: python3 tools/analyze.py build/study/<label>)
set -e
LABEL=${1:?baseline|loaded}; RUNS=${2:-30}
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
G="qnxuser@127.0.0.1"
ssh_g() { ssh -p 2222 $OPT $G "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
OUT="$HERE/build/study/$LABEL"; mkdir -p "$OUT" "$HERE/build"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv" >/dev/null
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/gfx" "$HERE/qnx/gfx.c" -lm
scp -P 2222 $OPT "$HERE/build/guardd" "$HERE/build/gfx" "$HERE/build/nerve.csv" $G:/data/home/qnxuser/ >/dev/null
ssh_g "chmod +x ~/guardd ~/gfx"
for i in $(seq -w 1 "$RUNS"); do
    ssh_g "sudo slay -f guardd 2>/dev/null; sudo slay -f gfx 2>/dev/null; cd ~; (sudo ./guardd nerve.csv latency.csv > run.out 2> run.err &)"
    sleep 2
    [ "$LABEL" = "loaded" ] && { ssh_g "cd ~; (./gfx 0 4 > gfx.log 2>&1 &)"; sleep 1; }
    python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 breach --hz 1000 --seconds 5 >/dev/null
    sleep 2
    scp -P 2222 $OPT $G:/data/home/qnxuser/latency.csv "$OUT/run_$i.csv" >/dev/null
    ssh_g "sudo slay -f gfx 2>/dev/null; true"
    echo "$LABEL run $i/$RUNS done"
done
