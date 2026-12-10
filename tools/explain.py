#!/usr/bin/env python3
"""Case explainer: a local AI model says in plain English what happened in a finished run.

SIMULATION ONLY. Not a medical device. The model is NOT part of the safety path: it runs on
the host, after the run, and only reads the files run.sh wrote. QNX has already decided.

    python tools/explain.py breach          (after ./run.sh breach)
    python tools/explain.py breach --no-ai  (plain facts only)

Needs Ollama on this computer (http://127.0.0.1:11434). Model: NG_MODEL, default gemma4:e2b.
The model does not read the raw log. Code turns the log into a few plain facts first, and the
model only puts those facts into easier words. Its text is shown only if it passes checks: no
number that is not in the facts, and none of the known wrong statements about the power. If it
fails, or if Ollama is not there, the facts alone are shown. The checks cannot catch every
wrong wording, so the facts stay on screen above the model's text.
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
            lines += [x.strip() for x in f if re.match(r"(REFUSED|guardd: STATE|CUTOFF|SUPERVISOR|ENABLE|sequence:|BAD INPUT)", x)]
    if not lines:
        raise SystemExit(f"no result lines for '{mode}': run ./run.sh {mode} first")
    reason = "none"
    for line in lines:
        m = re.match(r"CUTOFF \(([^)]+)\)", line)
        if m:
            reason = m.group(1)
    return lines, reason


WHY = {
    "proximity": "the simulated drill tip came inside the protected margin",
    "bad input": "the position data was not a number",
    "watchdog": "the position data stopped arriving",
    "sequence gap": "too many position packets in a row were lost",
    "repeated sequence": "the sender repeated old data",
    "guardd hung": "the guard stopped responding",
    "guardd exited": "the guard process ended unexpectedly",
}


def story(lines, reason):
    """The run as plain sentences, written by code from the guard's lines. This is the truth shown."""
    enabled = any(x.startswith("guardd: STATE ENABLED") for x in lines)
    if any(x.startswith("REFUSED") for x in lines):
        return ["The guard refused to start.", "The drill power stayed OFF for the whole run."]
    if not enabled:
        return ["The drill power was never switched on.", "The drill power stayed OFF for the whole run."]
    out = ["The drill power was switched ON."]
    if reason == "none":
        out.append("No fault was found during the run.")
        out.append("The drill power went OFF only when the run ended.")
    else:
        who = "a second program, the supervisor," if reason.startswith("guardd ") else "the guard"
        out.append(f"Then {who} cut the drill power because {WHY.get(reason, reason)}.")
        out.append("The drill power stayed OFF after that.")
    return out


def numbers(text):
    return {n.rstrip(".").replace(",", "") for n in re.findall(r"\d[\d,]*(?:\.\d+)?", text)}


def ask(facts_text):
    prompt = (
        "Rewrite these facts for a dentist in at most 3 short sentences of plain English. "
        "Keep the order and the meaning. Add nothing: no cause, no advice, no opinion, no number.\n\n"
        + facts_text
    )
    body = json.dumps({"model": MODEL, "prompt": prompt, "stream": False, "think": False,
                       "options": {"temperature": 0, "num_predict": 200}}).encode()
    req = urllib.request.Request("http://127.0.0.1:11434/api/generate", body, {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=300) as r:
        return json.load(r)["response"].strip()


def check(text, facts_text):
    """Return None if the text may be shown, else why not."""
    if not text:
        return "the model returned no text"
    extra = numbers(text) - numbers(facts_text)
    if extra:
        return "the model used numbers that are not in the facts: " + ", ".join(sorted(extra))
    low = text.lower()
    wrong = [r"\bsafe(ly)?\b", r"\b(attempt|tried|trie[sd]|failed)\w*( to)? (switch|turn|enable|power)",
             r"\b(remains?|stays?|stayed|still|is)( now)? (switched |turned )?on\b"]
    if "was switched on." in facts_text.lower():
        wrong.append(r"\b(never|not) (switched|turned|enabled|powered)")
    else:
        wrong.append(r"(?<!never )(?<!not )\b(was|got) (switched|turned) on\b")
    for pattern in wrong:
        m = re.search(pattern, low)
        if m and m.group(0) not in facts_text.lower():
            return f"the model's words do not match the facts ('{m.group(0)}')"
    if "off" not in low:
        return "the model did not say that the power is off"
    return None


def main():
    args = [a for a in sys.argv[1:] if a != "--no-ai"]
    if len(args) != 1 or not args[0].isalpha():
        raise SystemExit(__doc__)
    lines, reason = facts(args[0], os.environ.get("OUT_DIR", os.path.join(ROOT, "build", "out")))
    told = "\n".join(story(lines, reason))
    print("--- What the guard recorded (QNX) ---")
    print("\n".join(lines))
    print("\n--- The facts, written by code from those lines ---")
    print(told)
    if "--no-ai" not in sys.argv:
        try:
            text = ask(told)
            problem = check(text, told)
        except (OSError, KeyError, ValueError) as e:
            text, problem = "", f"no answer from the local model ({e})"
        if problem:
            print(f"\n[AI explanation not shown: {problem}]")
        else:
            print(f"\n--- Explanation by a local AI model ({MODEL}); check it against the facts above ---")
            print(text)
    print("\nWhat to check:", CHECK.get(reason, "Read the lines above."))


if __name__ == "__main__":
    main()
