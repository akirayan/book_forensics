#!/usr/bin/env bash
#
# e2c.sh : convert Windows EVTX to CSV  (evtx to csv)
#   version 1.0  2026-11-30
#
# Shell successor of e2c.cmd. e2c.cmd drove Microsoft LogParser on Windows:
#   LogParser -i:evt -o:csv "select EventLog,RecordNumber,TimeGenerated,
#       TimeWritten,EventID,EventType,EventTypeName,EventCategory,
#       SourceName,Strings,ComputerName,SID from '*.evtx'"
# e2c.sh keeps the SAME column order, so the dfir_*.sh scripts consume either
# output unchanged. The fields the dfir scripts rely on:
#       col 3  = TimeGenerated        (time)
#       col 5  = EventID
#       col 10 = Strings / EventData  (pipe '|' delimited)
#       col 11 = ComputerName
# Under the hood it calls the self-made decoder `evtx_decode -c`, which was
# originally written to be e2c.cmd / LogParser compatible. No LogParser, no
# Windows required: runs on macOS / Linux.
#
# USAGE:
#   e2c.sh FILE.evtx [FILE2.evtx ...]   # each -> FILE.evtx.csv
#   e2c.sh                              # convert every *.evtx in current dir
#   e2c.sh -s FILE.evtx                 # stream one file's CSV to stdout, e.g.
#                                       #   e2c.sh -s sec.evtx | dfir_session_list.sh
#   e2c.sh -o OUTDIR FILE.evtx ...      # write the .csv files into OUTDIR
#
set -u

DECODER="evtx_decode"

die() { echo "e2c.sh: $*" >&2; exit 1; }
usage() {
    cat >&2 <<'EOF'
e2c.sh : convert Windows EVTX to CSV (evtx_decode wrapper, e2c.cmd compatible)

USAGE:
  e2c.sh FILE.evtx [FILE2.evtx ...]   # each -> FILE.evtx.csv
  e2c.sh                              # convert every *.evtx in current dir
  e2c.sh -s FILE.evtx                 # stream one file's CSV to stdout, e.g.
                                      #   e2c.sh -s sec.evtx | dfir_session_list.sh
  e2c.sh -o OUTDIR FILE.evtx ...      # write the .csv files into OUTDIR
EOF
}

command -v "$DECODER" >/dev/null 2>&1 || die "'$DECODER' not found on PATH"

STDOUT=0
OUTDIR=""

while [ $# -gt 0 ]; do
    case "$1" in
        -s|--stdout) STDOUT=1; shift ;;
        -o|--outdir) shift; [ $# -gt 0 ] || die "-o needs a directory"; OUTDIR="$1"; shift ;;
        -h|--help)   usage; exit 0 ;;
        --)          shift; break ;;
        -*)          die "unknown option: $1 (use -h)" ;;
        *)           break ;;
    esac
done

# --- collect input files: arguments, else *.evtx in current dir ---
files=()
if [ $# -gt 0 ]; then
    for f in "$@"; do files+=("$f"); done
else
    shopt -s nullglob
    for f in *.evtx; do files+=("$f"); done
    shopt -u nullglob
fi

[ "${#files[@]}" -gt 0 ] || die "no .evtx given (and no *.evtx in current directory). See -h"

# --- stdout mode: exactly one file, stream to stdout (for piping) ---
if [ "$STDOUT" -eq 1 ]; then
    [ "${#files[@]}" -eq 1 ] || die "-s (stdout) takes exactly one file"
    exec "$DECODER" -c "${files[0]}"
fi

# --- file mode: each evtx -> .csv ---
if [ -n "$OUTDIR" ]; then
    mkdir -p "$OUTDIR" || die "cannot create directory: $OUTDIR"
fi

rc=0
for f in "${files[@]}"; do
    if [ ! -f "$f" ]; then
        echo "e2c.sh: skip (not a file): $f" >&2
        rc=1
        continue
    fi
    if [ -n "$OUTDIR" ]; then
        out="$OUTDIR/$(basename "$f").csv"
    else
        out="$f.csv"
    fi
    echo "Converting $f -> $out" >&2
    if ! "$DECODER" -c "$f" > "$out"; then
        echo "e2c.sh: evtx_decode failed on: $f" >&2
        rc=1
    fi
done

exit "$rc"
