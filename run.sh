#!/bin/bash
# Build guardd + guardsup for QNX 8.0 (x86_64), copy to the QEMU guest, run a scenario, fetch the log.
# Usage: ./run.sh [breach|safe|nan|dropout|gap|frozen|idle|badnerve|noend|kill|hang|sinus]
#   hang  = guardd is frozen (SIGSTOP) in mid-run; the supervisor must notice
#   sinus = upper jaw: guardd is given the synthetic sinus floor (sinus.csv) instead of the nerve.
# Run as the normal user (the QNX licence is per-user), inside WSL.
# Needs: QNX SDP at ~/qnx/qnx800, VM up with SSH on :2222 (key ~/.ssh/qnx_vm) and UDP 5005 forwarded.
# Simulation only: synthetic geometry, no patient data, not a medical device. Emulator (QEMU) timings.
# What the guest printed is also kept in build/out/<scenario>.err, .out and .status.
set -e
MODE=${1:-breach}
case "$MODE" in
    breach|safe|nan|dropout|gap|frozen|idle|badnerve|noend|kill|hang|sinus) ;;
    *) echo "usage: ./run.sh [breach|safe|nan|dropout|gap|frozen|idle|badnerve|noend|kill|hang|sinus]" >&2; exit 64 ;;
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
if [ "$MODE" = sinus ]; then             # upper jaw: the same guardd, given the sinus floor
    python3 "$HERE/sim/sim.py" sinus "$HERE/build/sinus.csv"
    NERVE=sinus.csv
fi
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardd" "$HERE/qnx/guardd.c" -lm -lsocket
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/guardsup" "$HERE/qnx/guardsup.c"
scp -P 2222 $OPT "$HERE/build/guardd" "$HERE/build/guardsup" "$HERE/build/$NERVE" $G:/data/home/qnxuser/
# Start the supervisor in the background; it starts guardd. When the supervisor ends, the guest
# shell writes its exit status to run.status.
# An old guardd is stopped before its supervisor, so it is never left running unsupervised. The old
# latency.csv (written by root) is removed, so a run that writes no report cannot hand back the
# log of an earlier run.
ssh_g "sudo slay -f guardd 2>/dev/null; sudo slay -f guardsup 2>/dev/null; sudo rm -f ~/latency.csv; cd ~ && chmod +x guardd guardsup && rm -f run.out run.err run.status && ( (sudo ./guardsup ./guardd $NERVE latency.csv > run.out 2> run.err; echo \$? > run.status) > /dev/null 2>&1 < /dev/null & )"
sleep 2
case "$MODE" in
    badnerve)                            # no stream: guardd must already have refused
        ;;
    idle)                                # no packets for 3 s, then the end marker
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 idle --hz 1000 --seconds 3
        ;;
    noend)                               # 200 packets of the safe path, then no end marker at all
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 safe --hz 1000 --seconds 0.2 --no-end
        sleep 1.5                        # guardd closes the run by itself after 1000 ms of silence
        ;;
    hang)                                # safe path; guardd is frozen (SIGSTOP) about 2.5 s in
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 safe --hz 1000 --seconds 5 &
        SIM=$!
        sleep 2.5
        ssh_g 'pid=$(sed -n "s/^guardsup: started guardd pid=\([0-9][0-9]*\).*/\1/p" ~/run.err); echo "run.sh: SIGSTOP to guardd pid=$pid"; [ -n "$pid" ] && sudo kill -STOP $pid' || true
        wait $SIM || true
        ;;
    kill)                                # safe path; guardd gets SIGKILL about 2.5 s in
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 safe --hz 1000 --seconds 5 &
        SIM=$!
        sleep 2.5
        # Kill guardd only, never the supervisor. Its pid is in the supervisor's first line.
        ssh_g 'pid=$(sed -n "s/^guardsup: started guardd pid=\([0-9][0-9]*\).*/\1/p" ~/run.err); echo "run.sh: SIGKILL to guardd pid=$pid"; { [ -n "$pid" ] && sudo kill -9 $pid; } || sudo slay -f -9 guardd' || true
        wait $SIM || true
        ;;
    *)
        python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 "$MODE" --hz 1000 --seconds 5
        ;;
esac
sleep 2
ssh_g "cat ~/run.err" > "$OUT/$MODE.err"
ssh_g "cat ~/run.out" > "$OUT/$MODE.out"
ssh_g "cat ~/run.status 2>/dev/null || echo running" > "$OUT/$MODE.status"
echo "---- stderr (live lines) ----";  cat "$OUT/$MODE.err"
echo "---- result ----";               cat "$OUT/$MODE.out"
echo "---- guardsup exit status: $(cat "$OUT/$MODE.status") ----"
case "$MODE" in badnerve|kill|hang) exit 0 ;; esac    # guardd wrote no report: there is no latency log to fetch
rm -f "$HERE/build/latency_$MODE.csv"
if ssh_g "test -f ~/latency.csv"; then
    scp -P 2222 $OPT $G:/data/home/qnxuser/latency.csv "$HERE/build/latency_$MODE.csv"
    echo "latency log: $HERE/build/latency_$MODE.csv"
else
    echo "latency log: none (guardd wrote no report in this run)"
fi
