#!/usr/bin/env python3
"""Case explainer: a local AI model says in plain English what happened in a finished run.

SIMULATION ONLY. Not a medical device. The model is NOT part of the safety path: it runs on
the host, after the run, and only reads the files run.sh wrote. QNX has already decided.

    python tools/explain.py breach          (after ./run.sh breach)
    python tools/explain.py breach --no-ai  (plain facts only)

Needs Ollama on this computer (http://127.0.0.1:11434). Model: NG_MODEL, default gemma4:e2b.
Check on the model's text: every number in it must also be in the guard's own lines. If not,
or if Ollama is not there, only the guard's lines are shown.
"""
import json
import os
import re
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODEL = os.environ.get("NG_MODEL", "gemma4:e2b")

# What to look at next is fixed text, written by a person. The model does not write advice.
CHECK = {
    "proximity": "The simulated tip reached the protected margin. Review the planned depth and path.",
    "bad input": "The position data was not a number. Check the tracker or sender.",
    "watchdog": "The position data stopped. Check the tracker link.",
    "sequence gap": "Position packets were lost. Check the link and its load.",
    "repeated sequence": "The sender repeated old data. Check the sender.",
    "guardd hung": "The guard stopped responding. Restart it and report the fault.",
    "guardd exited": "The guard process ended. Restart it and report the fault.",
    "none": "No cut-off in this run.",
}


def facts(mode, out_dir):
    """The guard's own lines for this run, and the cut-off reason."""
    lines = []
    for ext in ("err", "out"):
        with open(os.path.join(out_dir, f"{mode}.{ext}"), encoding="utf-8", errors="replace") as f:
            lines += [x.strip() for x in f if re.match(r"(guardd: STATE|CUTOFF|SUPERVISOR|ENABLE|sequence:|BAD INPUT)", x)]
    if not lines:
        raise SystemExit(f"no result lines for '{mode}': run ./run.sh {mode} first")
    reason = "none"
    for line in lines:
        m = re.match(r"CUTOFF \(([^)]+)\)", line)
        if m:
            reason = m.group(1)
    return lines, reason


def numbers(text):
    return {n.rstrip(".").replace(",", "") for n in re.findall(r"\d[\d,]*(?:\.\d+)?", text)}


def ask(lines, reason):
    prompt = (
        "You explain the log of a SIMULATED dental drill safety guard to a dentist. "
        "Write at most 3 short sentences in plain English: what happened, why, and the state of the drill power. "
        "Use only the facts in the log. Give no advice. Do not say anything is safe. "
        f"Cut-off reason: {reason}.\n\nLOG:\n" + "\n".join(lines)
    )
    body = json.dumps({"model": MODEL, "prompt": prompt, "stream": False, "think": False,
                       "options": {"temperature": 0, "num_predict": 200}}).encode()
    req = urllib.request.Request("http://127.0.0.1:11434/api/generate", body, {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=300) as r:
        return json.load(r)["response"].strip()


def check(text, lines):
    """Return None if the text may be shown, else why not."""
    if not text:
        return "the model returned no text"
    extra = numbers(text) - numbers("\n".join(lines))
    if extra:
        return "the model used numbers that are not in the log: " + ", ".join(sorted(extra))
    return None


def main():
    args = [a for a in sys.argv[1:] if a != "--no-ai"]
    if len(args) != 1 or not args[0].isalpha():
        raise SystemExit(__doc__)
    lines, reason = facts(args[0], os.environ.get("OUT_DIR", os.path.join(ROOT, "build", "out")))
    print("--- What the guard recorded (QNX) ---")
    print("\n".join(lines))
    if "--no-ai" not in sys.argv:
        try:
            text = ask(lines, reason)
            problem = check(text, lines)
        except (OSError, KeyError, ValueError) as e:
            text, problem = "", f"no answer from the local model ({e})"
        if problem:
            print(f"\n[AI explanation not shown: {problem}]")
        else:
            print(f"\n--- Explanation by a local AI model ({MODEL}); check it against the lines above ---")
            print(text)
    print("\nWhat to check:", CHECK.get(reason, "Read the lines above."))


if __name__ == "__main__":
    main()
