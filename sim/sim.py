#!/usr/bin/env python3
"""NerveGuard host-side simulator (Linux). SYNTHETIC geometry only.

Writes a synthetic nerve centreline (nerve.csv, mm) and streams a simulated
drill-tip path to guardd over UDP at a fixed rate.

  sim.py nerve  <out.csv>
  sim.py stream <host> <port> <breach|safe|nan|dropout|idle|gap|frozen> [--hz 1000] [--seconds 5] [--no-end]
  (nan     = the safe path with one corrupted, non-finite reading half-way: guardd must trip)
  (dropout = the safe path, but the sender goes silent for 200 ms half-way: the watchdog must trip)
  (idle    = sends no position at all for --seconds, then the end marker: the output must never come on)
  (gap     = the safe path, but packet 1000 is never sent (one lost: tolerated), then 2500 to 2504
             (five in a row: guardd must cut off at the next packet))
  (frozen  = the safe path up to packet 2499, then that same packet again and again at the same rate:
             the watchdog stays quiet, so guardd must cut off on the repeated sequence number)
  (--no-end = stop without sending the end marker: guardd must close the run by itself after 1000 ms)
"""
import math, socket, struct, sys, time

PKT = struct.Struct("<Ifff")          # seq, x, y, z   (must match guardd.c)
END_SEQ = 0xFFFFFFFF

def nerve_points(n=200):
    """Synthetic curved canal: a gentle arc, ~40 mm long."""
    pts = []
    for i in range(n):
        t = i / (n - 1)
        x = 40.0 * t
        y = 6.0 * math.sin(math.pi * t)
        z = -8.0 + 2.0 * t
        pts.append((x, y, z))
    return pts

def tool_path(mode, steps):
    """Tip descends toward the canal mid-point from 10 mm above.
    breach: ends 1.0 mm from the centreline.  safe: stops 4.0 mm away."""
    mid = nerve_points()[100]
    stop = 1.0 if mode == "breach" else 4.0
    start = 10.0
    for i in range(steps):
        t = i / (steps - 1)
        gap = start + (stop - start) * t
        yield (mid[0], mid[1], mid[2] + gap)

def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "nerve":
        with open(sys.argv[2], "w") as f:
            for p in nerve_points():
                f.write("%.3f,%.3f,%.3f\n" % p)
        print("wrote", sys.argv[2])
        return
    if len(sys.argv) >= 5 and sys.argv[1] == "stream":
        host, port, mode = sys.argv[2], int(sys.argv[3]), sys.argv[4]
        hz = float(sys.argv[sys.argv.index("--hz") + 1]) if "--hz" in sys.argv else 1000.0
        secs = float(sys.argv[sys.argv.index("--seconds") + 1]) if "--seconds" in sys.argv else 5.0
        steps = int(hz * secs)
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        t0 = time.perf_counter()
        path_mode = "safe" if mode in ("nan", "dropout", "gap", "frozen") else mode
        gap_skip = {1000, 2500, 2501, 2502, 2503, 2504}      # packet numbers the gap mode never sends
        last_pkt = None
        last_send = None                         # to report the sender's own stalls (see the last line printed)
        max_gap = 0.0
        pause = 0.0
        sent = 0
        if mode == "idle":                       # no sender at all: stay silent, then end the run
            time.sleep(secs)
            steps = 0
        for i, (x, y, z) in enumerate(tool_path(path_mode, steps), start=1):
            if mode == "nan" and i == steps // 2:        # one corrupted reading mid-procedure
                x = y = z = float("nan")
            if mode == "dropout" and i == steps // 2:    # tracker goes silent for 200 ms mid-procedure
                pause = 0.2
                t_end = time.perf_counter() + pause
                while time.perf_counter() < t_end:
                    pass
            pkt = PKT.pack(i, x, y, z)
            if mode == "frozen" and i >= steps // 2 and last_pkt is not None:
                pkt = last_pkt                   # sender stuck: same number, same position, same rate
            last_pkt = pkt
            if not (mode == "gap" and i in gap_skip):
                s.sendto(pkt, (host, port))
                sent += 1
                now = time.perf_counter()
                if last_send is not None and now - last_send > max_gap:
                    max_gap = now - last_send
                last_send = now
            while time.perf_counter() < t0 + pause + i / hz:
                pass
        if "--no-end" not in sys.argv:
            # UDP: send the end marker several times. The first 5 are 2 ms apart, so even with
            # some of them lost the next one arrives inside the 20 ms watchdog window; a single
            # lost marker must not turn a correct run into a watchdog cut-off.
            for _ in range(5):
                s.sendto(PKT.pack(END_SEQ, 0, 0, 0), (host, port))
                time.sleep(0.002)
            for _ in range(3):
                s.sendto(PKT.pack(END_SEQ, 0, 0, 0), (host, port))
                time.sleep(0.05)
        # A gap above 20 ms here means THIS sender stalled (host scheduling), so a watchdog cut-off
        # in that run was caused by the sender. dropout (200 ms) and gap (6 ms) stall on purpose.
        print("sent %d packets (%s) at %.0f Hz; largest gap between sends %.1f ms" % (sent, mode, hz, max_gap * 1e3))
        return
    print(__doc__)

if __name__ == "__main__":
    main()
