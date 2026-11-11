#!/bin/bash
# Show the real scheduling priority of every guardd thread WHILE it is processing packets.
# (On QNX a thread in MsgReceive takes the sender's priority unless the channel is fixed-priority.)
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KEY=$HOME/.ssh/qnx_vm
OPT="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i $KEY -o IdentitiesOnly=yes"
ssh_g() { ssh -p 2222 $OPT qnxuser@127.0.0.1 "$@"; }
ssh_g "sudo slay -f guardd 2>/dev/null; cd ~; (sudo ./guardd nerve.csv latency.csv > run.out 2> run.err &)"
sleep 2
python3 "$HERE/sim/sim.py" stream 127.0.0.1 5005 safe --hz 1000 --seconds 6 >/dev/null &
sleep 3
echo "--- pidin while streaming (prio column shows current priority + policy f=FIFO)"
ssh_g "pidin -p guardd"
wait
sleep 1
ssh_g "cat ~/run.err | head -3"
