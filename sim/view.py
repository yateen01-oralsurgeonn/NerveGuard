#!/usr/bin/env python3
"""NerveGuard live view (plan V1, DEMO-SPEC section 1). SIMULATION ONLY.

Receives the relay datagrams that sim.py sends while it streams (UDP 127.0.0.1:5006) and shows the
latest state in a browser page. A separate process on purpose: an HTTP server inside sim.py could
delay the 1 kHz sender.

  python3 sim/view.py [--port 8765] [--host 127.0.0.1]
  then open http://localhost:8765 in a browser on Windows.

  GET /          the page (sim/view.html)
  GET /events    server-sent events: the latest state, 50 times a second
  GET /state     the latest state once, as JSON (for checks: curl -s localhost:8765/state)
  GET /geometry  the synthetic nerve centreline, the sinus floor (side-view section) and the threshold, as JSON

Where each value comes from: the tip position is the simulator's; guard state, reason and distance
are guardd's (from its status datagrams); power is sim.py's host-side rule (DEMO-SPEC 1.3).
Python standard library only.
"""
import json, os, socket, struct, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sim import RELAY, REASONS, NO_STATUS, STRUCTURES, nerve_points, sinus_section, SINUS_LOW   # one source for the formats and the geometry

RELAY_ADDR = ("127.0.0.1", 5006)
STATES = {0: "STARTUP", 1: "ENABLED", 2: "CUTOFF", NO_STATUS: "no status yet"}
THRESHOLD_MM = 2.0                        # display only; the decision is guardd's (guardd.c THRESHOLD_MM)

lock = threading.Lock()
latest = {"seq": 0, "x": None, "y": None, "z": None, "guard_state": STATES[NO_STATUS], "guard_reason": "none",
          "power": 0, "reason": REASONS[7], "dist": None, "guard_seq": 0, "off_seq": None,
          "age_s": None, "runs": 0, "structure": STRUCTURES[0]}
last_rx = [0.0]


def receiver():
    """Keep the newest relay datagram. A relay with seq 0 marks the start of a new run."""
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    u.bind(RELAY_ADDR)
    while True:
        data = u.recv(256)
        if len(data) != RELAY.size:
            continue
        seq, x, y, z, gs, gr, pw, pr, dist, gseq, off, struct_id = RELAY.unpack(data)
        with lock:
            if seq == 0:
                latest["runs"] += 1
            latest.update(seq=seq, x=x, y=y, z=z, guard_state=STATES.get(gs, str(gs)),
                          guard_reason=REASONS.get(gr, str(gr)), power=pw, reason=REASONS.get(pr, str(pr)),
                          dist=None if dist != dist else round(dist, 3), guard_seq=gseq, off_seq=off or None,
                          structure=STRUCTURES.get(struct_id, str(struct_id)))
            last_rx[0] = time.monotonic()


def snapshot():
    with lock:
        s = dict(latest)
    s["age_s"] = round(time.monotonic() - last_rx[0], 2) if last_rx[0] else None
    return s


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send_body(self, body, ctype):
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/":
            with open(os.path.join(HERE, "view.html"), "rb") as f:
                self.send_body(f.read(), "text/html; charset=utf-8")
        elif self.path == "/state":
            self.send_body((json.dumps(snapshot()) + "\n").encode(), "application/json")
        elif self.path == "/geometry":
            pts = nerve_points()
            g = {"nerve": [[round(p[0], 3), round(p[1], 3), round(p[2], 3)] for p in pts],
                 "mid": list(pts[100]), "threshold_mm": THRESHOLD_MM,
                 "sinus": [[round(p[0], 3), round(p[1], 3), round(p[2], 3)] for p in sinus_section()],
                 "sinus_low": list(SINUS_LOW)}
            self.send_body(json.dumps(g).encode(), "application/json")
        elif self.path == "/events":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                while True:
                    self.wfile.write(("data: %s\n\n" % json.dumps(snapshot())).encode())
                    self.wfile.flush()
                    time.sleep(0.02)
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                pass
        else:
            self.send_error(404)


def main():
    port = int(sys.argv[sys.argv.index("--port") + 1]) if "--port" in sys.argv else 8765
    host = sys.argv[sys.argv.index("--host") + 1] if "--host" in sys.argv else "127.0.0.1"
    threading.Thread(target=receiver, daemon=True).start()
    srv = ThreadingHTTPServer((host, port), Handler)
    srv.daemon_threads = True
    print("NerveGuard view: open http://localhost:%d  (relay in on UDP %s:%d; Ctrl+C to stop)"
          % (port, RELAY_ADDR[0], RELAY_ADDR[1]))
    print("Simulation only. QEMU emulator timings.")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
