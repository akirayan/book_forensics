#!/usr/bin/env bash
# dfir_service_list.sh : offline Windows service INVENTORY from the SYSTEM and
#   SOFTWARE hives of a disk image, laid out in decoded, named columns.
#
#   It answers two everyday questions that Task Manager / sc.exe make hard:
#     1. "which service runs which file?"  -> image + servicedll columns
#     2. "a host has dozens of svchost.exe -- which one is what?"
#        -> svchost_group (the `-k <group>`) + servicedll (the REAL dll the
#           otherwise-anonymous svchost process executes)
#
#   Uses the book's own regf_decode (no reglookup / regripper). It ORGANIZES;
#   it does not judge -- what an ImagePath/ServiceDll means is for the analyst.
#
# version 1.0  2026-12-03   (rewrite of the 2024 reglookup-based scripts:
#                            list_all_services.cmd + list_svchost_services.sh)
#
# USAGE:
#   dfir_service_list.sh <SYSTEM-hive> <SOFTWARE-hive>
#   e.g. dfir_service_list.sh /mnt/img/Windows/System32/config/{SYSTEM,SOFTWARE}
#
# OUTPUT (stdout, CSV with header):
#   service,start,type,account,svchost_group,image,servicedll,displayname,description
#   - start : Start DWORD decoded -> boot/system/auto/demand/disabled
#   - type  : Type DWORD decoded  -> kernel-driver/fs-driver/own-process/
#             shared-process (+interactive); unknown -> 0xNN
#   - account : ObjectName (LocalSystem / NetworkService / LocalService / ...)
#   - svchost_group : the "svchost.exe -k <group>" group, taken from the
#             service's own ImagePath (authoritative on Win10/11). Falls back
#             to the SOFTWARE\...\Svchost list when given; - if not svchost.
#   - servicedll : Parameters\ServiceDll = the actual code a shared svchost
#             service runs (the dll behind the generic svchost.exe ImagePath)
#
# NOTES:
#   * SYSTEM alone is enough. SOFTWARE is optional: modern Windows no longer
#     lists every -k group under SOFTWARE\...\Svchost (services split into
#     their own svchost since Win10 1703), so the -k token in ImagePath is the
#     real source; SOFTWARE only backfills the classic shared groups.
#   * CurrentControlSet is resolved from SYSTEM\Select\Current (not hardcoded
#     to ControlSet001).
#   * DisplayName/Description are often @<dll>,-<id> resource references on
#     modern Windows; they are printed raw (resolving them needs the dll).
#   * Text fields are CSV-quoted ("") because ImagePath/Description contain
#     commas. The service column is first so `... | sort` groups by name.

set -u

PROG=${0##*/}
usage() { echo "usage: $PROG <SYSTEM-hive> [SOFTWARE-hive]" >&2; }

case "$#" in
    1) SYSTEM_HIVE=$1; SOFTWARE_HIVE="" ;;
    2) SYSTEM_HIVE=$1; SOFTWARE_HIVE=$2 ;;
    *) usage; exit 1 ;;
esac
[ -f "$SYSTEM_HIVE" ] || { echo "$PROG: not a file: $SYSTEM_HIVE" >&2; exit 1; }
if [ -n "$SOFTWARE_HIVE" ] && [ ! -f "$SOFTWARE_HIVE" ]; then
    echo "$PROG: not a file: $SOFTWARE_HIVE" >&2; exit 1
fi
command -v regf_decode >/dev/null 2>&1 || {
    echo "$PROG: regf_decode not found on PATH" >&2; exit 1; }

# --- 1) resolve CurrentControlSet from SYSTEM\Select\Current -----------------
cur=$(regf_decode -p "/ROOT/Select" "$SYSTEM_HIVE" 2>/dev/null \
      | awk -F'|' '$1 ~ /\/Select\/Current$/ {
            n=$3; sub(/.*\(/,"",n); sub(/\).*/,"",n); print n; exit }')
[ -n "${cur:-}" ] || cur=1
CS=$(printf "ControlSet%03d" "$cur")

