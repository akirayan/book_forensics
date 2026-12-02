#!/usr/bin/env bash
# dfir_service_added.sh : list EventID 7045 = "a service was installed" (a
#   service was ADDED to the system) from a System.evtx CSV, laid out in named
#   columns. It ORGANIZES, it does not judge -- no "suspicious" flags, no
#   scoring. What the binPath means is for the analyst to decide from the facts.
#   (For a full inventory of services currently present, that is a different
#    tool; this one lists the *installation events* recorded in the System log.)
#
# version 1.0  2026-12-02
#
# USAGE:
#   evtx_decode -c System.evtx | ./dfir_service_added.sh
#   ./dfir_service_added.sh System.evtx.csv
#   zcat System.evtx.csv.gz | ./dfir_service_added.sh
#
# TIMELINE: the first column is an ISO-8601 UTC timestamp, the same as
#   dfir_outbound_logon.sh (4648), dfir_session_list.sh (4624) and the other
#   dfir_* tools. So their CSVs merge into one cross-host, cross-artifact
#   timeline simply by:   cat *.csv | sort
#
# WHY 7045 MATTERS:
#   Service creation is a core lateral-movement / persistence primitive
#   (PsExec drops PSEXESVC; "sc \\host create ... binPath=..." runs code as
#   LocalSystem on the target). The event records, in one place:
#     - ServiceName and the full binPath (ImagePath) -- which may carry the
#       target, the user, and even a PASSWORD in cleartext,
#     - the service account (LocalSystem == SYSTEM権限),
#     - and, in <System><Security UserID>, the SID of the account that
#       INSTALLED the service -- the human behind an otherwise anonymous
#       SYSTEM action (a SYSTEM-context 4648 has an empty subject; this SID
#       is what attributes it). This tool surfaces that SID as a column, so
#       e.g. `... | grep -v S-1-5-18` separates OS-installed (SYSTEM) services
#       from ones a human account created -- without the tool judging either.
#
# INPUT CSV columns (from evtx_decode -c):
#   $3 time, $5 EventID, $10 payload (|-separated EventData), $11 computer,
#   $12 Security UserID (SID of the installer) -- may be empty on some records.
# 7045 EventData fields, as awk split() numbers them (1-based):
#   f[1] ServiceName, f[2] ImagePath (binPath), f[3] ServiceType,
#   f[4] StartType, f[5] AccountName
#
# OUTPUT (stdout, CSV): one line per 7045. binPath is last (it may contain
#   spaces/commas; keep it rightmost for downstream cut/awk).
#   time,service,account,creator_sid,start,binpath

set -u

usage() {
    cat >&2 <<'U'
usage: dfir_service_added.sh [System.evtx.csv]
  Reads an 'evtx_decode -c' CSV from a file, a .gz, or stdin.
  Lists EventID 7045 (a service was installed) in named columns. No judgement.
  e.g.  evtx_decode -c System.evtx | dfir_service_added.sh
U
}

# no file arg AND stdin is a terminal (nothing piped) -> show usage
if [ "$#" -eq 0 ] && [ -t 0 ]; then usage; exit 1; fi

INPUT_CSV="${1:-/dev/stdin}"

case "$INPUT_CSV" in
    *.gz) zcat "$INPUT_CSV" ;;
    *)    cat  "$INPUT_CSV" ;;
esac | awk '
BEGIN { FS="," }
$5 != "7045" { next }
{
    # payload is $10, "|"-separated. awk split is 1-based.
    # evtx_decode CSV-quotes the whole payload when a field contains a quote
    # (vendor binPaths like "C:\Program Files\..\x.exe"): outer "..." wrap,
    # inner " doubled to "". Un-escape before splitting so names/accounts
    # do not carry stray quotes.
    # NOTE: a payload that also contains a comma would be mis-split by FS="," ;
    # 7045 payloads (ServiceName|ImagePath|Type|Start|Account) almost never do.
    p = $10
    if (substr(p,1,1) == "\"" && substr(p,length(p),1) == "\"") {
        p = substr(p, 2, length(p) - 2)
        gsub(/""/, "\"", p)
    }
    split(p, f, "|")
    svc     = f[1]            # ServiceName
    binpath = f[2]            # ImagePath / binPath
    start   = f[4]            # StartType
    acct    = f[5]            # AccountName
    sid     = $12             # Security UserID (installer SID)

    if (sid   == "") sid   = "-"
    if (start == "") start = "-"
    if (acct  == "") acct  = "-"

    printf "%s,%s,%s,%s,%s,%s\n", $3, svc, acct, sid, start, binpath
}
'
