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

int main(int argc, char **argv)
{
    crc_init();
    if (argc < 2) {
        fprintf(stderr,
            "Usage: jl_appid \"<path-or-AUMID>\" [...]\n"
            "  例: jl_appid \"C:\\\\Windows\\\\System32\\\\notepad.exe\"\n"
            "      jl_appid \"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App\"\n"
            "出力: <AppID(ファイル名形)>  <入力>\n");
        return 2;
    }
    for (int i = 1; i < argc; i++)
        print_one(argv[i]);
    return 0;
}
