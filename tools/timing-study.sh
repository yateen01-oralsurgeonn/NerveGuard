#!/bin/bash
# Repeat one scenario many times and keep every per-packet latency log, the guest report and the
# sender's lines for each run.
# Usage: tools/timing-study.sh <label> [runs=30] [scenario=breach] [seconds=5]
#   label "loaded": guardd + gfx (4 threads pegging all CPUs; gfx never crashes here, pure CPU load)
#   any other label: guardd alone
# Output: build/study/<label>/run_NN.csv (latency log), run_NN.out (guardd report), run_NN.host
#         (sim.py lines), and build/study/BUILD_INFO.txt (commit, compiler, QEMU command).
# Then: python3 tools/analyze.py build/study/<label> ...
# A failed run or a false stop is reported as it is, never rerun and replaced (DEMO-SPEC 3).
set -e
LABEL=${1:?usage: timing-study.sh <label> [runs] [scenario] [seconds]}; RUNS=${2:-30}
SCEN=${3:-breach}; SECS=${4:-5}
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
G="qnxuser@127.0.0.1"
ssh_g() { ssh -p 2222 $OPT $G "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
OUT="$HERE/build/study/$LABEL"; mkdir -p "$OUT" "$HERE/build"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv" >/dev/null
SHAPE=nerve.csv                                   # scenario sinus: guardd gets the sinus floor instead
if [ "$SCEN" = sinus ]; then python3 "$HERE/sim/sim.py" sinus "$HERE/build/sinus.csv" >/dev/null; SHAPE=sinus.csv; fi
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/gfx" "$HERE/qnx/gfx.c" -lm
ssh_g "sudo slay -f guardd 2>/dev/null; sudo slay -f gfx 2>/dev/null; sleep 1; true"   # a running gfx blocks the copy
scp -P 2222 $OPT "$HERE/build/guardd" "$HERE/build/gfx" "$HERE/build/$SHAPE" $G:/data/home/qnxuser/ >/dev/null
ssh_g "chmod +x ~/guardd ~/gfx"
{
    echo "== $LABEL: $RUNS x $SCEN, $SECS s each, started $(date '+%Y-%m-%d %H:%M:%S')"
    echo "commit (repo):     $(git -C "$HERE" log -1 --format=%h)"
    echo "commit (guardd.c): $(git -C "$HERE" log -1 --format=%h -- qnx/guardd.c)"
    echo "working tree:      $(git -C "$HERE" status --porcelain -- qnx sim tools | wc -l) changed file(s) under qnx/ sim/ tools/"
    echo "compiler:          $(qcc -Vgcc_ntox86_64 --version 2>&1 | head -1)"
    echo "guest:             $(ssh_g 'uname -sr')"
    echo "QEMU command:      $(ps -o args= -C qemu-system-x86_64 | head -1)"
    echo
} >> "$HERE/build/study/BUILD_INFO.txt"
for i in $(seq -w 1 "$RUNS"); do
    ssh_g "sudo slay -f guardd 2>/dev/null; sudo slay -f gfx 2>/dev/null; cd ~; sudo rm -f latency.csv run.out run.err; (sudo ./guardd $SHAPE latency.csv > run.out 2> run.err &)"
    sleep 2
    [ "$LABEL" = "loaded" ] && { ssh_g "cd ~; (./gfx 0 4 > gfx.log 2>&1 &)"; sleep 1; }
    python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 "$SCEN" --hz 1000 --seconds "$SECS" > "$OUT/run_$i.host" 2>&1 || true
    sleep 2
    ssh_g "cat ~/run.out" > "$OUT/run_$i.out" || true
    if ssh_g "test -f ~/latency.csv"; then
        scp -P 2222 $OPT $G:/data/home/qnxuser/latency.csv "$OUT/run_$i.csv" >/dev/null
    else
        echo "$LABEL run $i: guardd wrote no latency log" | tee -a "$OUT/MISSING.txt"
    fi
    ssh_g "sudo slay -f gfx 2>/dev/null; true"
    echo "$LABEL run $i/$RUNS done: $(grep -m1 '^CUTOFF' "$OUT/run_$i.out" 2>/dev/null || echo 'no report')"
done
