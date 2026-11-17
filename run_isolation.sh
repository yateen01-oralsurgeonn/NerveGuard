#!/bin/bash
# Isolation demo: a CPU-saturating "graphics" process crashes mid-run; the safety monitor must still cut off.
# Usage: ./run_isolation.sh        (same prerequisites as run.sh; run as the normal user inside WSL)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
G="qnxuser@127.0.0.1"
ssh_g() { ssh -p 2222 $OPT $G "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
mkdir -p "$HERE/build"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv"
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardsup" "$HERE/qnx/guardsup.c"
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/gfx" "$HERE/qnx/gfx.c" -lm
scp -P 2222 $OPT "$HERE/build/guardd" "$HERE/build/guardsup" "$HERE/build/gfx" "$HERE/build/nerve.csv" $G:/data/home/qnxuser/

run_case() {   # $1 label, $2 gfx crash_after (empty = no gfx)
    local label=$1 crash=$2
    echo; echo "=================== $label"
    ssh_g "sudo slay -f guardsup 2>/dev/null; sudo slay -f guardd 2>/dev/null; sudo slay -f gfx 2>/dev/null; cd ~; chmod +x guardd guardsup gfx; rm -f gfx.log"
    ssh_g "cd ~ && (sudo ./guardsup ./guardd nerve.csv latency.csv > run.out 2> run.err &)"
    sleep 2
    if [ -n "$crash" ]; then
        ssh_g "cd ~ && ((./gfx $crash 4 > gfx.log 2>&1; echo \"gfx exit status=\$? (139/11 = SIGSEGV)\" >> gfx.log) &)"
        sleep 1
    fi
    python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 breach --hz 1000 --seconds 5
    sleep 2
    [ -n "$crash" ] && { echo "--- gfx.log";  ssh_g "cat ~/gfx.log; sudo slay -f gfx 2>/dev/null; true"; }
    echo "--- guardd result"; ssh_g "cat ~/run.out"
    scp -P 2222 $OPT $G:/data/home/qnxuser/latency.csv "$HERE/build/latency_${label// /_}.csv" >/dev/null
}

run_case "baseline (no graphics process)" ""
run_case "graphics saturating all CPUs, crashes at 2 s" 2
echo; echo "NOTE: emulator timings (QEMU), not hardware."
