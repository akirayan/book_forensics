/*
 * jl_appid.c - Windows JumpList AppID calculator
 *
 * JumpList(*.automaticDestinations-ms / *.customDestinations-ms)のファイル名は、
 * アプリの「実行ファイルパス」または「AppUserModelID(AUMID)」を CRC-64 した16進である。
 * 本ツールはその AppID を自分で計算して、ファイル名からアプリを逆引き・検証する。
 *
 * アルゴリズム(reflected CRC-64):
 *   poly = 0x92C64265D32139A4, init = 0xFFFFFFFFFFFFFFFF, 末尾XORなし
 *   入力を「大文字化」して UTF-16LE 化し CRC。出力は上位32bit→下位32bitの順(ビッグエンディアン)。
 *   JumpList のファイル名は先頭の 0 を省く(15桁になることがある)。
 *   システムが自動付与するアプリは、パスを KNOWNFOLDER GUID で正規化してから CRC する。
 *   明示的な AUMID を持つ(パッケージ版など)アプリは、AUMID 文字列をそのまま CRC する。
 *
 * 検証済みテストベクタ:
 *   {1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\notepad.exe -> 9b9cdc69c1c24e2b (notepad x64)
 *   {D65231B0-B2F1-4857-A4CE-A8E7C6EA7D27}\notepad.exe -> 918e0ecb43d17e23 (notepad 32bit)
 *   Microsoft.WindowsNotepad_8wekyb3d8bbwe!App         -> 0a61657a5e5dfbdc (Win11 メモ帳)
 *
 * Usage: jl_appid "<path-or-AUMID>" [...]
 *   例: jl_appid "C:\Windows\System32\notepad.exe"
 *       jl_appid "Microsoft.WindowsNotepad_8wekyb3d8bbwe!App"
 *
 * 注: 大文字化は ASCII のみ(アプリのパス/AUMID は通常 ASCII)。
 *
 * Compile: gcc -Wall -Wextra -O2 -std=gnu11 -o jl_appid jl_appid.c  (または make)
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

#define POLY64 0x92C64265D32139A4ULL

static uint64_t crc_table[256];

static void crc_init(void)
{
    for (int i = 0; i < 256; i++) {
        uint64_t lv = (uint64_t)i;
        for (int j = 0; j < 8; j++) {
            int fl = lv & 1;
            lv >>= 1;
            if (fl) lv ^= POLY64;
        }
        crc_table[i] = lv;
    }
}

/* 大文字化した文字列を UTF-16LE 1バイトずつ CRC に流す(ASCII前提) */
static uint64_t appid_crc(const char *s)
{
    uint64_t crc = 0xFFFFFFFFFFFFFFFFULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char lo = (unsigned char)toupper(*p);  /* 低位バイト(大文字化) */
        unsigned char hi = 0x00;                        /* 高位バイト(ASCIIなら0) */
        crc = (crc >> 8) ^ crc_table[(crc ^ lo) & 0xFF];
        crc = (crc >> 8) ^ crc_table[(crc ^ hi) & 0xFF];
    }
    return crc;
}

/* 代表的な KNOWNFOLDER 正規化(長い接頭辞から順に、大小無視で置換) */
struct kf { const char *prefix; const char *guid; };
static const struct kf KF[] = {
    { "C:\\Windows\\System32", "{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}" },
    { "C:\\Windows\\SysWOW64", "{D65231B0-B2F1-4857-A4CE-A8E7C6EA7D27}" },
    { "C:\\Program Files (x86)", "{7C5A40EF-A0FB-4BFC-874A-C0F2E0B9FA8E}" },
    { "C:\\Program Files", "{6D809377-6AF0-444B-8957-A3773F02200E}" },
    { "C:\\Windows", "{F38BF404-1D43-42F2-9305-67DE0B28FC23}" },
    { NULL, NULL }
};

/* 入力がドライブ文字で始まる実パスなら KNOWNFOLDER GUID 形へ。それ以外は素通し。 */
static void normalize(const char *in, char *out, size_t outsz)
{
    if (!(isalpha((unsigned char)in[0]) && in[1] == ':' && in[2] == '\\')) {
        snprintf(out, outsz, "%s", in);   /* AUMID や GUID 形はそのまま */
        return;
    }
    for (const struct kf *k = KF; k->prefix; k++) {
        size_t plen = strlen(k->prefix);
        if (strncasecmp(in, k->prefix, plen) == 0) {
            snprintf(out, outsz, "%s%s", k->guid, in + plen);
            return;
        }
    }
    snprintf(out, outsz, "%s", in);        /* 未知の接頭辞はそのまま(未正規化) */
}

static void print_one(const char *in)
{
    char norm[1024];
    normalize(in, norm, sizeof(norm));
    uint64_t crc = appid_crc(norm);
    char full[17];
    snprintf(full, sizeof(full), "%016llx", (unsigned long long)crc);
    const char *fname = full;
    while (*fname == '0' && *(fname + 1)) fname++;  /* 先頭0を省く = ファイル名 */
    printf("%s  %s\n", fname, in);
    if (strcmp(norm, in) != 0)
        printf("    (normalized: %s)\n", norm);
}

/* ---- 逆引き: AppID → 既知アプリ名 ----
 * パス/AUMIDから算出はできるが、AppID→名前は逆算できない(ハッシュ)ので表で引く。 */

