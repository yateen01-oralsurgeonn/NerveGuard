#!/bin/bash
# Run every run.sh scenario and compare what the guest printed with docs/hackathon/expected/<scenario>.txt.
# Prints one PASS/FAIL line per scenario. Exit status 0 only if every scenario passes.
#
# Usage: tools/verify.sh                 all scenarios (about 3.5 minutes)
#        tools/verify.sh gap frozen      only these
#        tools/verify.sh --check-only    do not run anything; compare the outputs already in build/out/
#
# Same prerequisites as run.sh (inside WSL, normal user, VM up). Simulation only; emulator timings.
#
# The comparison is an exact diff after these measured values are replaced by N (they change from
# run to run and are not part of the pass/fail decision):
#   the guardd pid; the five latency figures; the decision latency; a watchdog expiry count above 0
#   (a count of 0 is compared exactly); the measured watchdog silence, but ONLY when it is
#   20.0 to 24.9 ms. A watchdog that fired later than that is left as it is, so it shows as a FAIL.
# Everything else must match to the character: states, reasons, packet numbers, counters, exit status.
# One lost UDP packet therefore shows as a FAIL (gaps=1). Run that scenario again before reading
# anything into it; the report keeps both the diff and the raw output.
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"
EXP="$HERE/docs/hackathon/expected"
OUT="${OUT_DIR:-$HERE/build/out}"
LOG="$HERE/build/verify"
ALL="breach safe nan dropout gap frozen idle badnerve noend kill hang sinus"

CHECK_ONLY=0
LIST=""
for a in "$@"; do
    case "$a" in
        --check-only) CHECK_ONLY=1 ;;
        -*) echo "usage: tools/verify.sh [--check-only] [scenario ...]" >&2; exit 64 ;;
        *)  LIST="$LIST $a" ;;
    esac
done
[ -n "$LIST" ] || LIST=$ALL
mkdir -p "$LOG"

# Print the comparable form of one scenario's output: the live state lines, the report, the exit status.
normalise() {
    {
        echo "[stderr: state lines]"
        grep -E '^guardsup: ' "$OUT/$1.err"
        grep -E '^guardd: STATE ' "$OUT/$1.err"
        echo "[stdout]"
        cat "$OUT/$1.out"
        echo "[guardsup exit status]"
        cat "$OUT/$1.status"
    } 2>&1 | tr -d '\r' | sed -E \
        -e 's/(guardd pid=)[0-9]+/\1N/' \
        -e 's/^(packets=[0-9]+  latency_us: ).*$/\1min=N mean=N p50=N p99=N max=N/' \
        -e 's/(decision latency=)[0-9.]+( us)/\1N\2/' \
        -e 's/(measured silence when it fired = )2[0-4]\.[0-9]( ms)/\1N\2/' \
        -e 's/^(watchdog \([0-9]+ ms\): )[1-9][0-9]*( expiry)/\1N\2/'
}

REPORT="$LOG/report.txt"
{
    echo "NerveGuard verify  $(date '+%Y-%m-%d %H:%M:%S')"
    echo "commit: $(git -C "$HERE" log -1 --format='%h %s' 2>/dev/null)"
    echo "mode: $([ $CHECK_ONLY = 1 ] && echo check-only || echo run)"
} > "$REPORT"

pass=0; total=0; failed=""
for s in $LIST; do
    total=$((total + 1))
    if [ ! -f "$EXP/$s.txt" ]; then
        echo "FAIL  $s  (no expected file: $EXP/$s.txt)" | tee -a "$REPORT"
        failed="$failed $s"; continue
    fi
    if [ $CHECK_ONLY = 0 ]; then
        rm -f "$OUT/$s.err" "$OUT/$s.out" "$OUT/$s.status"
        if ! bash "$HERE/run.sh" "$s" > "$LOG/$s.log" 2>&1; then
            echo "FAIL  $s  (run.sh itself failed; last lines of build/verify/$s.log follow)" | tee -a "$REPORT"
            tail -n 15 "$LOG/$s.log" | sed 's/^/      /' | tee -a "$REPORT"
            failed="$failed $s"; continue
        fi
    fi
    if [ ! -f "$OUT/$s.out" ] || [ ! -f "$OUT/$s.err" ] || [ ! -f "$OUT/$s.status" ]; then
        echo "FAIL  $s  (no output in $OUT: run ./run.sh $s first)" | tee -a "$REPORT"
        failed="$failed $s"; continue
    fi
    normalise "$s" > "$LOG/$s.actual"
    if tr -d '\r' < "$EXP/$s.txt" | diff -u --label "expected/$s.txt" --label "actual" - "$LOG/$s.actual" > "$LOG/$s.diff"; then
        echo "PASS  $s" | tee -a "$REPORT"
        pass=$((pass + 1))
    else
        echo "FAIL  $s" | tee -a "$REPORT"
        failed="$failed $s"
    fi
done

echo "$pass/$total PASS" | tee -a "$REPORT"
for s in $failed; do
    {
        echo
        echo "=================== $s: diff (- expected, + actual)"
        [ -f "$LOG/$s.diff" ] && cat "$LOG/$s.diff"
        echo "------------------- $s: sender (a gap above 20 ms = the sender stalled, not the guard)"
        [ -f "$LOG/$s.log" ] && grep -h '^sent ' "$LOG/$s.log"
        echo "------------------- $s: raw stderr"
        [ -f "$OUT/$s.err" ] && cat "$OUT/$s.err"
        echo "------------------- $s: raw stdout"
        [ -f "$OUT/$s.out" ] && cat "$OUT/$s.out"
        echo "------------------- $s: exit status"
        [ -f "$OUT/$s.status" ] && cat "$OUT/$s.status"
    } 2>&1 | tee -a "$REPORT"
done
echo "report saved: $REPORT"
[ "$pass" = "$total" ]
