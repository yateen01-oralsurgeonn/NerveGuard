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

While streaming it also reads guardd's status datagrams (plan S1), applies the host-side power
rule (DEMO-SPEC 1.3) and relays one datagram per packet to the live view (sim/view.py, UDP
127.0.0.1:5006). The relay is best effort: with no view running, nothing changes.
"""
import math, socket, statistics, struct, sys, time

PKT = struct.Struct("<Ifff")          # seq, x, y, z   (must match guardd.c)
END_SEQ = 0xFFFFFFFF
STATUS = struct.Struct("<IBBHf")      # guardd -> sender: seq, state, reason, 0, distance (guardd.c status_t)
RELAY = struct.Struct("<IfffBBBBfII") # sender -> view: seq sent, x, y, z, guard state, guard reason,
                                      # power, power reason, guard distance, guard seq, power-off seq
VIEW_ADDR = ("127.0.0.1", 5006)
FRESH_MS = 20.0                       # power stays ON only while an ENABLED status is this fresh (host clock; our own assumption)
NO_STATUS = 255                       # guard state before the first status
REASONS = {0: "none", 1: "proximity", 2: "bad input", 3: "watchdog", 4: "sequence gap",
           5: "repeated sequence", 6: "no fresh status", 7: "waiting for guard"}

class Power:
    """Host-side power rule (DEMO-SPEC 1.3). Starts OFF; ON at the first ENABLED status; OFF at a
    status with any other state, or when the newest ENABLED status is older than FRESH_MS.
    After ON then OFF it stays OFF for the rest of the run."""
    def __init__(self):
        self.on, self.reason = 0, 7
        self.on_seq = self.off_seq = None
        self.last_enabled = 0.0
        self.g_seq, self.g_state, self.g_reason, self.g_dist = 0, NO_STATUS, 0, float("nan")
        self.received = 0
        self.rtt = []

    def status(self, data, now, sent_at):
        if len(data) != STATUS.size:
            return
        seq, state, reason, _, dist = STATUS.unpack(data)
        self.received += 1
        self.g_seq, self.g_state, self.g_reason, self.g_dist = seq, state, reason, dist
        t = sent_at.pop(seq, None)
        if t is not None:
            self.rtt.append(now - t)
        if self.off_seq is not None:
            return                                   # latched off on the host side too
        if state == 1:
            self.last_enabled = now
            if not self.on:
                self.on, self.reason, self.on_seq = 1, 0, seq
        elif self.on_seq is not None:
            self.on, self.reason, self.off_seq = 0, reason, seq

    def check(self, now):
        if self.on and now - self.last_enabled > FRESH_MS / 1e3:
            self.on, self.reason, self.off_seq = 0, 6, self.g_seq

    def summary(self):
        if self.on_seq is None:
            return "power: never ON (%s)" % REASONS[self.reason]
        if self.off_seq is None:
            return "power: ON at seq=%d, still ON at end" % self.on_seq
        return "power: ON at seq=%d, OFF at seq=%d (%s)" % (self.on_seq, self.off_seq, REASONS[self.reason])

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
        relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)   # own socket: a closed view port must not disturb s
        pw = Power()
        sent_at = {}                             # seq -> host send time, for the round trip
        checking = [True]                        # the freshness rule runs until the sender stops

        def pump():
            """Read every status that has arrived, without waiting; apply the power rule."""
            while True:
                try:
                    data = s.recv(64, socket.MSG_DONTWAIT)
                except (BlockingIOError, InterruptedError):
                    break
                except OSError:                  # e.g. an ICMP error from the guest side: ignore
                    break
                pw.status(data, time.perf_counter(), sent_at)
            if checking[0]:
                pw.check(time.perf_counter())

        def tell_view(seq, x, y, z):
            try:
                relay.sendto(RELAY.pack(seq, x, y, z, pw.g_state, pw.g_reason, pw.on, pw.reason,
                                        pw.g_dist, pw.g_seq, pw.off_seq or 0), VIEW_ADDR)
            except OSError:
                pass

        def wait_until(t_end):
            while time.perf_counter() < t_end:
                pump()

        t0 = time.perf_counter()
        path_mode = "safe" if mode in ("nan", "dropout", "gap", "frozen") else mode
        gap_skip = {1000, 2500, 2501, 2502, 2503, 2504}      # packet numbers the gap mode never sends
        last_pkt = None
        last_send = None                         # to report the sender's own stalls (see the last line printed)
        max_gap = 0.0
        pause = 0.0
        sent = 0
        start = tool_path(path_mode, 2)
        x0, y0, z0 = next(start)                 # the view shows the tip at its start before the first packet
        tell_view(0, x0, y0, z0)
        if mode == "idle":                       # no sender at all: stay silent, then end the run
            time.sleep(secs)
            steps = 0
        for i, (x, y, z) in enumerate(tool_path(path_mode, steps), start=1):
            if mode == "nan" and i == steps // 2:        # one corrupted reading mid-procedure
                x = y = z = float("nan")
            if mode == "dropout" and i == steps // 2:    # tracker goes silent for 200 ms mid-procedure
                pause = 0.2
                wait_until(time.perf_counter() + pause)
            pkt = PKT.pack(i, x, y, z)
            if mode == "frozen" and i >= steps // 2 and last_pkt is not None:
                pkt = last_pkt                   # sender stuck: same number, same position, same rate
            last_pkt = pkt
            if not (mode == "gap" and i in gap_skip):
                s.sendto(pkt, (host, port))
                sent += 1
                now = time.perf_counter()
                sent_at[PKT.unpack(pkt)[0]] = now
                if last_send is not None and now - last_send > max_gap:
                    max_gap = now - last_send
                last_send = now
            pump()
            if math.isfinite(x):                 # the view keeps the last finite tip position
                tell_view(i, x, y, z)
            wait_until(t0 + pause + i / hz)
        checking[0] = False                      # the sender stops here: no more freshness rule
        if "--no-end" not in sys.argv:
            # UDP: send the end marker several times. The first 5 are 2 ms apart, so even with
            # some of them lost the next one arrives inside the 20 ms watchdog window; a single
            # lost marker must not turn a correct run into a watchdog cut-off.
            for _ in range(5):
                s.sendto(PKT.pack(END_SEQ, 0, 0, 0), (host, port))
                wait_until(time.perf_counter() + 0.002)
            for _ in range(3):
                s.sendto(PKT.pack(END_SEQ, 0, 0, 0), (host, port))
                wait_until(time.perf_counter() + 0.05)
        else:
            wait_until(time.perf_counter() + 0.05)       # late statuses
        if last_pkt is not None:
            seq, x, y, z = PKT.unpack(last_pkt)
            if math.isfinite(x):
                tell_view(seq, x, y, z)
        # A gap above 20 ms here means THIS sender stalled (host scheduling), so a watchdog cut-off
        # in that run was caused by the sender. dropout (200 ms) and gap (6 ms) stall on purpose.
        print("sent %d packets (%s) at %.0f Hz; largest gap between sends %.1f ms" % (sent, mode, hz, max_gap * 1e3))
        if pw.rtt:
            ms = sorted(r * 1e3 for r in pw.rtt)
            print("status: %d received for %d sent; round trip (host clock, QEMU user networking): "
                  "median %.2f ms, max %.2f ms" % (pw.received, sent, statistics.median(ms), ms[-1]))
        else:
            print("status: none received for %d sent (no return path from guardd?)" % sent)
        print(pw.summary())
        return
    print(__doc__)

if __name__ == "__main__":
    main()
