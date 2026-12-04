#!/usr/bin/env bash
# dfir_outbound_logon.sh : list EventID 4648 = "logon attempts this host made" (who tried to log on, as whom, to where)
#   from a Security.evtx CSV, dropping SYSTEM / UMFD / DWM noise.
#
# version 1.0  2026-12-02
#
# USAGE:
#   evtx_decode -c Security.evtx | ./dfir_outbound_logon.sh
#   ./dfir_outbound_logon.sh Security.evtx.csv
#   zcat Security.evtx.csv.gz | ./dfir_outbound_logon.sh
#
# WHAT IS 4648:
#   "A logon was attempted using explicit credentials" — recorded on the
#   *source* host. It shows the ATTEMPT, not success. Confirm success on the
#   *target* host's 4624 / 4625.
#   Emitted by runas /user:, net use /user:, PsExec, RDP-with-credentials, etc.
#   NOT emitted by UAC elevation (that uses the linked token, no explicit creds).
#
# FILTERING (conservative: when in doubt, KEEP):
#   - UMFD-* / DWM-* targets are always dropped (GUI session-setup noise).
#   - machine account ($) / SYSTEM (0x3e7) is dropped ONLY when the target is
#     LOCAL (localhost / this host) == winlogon creating a user's session.
#   - machine account / SYSTEM going to a REMOTE server is KEPT: attackers run
#     in SYSTEM context (psexec -s, scheduled tasks as SYSTEM, services), and a
#     SYSTEM-context explicit-credential logon to a remote host is a red flag.
#     Dropping all SYSTEM 4648 would hide that — so we keep it.
#   - A real user's local runas (server=localhost) is kept as well.
#
#   TODO(verify): whether / how psexec(-s), remote schtasks /ru SYSTEM, and a
#   malicious service-as-SYSTEM actually emit 4648 (subject, target, logon id)
#   has NOT been lab-verified yet. Tune this filter to the observed reality.
#
# INPUT CSV columns (from evtx_decode -c / e2c.sh):
#   $3 time, $5 EventID, $10 payload (|-separated EventData), $11 computer
# 4648 EventData fields, as awk split() numbers them (1-based; f[1] is the
#   first field): f[2] SubjectUserName, f[3] SubjectDomainName,
#   f[4] SubjectLogonId, f[6] TargetUserName, f[7] TargetDomainName,
#   f[9] TargetServerName, f[12] ProcessName, f[13] IpAddress, f[14] IpPort
#
# OUTPUT (stdout, CSV): noise rows removed, one line per 4648.
#   time,subject,logon_id,target,target_server,ipaddr,ipport,process

set -u

usage() {
    cat >&2 <<'U'
usage: dfir_outbound_logon.sh [Security.evtx.csv]
  Reads an 'evtx_decode -c' / e2c.sh CSV from a file, a .gz, or stdin.
  Lists EventID 4648 (logon attempts this host made), OS noise removed.
  e.g.  evtx_decode -c Security.evtx | dfir_outbound_logon.sh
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
$5 != "4648" { next }
{
    # payload is $10, "|"-separated. awk split is 1-based, so index+1.
    split($10, f, "|")
    s_user   = f[2]     # SubjectUserName
    s_dom    = f[3]     # SubjectDomainName
    s_logon  = f[4]     # SubjectLogonId
    t_user   = f[6]     # TargetUserName
    t_dom    = f[7]     # TargetDomainName
    t_server = f[9]     # TargetServerName
    proc     = f[12]    # ProcessName
    ip       = f[13]    # IpAddress
    port     = f[14]    # IpPort
    comp     = $11      # recording (source) host

    # --- noise filter (conservative: keep anything that could be an attack) ---
    if (t_user ~ /^UMFD-/ || t_user ~ /^DWM-/) next   # GUI session-setup

    ts = tolower(t_server); cm = tolower(comp)
    is_local = (ts=="localhost" || ts=="127.0.0.1" || ts=="::1" || ts==cm || ts==cm"$")
    # machine account / SYSTEM is noise ONLY when creating a local session.
    # SYSTEM -> remote is KEPT (psexec -s / SYSTEM task / service = red flag).
    if ((s_user ~ /\$$/ || s_logon == "0x3e7") && is_local) next

    if (ip=="")   ip   = "-"
    if (port=="") port = "-"
    if (proc=="") proc = "-"

    printf "%s,%s/%s,%s,%s/%s,%s,%s,%s,%s\n", \
        $3, s_dom, s_user, s_logon, t_dom, t_user, t_server, ip, port, proc
}
'
