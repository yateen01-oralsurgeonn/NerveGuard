#!/bin/bash
# F4: mid-priority load A/B. A load at SCHED_FIFO 225 (4 threads, all 4 guest CPUs, stops by itself
# after 2 s) starts about 1 s into a breach run. It starves the io thread (200) but not the safety
# thread (250). Run once with our first-design default channel (FIXED_PRIO=0) and once with the fixed-priority
# channel (FIXED_PRIO=1). Question: does the watchdog still cut off about 20 ms after input stops?
# Output: build/ab225/fp0.out, fp1.out (guest report + load line + host lines).
# Same prerequisites as run.sh. Simulation only; QEMU emulator timings.
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
ssh_g() { ssh -p 2222 $OPT qnxuser@127.0.0.1 "$@"; }
source "${QNX_ROOT:-$HOME/qnx/qnx800}/qnxsdp-env.sh" >/dev/null 2>&1
OUT="$HERE/build/ab225"; mkdir -p "$OUT"
python3 "$HERE/sim/sim.py" nerve "$HERE/build/nerve.csv" >/dev/null
for v in 0 1; do
    qcc -Vgcc_ntox86_64 -Wall -O2 -DFIXED_PRIO=$v -o "$HERE/build/guardd_fp$v" "$HERE/qnx/guardd.c" -lm -lsocket
done
qcc -Vgcc_ntox86_64 -Wall -O2 -o "$HERE/build/load225" "$HERE/qnx/load225.c"
scp -P 2222 $OPT "$HERE/build/guardd_fp0" "$HERE/build/guardd_fp1" "$HERE/build/load225" "$HERE/build/nerve.csv" \
    qnxuser@127.0.0.1:/data/home/qnxuser/ >/dev/null
for v in 0 1; do
    echo "===== FIXED_PRIO=$v, load at SCHED_FIFO 225 from about 1 s, for 2 s"
    ssh_g "sudo slay -f guardd_fp0 2>/dev/null; sudo slay -f guardd_fp1 2>/dev/null; sudo slay -f load225 2>/dev/null; cd ~; chmod +x guardd_fp$v load225; sudo rm -f run.out run.err load.log latency.csv; (sudo ./guardd_fp$v nerve.csv latency.csv > run.out 2> run.err &)"
    sleep 2
    python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 breach --hz 1000 --seconds 5 > "$OUT/fp$v.host" &
    SIM=$!
    sleep 1
    ssh_g "cd ~ && ((sudo ./load225 225 2 4 > load.log 2>&1) > /dev/null 2>&1 < /dev/null &)"
    wait $SIM
    sleep 4                                  # the load has ended; guardd has written its report
    { ssh_g "cat ~/run.out; cat ~/load.log; grep STATE ~/run.err"; echo "--- host"; cat "$OUT/fp$v.host"; } > "$OUT/fp$v.out"
    cat "$OUT/fp$v.out"
done
echo; echo "NOTE: emulator timings (QEMU), not hardware."
