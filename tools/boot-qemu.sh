#!/bin/bash
# Boot the QNX SDP 8.0 quick-start QEMU image in the background with
#   SSH   host 127.0.0.1:2222 -> guest :22
#   UDP   host 127.0.0.1:5005 -> guest :5005   (the simulator -> guardd link)
# Usage: tools/boot-qemu.sh <path-to-unpacked-image-dir> [stop]
#   <path> is the "qemu" folder created by unpack_qemu_image.sh (it contains output/ifs.bin).
# Uses KVM if /dev/kvm is writable by the current user, otherwise falls back to
# software emulation (works, but boots and runs much more slowly).
set -e
IMG="${1:?usage: boot-qemu.sh <unpacked qemu image dir> [stop]}"
cd "$IMG"
if [ "${2:-}" = "stop" ]; then
    [ -f output/qemu.pid ] && kill "$(cat output/qemu.pid)" && echo "stopped" || echo "no pid file"
    exit 0
fi
[ -f output/ifs.bin ] && [ -s output/ifs.bin ] || { echo "no output/ifs.bin in $IMG (wrong folder, or image not unpacked)"; exit 1; }
if [ -w /dev/kvm ]; then ACCEL=(--enable-kvm --cpu host); echo "KVM acceleration on"
else ACCEL=(-cpu max); echo "NOTE: /dev/kvm not usable - software emulation, expect a slow boot (several minutes)"; fi
rm -f output/qemu.out
setsid nohup qemu-system-x86_64 "${ACCEL[@]}" -smp 4 -m 2G \
  -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22,hostfwd=udp:127.0.0.1:5005-:5005 \
  -device virtio-net-pci,netdev=net0,mac=52:54:00:cf:bf:ed \
  -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
  -nographic -display none -monitor none -kernel output/ifs.bin \
  -serial file:output/qemu.out -pidfile output/qemu.pid </dev/null >/dev/null 2>&1 &
echo "booting; console log: $IMG/output/qemu.out"
echo "wait until it shows 'Process count' or until: ssh -p 2222 qnxuser@127.0.0.1 true"
