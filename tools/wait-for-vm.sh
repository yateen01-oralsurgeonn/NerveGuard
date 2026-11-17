#!/bin/bash
# Wait (up to ~5 min) until the QNX guest accepts SSH key login on 127.0.0.1:2222.
KEY=${KEY:-$HOME/.ssh/qnx_vm}
for i in $(seq 1 100); do
    if ssh -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR \
           -o BatchMode=yes -o ConnectTimeout=5 -i "$KEY" -o IdentitiesOnly=yes qnxuser@127.0.0.1 "uname -sr" 2>/dev/null; then
        exit 0
    fi
    sleep 3
done
echo "guest did not accept SSH in time (is the key installed? see docs/BUILD_AND_RUN.md step 5)"; exit 1