/* 逆引き用の内蔵既知リスト(主要/本書で特定したもの。全量は appids.csv) */
static const struct { const char *id, *name; } KNOWN_APPIDS[] = {
    { "a61657a5e5dfbdc",  "Notepad (Windows 11)" },
    { "9b9cdc69c1c24e2b", "Notepad (x64)"        },
    { "918e0ecb43d17e23", "Notepad (x86)"        },
    { "a52b0784bd667468", "Photos"               },
    { "ccba5a5986c77e43", "Microsoft Edge"       },
    { "f01b4d95cf55d32a", "Explorer, folders"    },
    { "1b4dd67f29cb1962", "explorer.exe"         },
    { "5f7b5f1e01b83767", "Explorer, files"      },
    { "1c7a9be1b15a03ba", "Snipping Tool"        },
    { "fb3b0dbfee58fac8", "Microsoft Word"       },
    { "b8ab77100df80ab2", "Microsoft Excel"      },
    { "d00655d2aa12ff6d", "Microsoft PowerPoint" },
    { "d67eec451f4b0a17", "Microsoft Teams"      },
    { "1bc392b8e104a00e", "Remote Desktop"       },
    { "de48a32edcbe79e4", "Acrobat Reader DC"    },
    { NULL, NULL }
};

/* 先頭0を除いた位置を返す */
static const char *strip0(const char *s) { while (*s == '0' && *(s+1)) s++; return s; }

/* 入力が AppID(16進。任意で .automaticDestinations-ms 等の拡張子付き)なら
 * 小文字・先頭0除去して out に入れ 1 を返す。違えば 0。 */
static int normalize_appid(const char *in, char *out, size_t outsz)
{
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", in);
    char *dot = strchr(buf, '.');
    if (dot) *dot = '\0';                   /* 拡張子を外す */
    size_t n = strlen(buf);
    if (n == 0 || n > 16) return 0;
    for (size_t i = 0; i < n; i++)
        if (!isxdigit((unsigned char)buf[i])) return 0;
    char low[32];
    for (size_t i = 0; i < n; i++) low[i] = (char)tolower((unsigned char)buf[i]);
    low[n] = '\0';
    snprintf(out, outsz, "%s", strip0(low));
    return 1;
}

static const char *known_appid_name(const char *appid)
{
    for (int i = 0; KNOWN_APPIDS[i].id; i++)
        if (strcasecmp(strip0(KNOWN_APPIDS[i].id), appid) == 0) return KNOWN_APPIDS[i].name;
    return NULL;
}

/* appids.csv(appid,name,source) を開いて逆引き */
static int lookup_csv(const char *csv_path, const char *appid, char *out, size_t outsz)
{
    FILE *f = fopen(csv_path, "r");
    if (!f) return 0;
    char line[1024]; int found = 0;
    while (fgets(line, sizeof(line), f)) {
        char *c1 = strchr(line, ','); if (!c1) continue;
        *c1 = '\0'; char *name = c1 + 1;
        char *c2 = strchr(name, ','); if (c2) *c2 = '\0';
        if (strcasecmp(strip0(line), appid) == 0) {
            snprintf(out, outsz, "%s", name); found = 1; break;
        }
    }
    fclose(f);
    return found;
}

static void reverse_one(const char *appid, const char *csv_opt, const char *argv0)
{
    char name[256];
    /* 1) 内蔵既知リスト */
    const char *k = known_appid_name(appid);
    if (k) { printf("%s  %s  (built-in)\n", appid, k); return; }
    /* 2) appids.csv: -f / ./appids.csv / バイナリと同じディレクトリ */
    char path[1200];
    const char *cands[3]; int nc = 0;
    if (csv_opt) cands[nc++] = csv_opt;
    cands[nc++] = "appids.csv";
    char dirbuf[1024];
    if (argv0 && strchr(argv0, '/')) {
        snprintf(dirbuf, sizeof(dirbuf), "%s", argv0);
        char *slash = strrchr(dirbuf, '/');
        if (slash) { *slash = '\0';
            snprintf(path, sizeof(path), "%s/appids.csv", dirbuf); cands[nc++] = path; }
    }
    for (int i = 0; i < nc; i++)
        if (lookup_csv(cands[i], appid, name, sizeof(name))) {
            printf("%s  %s  (%s)\n", appid, name, cands[i]); return;
        }
    printf("%s  unknown  (appids.csv / forensics.wiki を参照)\n", appid);
}

int main(int argc, char **argv)
{
    crc_init();
    const char *csv_opt = NULL;
    int nargs = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) { csv_opt = argv[++i]; continue; }
        nargs++;
    }
    if (nargs == 0) {
        fprintf(stderr,
            "Usage: jl_appid [-f appids.csv] <path|AUMID|AppID> [...]\n"
            "  パス/AUMID -> AppID を計算:  jl_appid \"C:\\\\Windows\\\\System32\\\\notepad.exe\"\n"
            "                               jl_appid \"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App\"\n"
            "  AppID -> 既知アプリ名を逆引き: jl_appid a61657a5e5dfbdc\n"
            "                               jl_appid a61657a5e5dfbdc.automaticDestinations-ms\n");
        return 2;
    }
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0) { i++; continue; }
        char appid[32];
        if (normalize_appid(argv[i], appid, sizeof(appid)))
            reverse_one(appid, csv_opt, argv[0]);   /* 16進 -> 逆引き */
        else
            print_one(argv[i]);                     /* パス/AUMID -> 計算 */
    }
    return 0;
}