# --- 2) svchost group map (serviceName -> groupName) from SOFTWARE -----------
SVCHOST_MAP=$(mktemp "${TMPDIR:-/tmp}/dfir_svchost.XXXXXX")
trap 'rm -f "$SVCHOST_MAP"' EXIT
if [ -n "$SOFTWARE_HIVE" ]; then
    regf_decode -p "/ROOT/Microsoft/Windows NT/CurrentVersion/Svchost" "$SOFTWARE_HIVE" 2>/dev/null \
      | awk -F'|' '$2=="REG_MULTI_SZ" {
            n=split($1, p, "/"); group=p[n];       # last path element = group
            m=split($3, mm, / \| /);               # members: " | "-separated
            for (i=1;i<=m;i++) { s=mm[i]; gsub(/^ +| +$/,"",s); if (s!="") print s"\t"group }
        }' > "$SVCHOST_MAP"
fi

# --- 3) enumerate services from SYSTEM\<CS>\Services, decode, join -----------
echo "service,start,type,account,svchost_group,image,servicedll,displayname,description"

regf_decode -p "/ROOT/$CS/Services" "$SYSTEM_HIVE" 2>/dev/null \
  | awk -F'|' -v cs="$CS" -v mapfile="$SVCHOST_MAP" '
    BEGIN {
        while ((getline line < mapfile) > 0) { split(line, a, "\t"); grp[a[1]]=a[2] }
        base = "/ROOT/" cs "/Services/"
        blen = length(base)
    }
    index($1, base) != 1 { next }                   # only under ...\Services\
    {
        rest = substr($1, blen+1)                   # "Svc" | "Svc/Start" | "Svc/Parameters/ServiceDll"
        slash = index(rest, "/")
        if (slash == 0) { svc = rest; field = "" }
        else { svc = substr(rest,1,slash-1); field = substr(rest,slash+1) }
        if (svc == "") next
        seen[svc] = 1
        val = $3
        if      (field=="Start")                 start_v[svc]=val
        else if (field=="Type")                  type_v[svc]=val
        else if (field=="ImagePath")             image_v[svc]=val
        else if (field=="ObjectName")            obj_v[svc]=val
        else if (field=="DisplayName")           disp_v[svc]=val
        else if (field=="Description")            desc_v[svc]=val
        else if (field=="Parameters/ServiceDll") dll_v[svc]=val
    }
    END {
        for (s in seen) {
            g = kgroup(image_v[s])          # -k <group> from ImagePath (authoritative)
            if (g == "") g = grp[s]          # backfill from SOFTWARE\Svchost list
            printf "%s,%s,%s,%s,%s,%s,%s,%s,%s\n",
                q(s),
                q(decode_start(start_v[s])),
                q(decode_type(type_v[s])),
                q(dash(obj_v[s])),
                q(dash(g)),
                q(dash(image_v[s])),
                q(dash(dll_v[s])),
                q(dash(disp_v[s])),
                q(dash(desc_v[s]))
        }
    }
    function dash(x) { return (x=="") ? "-" : x }
    function kgroup(img,  a,n,i) {            # extract <group> after "-k" in ImagePath
        if (img=="") return ""
        n=split(img, a, /[ \t]+/)
        for (i=1;i<n;i++) if (a[i]=="-k") return a[i+1]
        return ""
    }
    function q(x) { gsub(/"/,"\"\"",x); return "\"" x "\"" }
    function dnum(v,  n) { n=v; sub(/.*\(/,"",n); sub(/\).*/,"",n); return n+0 }
    function decode_start(v,  n) {
        if (v=="") return "-"
        n=dnum(v)
        if (n==0) return "boot"
        if (n==1) return "system"
        if (n==2) return "auto"
        if (n==3) return "demand"
        if (n==4) return "disabled"
        return n
    }
    function decode_type(v,  n,inter,s) {
        if (v=="") return "-"
        n=dnum(v); inter=0
        if (n>=256) { inter=1; n=n%256 }            # strip SERVICE_INTERACTIVE (0x100)
        if      (n==1)  s="kernel-driver"
        else if (n==2)  s="fs-driver"
        else if (n==16) s="own-process"
        else if (n==32) s="shared-process"
        else            s=sprintf("0x%x", n)
        if (inter) s=s "+interactive"
        return s
    }
  ' | LC_ALL=C sort -t, -k1,1
