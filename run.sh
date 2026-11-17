#!/bin/bash
# Build guardd for QNX 8.0 (x86_64), copy to the QEMU guest, run a scenario, fetch the log.
# Usage: ./run.sh [breach|safe|nan|dropout|idle|badnerve|noend]
# Run as the normal user (the QNX licence is per-user), inside WSL.
# Needs: QNX SDP at ~/qnx/qnx800, VM up with SSH on :2222 (key ~/.ssh/qnx_vm) and UDP 5005 forwarded.
# Simulation only: synthetic geometry, no patient data, not a medical device. Emulator (QEMU) timings.
# What the guest printed is also kept in build/out/<scenario>.err, .out and .status.
set -e
MODE=${1:-breach}
case "$MODE" in
    breach|safe|nan|dropout|idle|badnerve|noend) ;;
    *) echo "usage: ./run.sh [breach|safe|nan|dropout|idle|badnerve|noend]" >&2; exit 64 ;;
esac
HERE="$(cd "$(dirname "$0")" && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
G="qnxuser@127.0.0.1"
ssh_g() { ssh -p 2222 $OPT $G "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
OUT="$HERE/build/out"
mkdir -p "$OUT"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv"
NERVE=nerve.csv
if [ "$MODE" = badnerve ]; then          # a nerve file guardd must refuse: one point, and it is not finite
    printf '1.0,2.0,nan\n' > "$HERE/build/badnerve.csv"
    NERVE=badnerve.csv
fi
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
scp -P 2222 $OPT "$HERE/build/guardd" "$HERE/build/$NERVE" $G:/data/home/qnxuser/
# Start guardd in the background. When it ends, the guest shell writes its exit status to run.status.
ssh_g "sudo slay -f guardd 2>/dev/null; cd ~ && chmod +x guardd && rm -f run.out run.err run.status && ( (sudo ./guardd $NERVE latency.csv > run.out 2> run.err; echo \$? > run.status) > /dev/null 2>&1 < /dev/null & )"
sleep 2
if [ "$MODE" != badnerve ]; then         # badnerve has no stream: guardd must already have refused
    SECS=5
    [ "$MODE" = idle ] && SECS=3         # idle: no packets for 3 s, then the end marker
    if [ "$MODE" = noend ]; then         # 200 packets of the safe path, then no end marker at all
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 safe --hz 1000 --seconds 0.2 --no-end
        sleep 1.5                        # guardd closes the run by itself after 1000 ms of silence
    else
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 "$MODE" --hz 1000 --seconds $SECS
    fi
    sleep 2
fi
ssh_g "cat ~/run.err" > "$OUT/$MODE.err"
ssh_g "cat ~/run.out" > "$OUT/$MODE.out"
ssh_g "cat ~/run.status 2>/dev/null || echo running" > "$OUT/$MODE.status"
echo "---- guardd stderr ----";  cat "$OUT/$MODE.err"
echo "---- guardd result ----";  cat "$OUT/$MODE.out"
echo "---- exit status: $(cat "$OUT/$MODE.status") ----"
if [ "$MODE" = badnerve ]; then exit 0; fi     # refused at start: there is no latency log to fetch
scp -P 2222 $OPT $G:/data/home/qnxuser/latency.csv "$HERE/build/latency_$MODE.csv"
echo "latency log: $HERE/build/latency_$MODE.csv"
