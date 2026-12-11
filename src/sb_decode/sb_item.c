/*
 * sb_item.c
 *
 * ShellBags の構造(PIDL/SHITEMID)デコード層。sb_decode_v04.c の「構造解読」部を
 * そのまま移植（ハイブ解析層は regf_decode に委ねたので除去）。
 * 依存グローバルは g_verbose / g_dump_type のみ（sb_main.h で extern）。
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>

#include "sb_main.h"
#include "sb_item.h"

/* Shell Item type byte (offset 0x02) */
#define SI_TYPE_GUID        0x1F
#define SI_TYPE_DRIVE       0x2F
#define SI_TYPE_FOLDER      0x31
#define SI_TYPE_FILE        0x32
#define SI_TYPE_FOLDER_NT   0x41

/* 前方宣言（dump_shell_item が後方の hexdump を呼ぶため） */
static void hexdump(const uint8_t *data, uint16_t len, const char *label, uint8_t type);

static size_t utf16le_to_utf8(const uint8_t *src, size_t src_len,
                               char *dst, size_t dst_len)
{
    size_t si = 0, di = 0;
    while (si + 2 <= src_len && di + 4 < dst_len) {
        uint32_t cp = (uint32_t)src[si] | ((uint32_t)src[si+1] << 8);
        si += 2;
        if (cp == 0) break;  /* U+0000 = NUL終端（type=0x35/0x36対応） */
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (si + 2 <= src_len) {
                uint32_t low = (uint32_t)src[si] | ((uint32_t)src[si+1] << 8);
                si += 2;
                cp = (low >= 0xDC00 && low <= 0xDFFF)
                   ? 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00)
                   : 0xFFFD;
            } else { cp = 0xFFFD; }
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        if      (cp < 0x80)    { dst[di++] = (char)cp; }
        else if (cp < 0x800)   { dst[di++] = (char)(0xC0|(cp>>6));
                                  dst[di++] = (char)(0x80|(cp&0x3F)); }
        else if (cp < 0x10000) { dst[di++] = (char)(0xE0|(cp>>12));
                                  dst[di++] = (char)(0x80|((cp>>6)&0x3F));
                                  dst[di++] = (char)(0x80|(cp&0x3F)); }
        else                   { dst[di++] = (char)(0xF0|(cp>>18));
                                  dst[di++] = (char)(0x80|((cp>>12)&0x3F));
                                  dst[di++] = (char)(0x80|((cp>>6)&0x3F));
                                  dst[di++] = (char)(0x80|(cp&0x3F)); }
    }
    dst[di] = '\0';
    return di;
}

static uint64_t __attribute__((unused)) read_filetime(const uint8_t *p)
{
    uint64_t lo = *(const uint32_t *)p;
    uint64_t hi = *(const uint32_t *)(p + 4);
    return (hi << 32) | lo;
}

static void __attribute__((unused)) filetime_to_str(uint64_t ft, char *buf, size_t buflen)
{
    if (ft == 0) { snprintf(buf, buflen, "N/A"); return; }
    uint64_t unix_sec = ft / 10000000ULL - 11644473600ULL;
    time_t   t        = (time_t)unix_sec;
    struct tm *tm     = gmtime(&t);
    if (!tm) { snprintf(buf, buflen, "Invalid"); return; }
    strftime(buf, buflen, "%Y-%m-%dT%H:%M:%S", tm);
}
/* TODO v02: Shell Item拡張ブロックのNTFSタイムスタンプ解析で使用 */
#pragma GCC diagnostic ignored "-Wunused-function"

/*
 * FATタイムスタンプ → UTC文字列
 * date: FATDate uint16  (bits 15-9=year+1980, 8-5=month, 4-0=day)
 * time: FATTime uint16  (bits 15-11=hour, 10-5=min, 4-0=sec/2)
 */
static void fattime_to_str(uint16_t date, uint16_t time_val,
                            char *buf, size_t buflen)
{
    if (date == 0) { snprintf(buf, buflen, "N/A"); return; }
    int year  = ((date >> 9) & 0x7F) + 1980;
    int month = (date >> 5) & 0x0F;
    int day   =  date       & 0x1F;
    int hour  = (time_val >> 11) & 0x1F;
    int min   = (time_val >>  5) & 0x3F;
    int sec   = (time_val & 0x1F) * 2;
    /*
     * 無効値チェック。
     * date/time ともに検証する。
     * FAT の sec フィールドは sec/2 を格納するため最大値は 30 (→ 60秒) だが
     * 60秒は不正なので sec > 59 を弾く。
     * min は 6bit (0-63) だが有効範囲は 0-59 のみ。
     * hour は 5bit (0-31) だが有効範囲は 0-23 のみ。
     */
    if (month < 1 || month > 12 || day < 1 || day > 31 ||
        hour > 23 || min > 59 || sec > 59) {
        snprintf(buf, buflen, "N/A"); return;
    }
    snprintf(buf, buflen, "%04d-%02d-%02dT%02d:%02d:%02d",
             year, month, day, hour, min, sec);
}

#define HEXDUMP_COLS 16

void dump_shell_item(const char *label, const char *vname,
                             const uint8_t *data, uint16_t size)
{
    uint8_t type = size >= 3 ? data[2] : 0;

    /* -t TYPE が指定されていれば、一致するtypeのみダンプ */
    if (g_dump_type >= 0 && type != (uint8_t)g_dump_type)
        return;

    fprintf(stderr, "# hexdump [%s vname=%s type=0x%02X size=%u]\n",
            label, vname, type, size);

    /* xxd スタイル: 16バイト/行、オフセット + hex + ASCII */
    for (uint16_t row = 0; row < size; row += HEXDUMP_COLS) {
        fprintf(stderr, "# %04X  ", row);
        for (int col = 0; col < HEXDUMP_COLS; col++) {
            if (row + col < size)
                fprintf(stderr, "%02X ", data[row + col]);
            else
                fprintf(stderr, "   ");
            if (col == 7) fprintf(stderr, " ");  /* 8バイト区切り */
        }
        fprintf(stderr, " |");
        for (int col = 0; col < HEXDUMP_COLS && row + col < size; col++) {
            uint8_t c = data[row + col];
            fprintf(stderr, "%c", (c >= 0x20 && c < 0x7F) ? c : '.');
        }
        fprintf(stderr, "|\n");
    }

    /* type 別オフセットアノテーション */
    switch (type) {
    case 0x31:
    case 0x32:
    case 0x35:
    case 0x36:
        /*
         * FileEntry系の既知オフセット（確認対象）:
         *   0x00 uint16  item_size
         *   0x02 uint8   type
         *   0x03 uint8   unknown (flags?)
         *   0x04 uint32  file_size
         *   0x08 uint16  modified_date (FATDate)
         *   0x0A uint16  modified_time (FATTime)
         *   0x0C uint16  file_attributes
         *   0x0E char[]  short_name (ASCII NUL終端)
         */
        fprintf(stderr, "#      -- FileEntry offsets --\n");
        if (size > 0x01)
            fprintf(stderr, "#   [0x00] item_size     = 0x%04X (%u)\n",
                    *(const uint16_t *)data, *(const uint16_t *)data);
        if (size > 0x02)
            fprintf(stderr, "#   [0x02] type          = 0x%02X\n", data[2]);
        if (size > 0x03)
            fprintf(stderr, "#   [0x03] unknown       = 0x%02X\n", data[3]);
        if (size > 0x07) {
            uint32_t fsz = *(const uint32_t *)(data + 0x04);
            fprintf(stderr, "#   [0x04] file_size     = 0x%08X (%u)\n", fsz, fsz);
        }
        if (size > 0x09) {
            /* FileEntry 0x08=FATDate(date), 0x0A=FATTime(time) -- libfwsi 準拠 */
            uint16_t fat_date = *(const uint16_t *)(data + 0x08);
            uint16_t fat_time = *(const uint16_t *)(data + 0x0A);
            /* FATDate: bits 15-9=year+1980, 8-5=month, 4-0=day */
            int year  = ((fat_date >> 9) & 0x7F) + 1980;
            int month = (fat_date >> 5) & 0x0F;
            int day   =  fat_date       & 0x1F;
            /* FATTime: bits 15-11=hour, 10-5=min, 4-0=sec/2 */
            int hour = (fat_time >> 11) & 0x1F;
            int min  = (fat_time >>  5) & 0x3F;
            int sec  = (fat_time & 0x1F) * 2;
            fprintf(stderr,
                    "#   [0x08] modified_date = 0x%04X "
                    "(year=%d month=%d day=%d)\n",
                    fat_date, year, month, day);
            fprintf(stderr,
                    "#   [0x0A] modified_time = 0x%04X "
                    "(hour=%d min=%d sec=%d)\n",
                    fat_time, hour, min, sec);
        }
        if (size > 0x0D) {
            uint16_t attrs = *(const uint16_t *)(data + 0x0C);
            fprintf(stderr, "#   [0x0C] file_attrs    = 0x%04X\n", attrs);
        }
        if (size > 0x0E) {
            /* 短名: ASCII NUL終端 */
            const char *sn = (const char *)(data + 0x0E);
            size_t snlen = strnlen(sn, size - 0x0E);
            fprintf(stderr, "#   [0x0E] short_name    = \"%.*s\"\n",
                    (int)snlen, sn);
            /* 短名の直後（NUL込み、2バイトアライン）から拡張ブロック開始 */
            uint16_t ext_start = (uint16_t)(0x0E + snlen + 1);
            if (ext_start % 2) ext_start++;  /* 2バイトアライン */
            if (ext_start + 2 <= size) {
                fprintf(stderr,
                        "#   [0x%02X] ext_block_start? "
                        "= %02X %02X (size >= 3 で Extension Block)\n",
                        ext_start,
                        data[ext_start], data[ext_start + 1]);
                /* Extension Block の先頭: cb(uint16) + ver(uint16) */
                if (ext_start + 4 <= size) {
                    uint16_t cb  = *(const uint16_t *)(data + ext_start);
                    uint16_t ver = *(const uint16_t *)(data + ext_start + 2);
                    fprintf(stderr,
                            "#         ext cb=0x%04X ver=0x%04X\n", cb, ver);
                    /* ver=0x0003以上: Unicode長名あり */
                    if (ver >= 3 && ext_start + 8 <= size) {
                        /* FileTimeCreate/Access/Modified (FILETIME 8bytes×3) */
                        /* その後にUnicode長名 */
                        /* ver=0x0003: cb後にFILETIME×3, short_nameはASCII */
                        /* ver=0x0007/0x0008: さらにLocalized名など */
                        uint16_t uname_off = (uint16_t)(ext_start + 4 + 8 + 8 + 8);
                        /* FILETIME×3 = 24bytes, ver>=7では追加フィールドあり */
                        if (uname_off + 2 <= size) {
                            fprintf(stderr,
                                    "#         Unicode longname offset est. "
                                    "= 0x%04X\n", uname_off);
                            /* UTF-16LE 確認: 最初の2バイト */
                            fprintf(stderr,
                                    "#         first 2 bytes: %02X %02X\n",
                                    data[uname_off], data[uname_off+1]);
                        }
                    }
                }
            }
        }
        break;

    case 0x1F:
        fprintf(stderr, "#      -- GUID Item --\n");
        if (size >= 0x14)
            fprintf(stderr,
                    "#   [0x04] GUID = %02X%02X%02X%02X-%02X%02X-%02X%02X"
                    "-%02X%02X-%02X%02X%02X%02X%02X%02X\n",
                    data[4],data[5],data[6],data[7],
                    data[8],data[9], data[10],data[11],
                    data[12],data[13],
                    data[14],data[15],data[16],data[17],data[18],data[19]);
        break;

    case 0x2F:
        fprintf(stderr, "#      -- Drive Letter --\n");
        fprintf(stderr, "#   [0x03] drive_letter = '%c' (0x%02X)\n",
                size > 3 ? data[3] : '?', size > 3 ? data[3] : 0);
        break;

    default:
        /* 未知typeはアノテーションなし、hexのみ */
        break;
    }
    fprintf(stderr, "#\n");
}

/* ─────────────────────────────────────────────────────────────────
   Shell Item デコード
   ───────────────────────────────────────────────────────────────── */

/* ─────────────────────────────────────────────────────────────────
   BEEF0004 拡張ブロックから Unicode長名を取得する
   ───────────────────────────────────────────────────────────────── */
/*
 * BEEF0004 (Extension Block) 構造（ver=9の場合）:
 *   +0x00: cb       uint16  ブロック全体サイズ
 *   +0x02: ver      uint16  (0x0009)
 *   +0x04: sig      uint32  0xBEEF0004
 *   +0x08: FATDate  uint16  作成日
 *   +0x0A: FATTime  uint16  作成時刻
 *   +0x0C: FATDate  uint16  アクセス日
 *   +0x0E: FATTime  uint16  アクセス時刻
 *   +0x10: uint16   Unicode名の相対オフセット (ext_start からの距離)
 *   ...
 *   [ext_start + offset]: UTF-16LE Unicode長名 (U+0000終端)
 *
 * 実データ検証 (Hercules):
 *   ext_start=0x18, +0x10 → 0x2E, Unicode at 0x18+0x2E=0x46 → "Hercules" ✓
 *   ext_start=0x18, +0x10 → 0x2E, Unicode at 0x18+0x2E=0x46 → "Documents" ✓
 *   ext_start=0x12, +0x10 → 0x2E, Unicode at 0x12+0x2E=0x40 → "IBM" ✓
 *
 * 引数:
 *   item      : Shell Item バイト列先頭
 *   item_size : Shell Item サイズ
 *   ext_start : 拡張ブロック開始オフセット（item内の位置）
 *   dst       : UTF-8出力バッファ
 *   dst_len   : バッファサイズ
 * 戻り値: 書き込んだバイト数。0=失敗（シグネチャ不一致・範囲外等）
 */
static size_t beef0004_longname(const uint8_t *item, uint16_t item_size,
                                 uint16_t ext_start,
                                 char *dst, size_t dst_len)
{
    /* 最低限必要なサイズ: sig(4) + ver(2) + cb(2) + ... + offset_field(2) */
    if ((uint32_t)ext_start + 0x12u > item_size) return 0;

    uint32_t sig = *(const uint32_t *)(item + ext_start + 4);
    if (sig != 0xBEEF0004U) return 0;

    uint16_t ver = *(const uint16_t *)(item + ext_start + 2);
    if (ver < 3) return 0;  /* ver<3 はUnicode長名フィールドなし */

    /* ext_start+0x10: Unicode名への相対オフセット */
    uint16_t uname_rel = *(const uint16_t *)(item + ext_start + 0x10);
    uint32_t uname_abs = (uint32_t)ext_start + uname_rel;
    if (uname_abs >= item_size) return 0;

    size_t max_len = item_size - (uint16_t)uname_abs;
    return utf16le_to_utf8(item + uname_abs, max_len, dst, dst_len);
}

/*
 * BEEF0004 から作成日時・アクセス日時・MFT File Ref を取得する。
 *
 * BEEF0004 Extension Block 構造 (ext_start からのオフセット):
 *   +0x00: cb       uint16  ブロック全体サイズ
 *   +0x02: ver      uint16  バージョン (通常 0x0003〜0x000A)
 *   +0x04: sig      uint32  0xBEEF0004
 *   +0x08: FATDate  uint16  作成日
 *   +0x0A: FATTime  uint16  作成時刻
 *   +0x0C: FATDate  uint16  アクセス日
 *   +0x0E: FATTime  uint16  アクセス時刻
 *   +0x10: uint16   Unicode名への相対オフセット
 *   [ver>=7]
 *   +0x12: uint16   ローカライズ名オフセット
 *   [ver>=8]
 *   +0x14: uint32   MFT エントリ番号（LE）
 *   +0x1A: uint16   MFT シーケンス番号（LE）
 *           （詳細オフセットと実データ検証は beef0004_info 内のコメント参照）
 *
 * 注: MFT File Ref はそのフォルダが存在するファイルシステム（外付けSSDを含む）
 *     のMFTエントリを指す。C:ドライブのShellBagsに外付けSSDのフォルダが記録
 *     された場合、このMFT File RefはそのSSDのMFTのエントリ番号である。
 */
static void beef0004_info(const uint8_t *item, uint16_t item_size,
                          uint16_t ext_start,
                          char *created_buf, size_t created_len,
                          char *accessed_buf, size_t accessed_len,
                          char *mftref_buf, size_t mftref_len)
{
    snprintf(created_buf,  created_len,  "N/A");
    snprintf(accessed_buf, accessed_len, "N/A");
    snprintf(mftref_buf,   mftref_len,   "N/A");

    /* シグネチャ確認に最低限必要なサイズ */
    if ((uint32_t)ext_start + 0x10u > item_size) return;

    uint32_t sig = *(const uint32_t *)(item + ext_start + 4);
    if (sig != 0xBEEF0004U) return;

    uint16_t ver = *(const uint16_t *)(item + ext_start + 2);

    /* created: +0x08/+0x0A */
    if ((uint32_t)ext_start + 0x0Cu <= item_size) {
        uint16_t fat_date = *(const uint16_t *)(item + ext_start + 0x08);
        uint16_t fat_time = *(const uint16_t *)(item + ext_start + 0x0A);
        fattime_to_str(fat_date, fat_time, created_buf, created_len);
    }

    /* accessed: +0x0C/+0x0E */
    if ((uint32_t)ext_start + 0x10u <= item_size) {
        uint16_t fat_date = *(const uint16_t *)(item + ext_start + 0x0C);
        uint16_t fat_time = *(const uint16_t *)(item + ext_start + 0x0E);
        fattime_to_str(fat_date, fat_time, accessed_buf, accessed_len);
    }

    /* MFT File Reference: ver>=8
     * BEEF0004 Extension Block オフセット（ext_startからの相対）:
     *   +0x12: localized name offset (uint16, ver>=7)
     *   +0x14: MFT entry number (uint32 LE)
     *   +0x18: padding / unknown (6 bytes)
     *   +0x1A: MFT sequence number (uint16 LE)
     *
     * 実データ検証（E:\Users\p252027\Desktop, ver=9）:
     *   data[ext+0x12:] = 00 00 | 04 94 02 00 | 00 00 00 00 00 00 | 15 00
     *                     locname  entry=168964   padding             seq=21
     *   RegRipper: 168964/21 ✓
     *
     * 最小必要サイズ: ext_start + 0x1C
     */
    if (ver >= 8 && (uint32_t)ext_start + 0x1Cu <= item_size) {
        uint32_t entry_num;
        uint16_t seq_num;
        memcpy(&entry_num, item + ext_start + 0x14, 4);
        memcpy(&seq_num,   item + ext_start + 0x1A, 2);
        /* entry < 16 はFATダミー値またはNTFSシステムファイル領域 */
        if (entry_num >= 16) {
            snprintf(mftref_buf, mftref_len, "%u/%u",
                     (unsigned)entry_num, (unsigned)seq_num);
        }
    }
}

/*
 * 後方互換ラッパー: beef0004_accessed (既存呼び出し箇所用)
 */
static void beef0004_accessed(const uint8_t *item, uint16_t item_size,
                               uint16_t ext_start,
                               char *buf, size_t buflen)
{
    char cr[64], mf[32];
    beef0004_info(item, item_size, ext_start,
                  cr, sizeof(cr),
                  buf, buflen,
                  mf, sizeof(mf));
}

/* GUID → "My Computer" など代表的なラベルに変換 */
/*
 * 既知GUIDをラベルに変換。未知の場合は NULL を返す。
 * GUIDはレジストリのバイト順（Data1/2/3はLE、Data4はBE）で格納されている。
 */
static const char *guid_to_label(const uint8_t *guid16)
{
    /*
     * Windows Shell Known Folder GUIDs（レジストリ格納順 = LE/LE/LE/BE）
     * 参考: https://learn.microsoft.com/en-us/windows/win32/shell/knownfolderid
     */
    static const struct { uint8_t guid[16]; const char *label; } tbl[] = {
        /* 20D04FE0-3AEA-1069-A2D8-08002B30309D = My Computer */
        { {0xE0,0x4F,0xD0,0x20,0xEA,0x3A,0x69,0x10,
           0xA2,0xD8,0x08,0x00,0x2B,0x30,0x30,0x9D}, "My Computer" },
        /* B4BFCC3A-DB2C-424C-B029-7FE99A87C641 = Desktop */
        { {0x3A,0xCC,0xBF,0xB4,0x2C,0xDB,0x4C,0x42,
           0xB0,0x29,0x7F,0xE9,0x9A,0x87,0xC6,0x41}, "Desktop" },
        /* FDD39AD0-238F-46AF-ADB4-6C85480369C7 = Documents */
        { {0xD0,0x9A,0xD3,0xFD,0x8F,0x23,0xAF,0x46,
           0xAD,0xB4,0x6C,0x85,0x48,0x03,0x69,0xC7}, "Documents" },
        /* A8CDFF1C-4878-43BE-B5FD-F8091C1C60D0 = Documents (This PC) */
        { {0x1C,0xFF,0xCD,0xA8,0x78,0x48,0xBE,0x43,
           0xB5,0xFD,0xF8,0x09,0x1C,0x1C,0x60,0xD0}, "Documents" },
        /* 374DE290-123F-4565-9164-39C4925E467B = Downloads */
        { {0x90,0xE2,0x4D,0x37,0x3F,0x12,0x65,0x45,
           0x91,0x64,0x39,0xC4,0x92,0x5E,0x46,0x7B}, "Downloads" },
        /* 33E28130-4E1E-4676-835A-98395C3BC3BB = Pictures */
        { {0x30,0x81,0xE2,0x33,0x1E,0x4E,0x76,0x46,
           0x83,0x5A,0x98,0x39,0x5C,0x3B,0xC3,0xBB}, "Pictures" },
        /* 4BD8D571-6D19-48D3-BE97-422220080E43 = Music */
        { {0x71,0xD5,0xD8,0x4B,0x19,0x6D,0xD3,0x48,
           0xBE,0x97,0x42,0x22,0x20,0x08,0x0E,0x43}, "Music" },
        /* 18989B1D-99B5-4557-8406-AB142721021D = Videos */
        { {0x1D,0x9B,0x98,0x18,0xB5,0x99,0x57,0x45,
           0x84,0x06,0xAB,0x14,0x27,0x21,0x02,0x1D}, "Videos" },
        /* 905E63B6-C1CF-4946-B65F-4A0094191A3C = Program Files */
        { {0xB6,0x63,0x5E,0x90,0xCF,0xC1,0x46,0x49,
           0xB6,0x5F,0x4A,0x00,0x94,0x19,0x1A,0x3C}, "Program Files" },
        /* 3EB685DB-65F9-4CF6-A03A-E3EF65729F3D = AppData (Roaming) */
        { {0xDB,0x85,0xB6,0x3E,0xF9,0x65,0xF6,0x4C,
           0xA0,0x3A,0xE3,0xEF,0x65,0x72,0x9F,0x3D}, "AppData (Roaming)" },
        /* B7534005-2070-4A63-8F45-8C7F57C85C04 = Recycle Bin */
        { {0x05,0x40,0x53,0xB7,0x70,0x20,0x63,0x4A,
           0x8F,0x45,0x8C,0x7F,0x57,0xC8,0x5C,0x04}, "Recycle Bin" },
        /* 645FF040-5081-101B-9F08-00AA002F954E = Recycle Bin (alt) */
        { {0x40,0xF0,0x5F,0x64,0x81,0x50,0x1B,0x10,
           0x9F,0x08,0x00,0xAA,0x00,0x2F,0x95,0x4E}, "Recycle Bin" },
        /* AE50C081-EBD2-438A-8655-8A092E34987A = OneDrive */
        { {0x81,0xC0,0x50,0xAE,0xD2,0xEB,0x8A,0x43,
           0x86,0x55,0x8A,0x09,0x2E,0x34,0x98,0x7A}, "OneDrive" },
        /* F02C1A0D-BE21-4350-88B0-7367FC96EF3C = Network */
        { {0x0D,0x1A,0x2C,0xF0,0x21,0xBE,0x50,0x43,
           0x88,0xB0,0x73,0x67,0xFC,0x96,0xEF,0x3C}, "Network" },
        /* 59031A47-3F72-44A7-89C5-5595FE6B30EE = Users */
        { {0x47,0x1A,0x03,0x59,0x72,0x3F,0xA7,0x44,
           0x89,0xC5,0x55,0x95,0xFE,0x6B,0x30,0xEE}, "Users" },
        /* 26EE0668-A00A-44D7-9371-BEB064C98683 = Control Panel */
        { {0x68,0x06,0xEE,0x26,0x0A,0xA0,0xD7,0x44,
           0x93,0x71,0xBE,0xB0,0x64,0xC9,0x86,0x83}, "Control Panel" },
    };
    for (size_t i = 0; i < sizeof(tbl)/sizeof(tbl[0]); i++)
        if (memcmp(guid16, tbl[i].guid, 16) == 0)
            return tbl[i].label;
    return NULL;  /* 未知 */
}

/*
 * GUIDバイト列を "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}" 形式の文字列に変換。
 * Windows のレジストリ格納順（Data1/2/3 は LE、Data4 は BE）に対応。
 */
static void guid_to_str(const uint8_t *guid16, char *buf, size_t buflen)
{
    uint32_t d1 = (uint32_t)guid16[0]        | ((uint32_t)guid16[1] << 8)
                | ((uint32_t)guid16[2] << 16) | ((uint32_t)guid16[3] << 24);
    uint16_t d2 = (uint16_t)guid16[4] | ((uint16_t)guid16[5] << 8);
    uint16_t d3 = (uint16_t)guid16[6] | ((uint16_t)guid16[7] << 8);
    snprintf(buf, buflen,
             "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
             d1, d2, d3,
             guid16[8],  guid16[9],
             guid16[10], guid16[11], guid16[12],
             guid16[13], guid16[14], guid16[15]);
}

/* ─────────────────────────────────────────────────────────────────
   hexダンプ（-v デバッグ用）
   xxd スタイル: offset  hex×16  ascii
   ───────────────────────────────────────────────────────────────── */
static void hexdump(const uint8_t *data, uint16_t len,
                    const char *label, uint8_t type)
{
    fprintf(stderr, "# hexdump [%s] type=0x%02X size=%u\n",
            label, type, len);

    uint16_t i;
    for (i = 0; i < len; i += 16) {
        /* オフセット */
        fprintf(stderr, "#   %04X  ", i);

        /* hex部 */
        uint16_t j;
        for (j = 0; j < 16; j++) {
            if (i + j < len)
                fprintf(stderr, "%02X ", data[i + j]);
            else
                fprintf(stderr, "   ");
            if (j == 7) fprintf(stderr, " ");   /* センター空白 */
        }

        /* ascii部 */
        fprintf(stderr, " |");
        for (j = 0; j < 16 && i + j < len; j++) {
            uint8_t c = data[i + j];
            fprintf(stderr, "%c", (c >= 0x20 && c < 0x7F) ? c : '.');
        }
        fprintf(stderr, "|\n");
    }
    fprintf(stderr, "#\n");
}

/*
 * 1つのShell Itemをデコードしてdstにラベルを書く。
 * 戻り値: 書いたバイト数 (0=デコード失敗)
 *
 * TODO v02: 各typeのデコードを実装していく
 *   - 0x1F: GUIDをパースして guid_to_label()
 *   - 0x2F: ドライブレター
 *   - 0x31/0x32: FAT timestamp + ファイル名（短名→Unicode）
 */
int decode_shell_item(const uint8_t *item, uint16_t item_size,
                              char *dst, size_t dst_len,
                              char *modified_out, size_t mod_len,
                              char *accessed_out, size_t ac_len,
                              char *created_out,  size_t cr_len,
                              char *mftref_out,   size_t mf_len)
{
    if (item_size < 3) return 0;

    uint8_t type = item[2];

    /* デフォルト N/A */
    snprintf(modified_out, mod_len, "N/A");
    snprintf(accessed_out, ac_len,  "N/A");
    snprintf(created_out,  cr_len,  "N/A");
    snprintf(mftref_out,   mf_len,  "N/A");

    /*
     * -v 指定時: 全Shell Itemを16進ダンプ（stderrへ）
     *   typeごとのオフセット確認・デバッグ用
     *   未対応type（0x35, 0x36等）の構造把握にも使う
     *
     * 出力フォーマット:
     *   # hexdump [shortname] type=0xXX size=N
     *   #   0000  XX XX XX XX ...  |ascii...|
     */
    if (g_verbose) {
        /* -t TYPE が指定されていればそのtypeのみダンプ */
        if (g_dump_type < 0 || g_dump_type == (int)type) {
            /* ラベル: 短名 or type番号 */
            const char *vname_hint = (const char *)(item + 0x0E);
            char label[32];
            if (type == SI_TYPE_FOLDER || type == SI_TYPE_FILE ||
                type == 0x35 || type == 0x36) {
                /* 0x0E以降にASCII短名がある可能性のあるtype */
                if (item_size > 0x0E && item[0x0E] >= 0x20 && item[0x0E] < 0x7F)
                    snprintf(label, sizeof(label), "%.20s", vname_hint);
                else
                    snprintf(label, sizeof(label), "type0x%02X", type);
            } else {
                snprintf(label, sizeof(label), "type0x%02X", type);
            }
            hexdump(item, item_size, label, type);
        }
    }

    switch (type) {

    /* ── 0x00: NULL終端マーカー ── */
    case 0x00:
        /* Shell Item List の終端。デコード対象外 → 呼び出し元でスキップ */
        return 0;

    /* ── 0x1F: GUID Item（My Computerなど） ── */
    case SI_TYPE_GUID: {
        if (item_size < 0x14) {
            snprintf(dst, dst_len, "[GUID: too short]");
            return (int)strlen(dst);
        }
        const char *label = guid_to_label(item + 4);
        if (label) {
            snprintf(dst, dst_len, "%s", label);
        } else {
            /* 未知GUIDは実際の値を出力 */
            guid_to_str(item + 4, dst, dst_len);
        }
        return (int)strlen(dst);
    }

    /* ── 0x2F: Drive Letter（C:\, D:\など） ── */
    case SI_TYPE_DRIVE: {
        /*
         * offset 0x02: type (0x2F)
         * offset 0x03: ドライブレター ASCII (例: 'D')
         * ※ item[3] が 0 の場合もあるので item[0x01] を参照するパーサもある
         *   実データで確認しながら調整する
         */
        char letter = (char)item[3];
        if (letter >= 'A' && letter <= 'Z')
            snprintf(dst, dst_len, "%c:\\", letter);
        else if (letter >= 'a' && letter <= 'z')
            snprintf(dst, dst_len, "%c:\\", letter - 0x20);
        else
            snprintf(dst, dst_len, "[Drive:?]");
        return (int)strlen(dst);
    }

    /* ── 0x31/0x32: File/Folder Entry (ASCII短名 + BEEF0004 Unicode長名) ── */
    case SI_TYPE_FOLDER:
    case SI_TYPE_FILE: {
        /*
         * 構造:
         *   0x00: size (uint16)
         *   0x02: type
         *   0x03: unknown
         *   0x04: file size (uint32)
         *   0x08: modified time (FATTime uint16)
         *   0x0A: modified date (FATDate uint16)
         *   0x0C: file attributes (uint16)
         *   0x0E: short name (ASCII NUL終端, 8.3形式)
         *   [短名NUL + 2バイトアライン後]: BEEF0004 Extension Block
         *     +0x00: cb (uint16)
         *     +0x02: ver (uint16)
         *     +0x04: sig = 0xBEEF0004
         *     +0x10: Unicode名への相対オフセット
         *     [ext_start + offset]: UTF-16LE Unicode長名 (U+0000終端)
         */
        if (item_size < 0x10) {
            snprintf(dst, dst_len, "[FileEntry: too short]");
            return (int)strlen(dst);
        }

        /* FATタイムスタンプ: item[0x08]=FATDate, item[0x0A]=FATTime
         * 実データ検証 (E:\Users\p252027\Desktop):
         *   [0x08]=0x5B9D → FATDate → 2025-12-29 ✓
         *   [0x0A]=0x2ECC → FATTime → 05:54:24 ✓
         *   RegRipper Modified=2025-12-29 05:54:24 と一致 */
        uint16_t fat_date = *(const uint16_t *)(item + 0x08);
        uint16_t fat_time = *(const uint16_t *)(item + 0x0A);
        fattime_to_str(fat_date, fat_time, modified_out, mod_len);

        /* 短名（ASCII, NUL終端）*/
        const char *shortname = (const char *)(item + 0x0E);
        size_t max_short = item_size - 0x0E;
        size_t slen = strnlen(shortname, max_short);

        /* 拡張ブロック開始オフセット (NUL込み + 2バイトアライン) */
        uint16_t ext_start = (uint16_t)(0x0E + slen + 1);
        if (ext_start & 1) ext_start++;  /* 奇数なら+1でアライン */

        /* BEEF0004 から作成日時・アクセス日時・MFT Ref を取得 */
        beef0004_info(item, item_size, ext_start,
                      created_out, cr_len,
                      accessed_out, ac_len,
                      mftref_out, mf_len);

        /* BEEF0004 から Unicode長名を取得（成功すればそちらを使用）*/
        if (beef0004_longname(item, item_size, ext_start, dst, dst_len) > 0)
            return (int)strlen(dst);

        /* fallback: ASCII短名 */
        snprintf(dst, dst_len, "%.*s", (int)slen, shortname);
        return (int)strlen(dst);
    }

    /* ── 0x35/0x36: Unicode File/Folder Entry ── */
    case 0x35:  /* Unicode フォルダ */
    case 0x36:  /* Unicode ファイル */
    {
        /*
         * type=0x31/0x32 と基本構造は同じだが、
         * 0x0E からの名前フィールドが UTF-16LE（U+0000終端）。
         *
         * 構造:
         *   0x00: size (uint16)
         *   0x02: type (0x35 or 0x36)
         *   0x03: unknown
         *   0x04: file size (uint32)
         *   0x08: modified time (FATTime uint16)
         *   0x0A: modified date (FATDate uint16)
         *   0x0C: file attributes (uint16)
         *   0x0E: UTF-16LE name (U+0000 終端)
         *   [NUL16 + アライン後]: BEEF0004 Extension Block（タイムスタンプ等）
         *
         * 実データ検証（UsrClass.DAT）:
         *   "共通": 71 51 1A 90 00 00 → U+5171='共' U+901A='通' ✓
         */
        if (item_size < 0x10) {
            snprintf(dst, dst_len, "[FileEntry: too short]");
            return (int)strlen(dst);
        }

        /* FATタイムスタンプ（0x31/0x32 と同じオフセット・同じ順序）
         * [0x08]=FATDate, [0x0A]=FATTime */
        uint16_t fat_date = *(const uint16_t *)(item + 0x08);
        uint16_t fat_time = *(const uint16_t *)(item + 0x0A);
        fattime_to_str(fat_date, fat_time, modified_out, mod_len);

        /*
         * UTF-16LE名: offset 0x0E から U+0000 終端まで。
         * まず item_size 内で U+0000 の位置を確定してから変換する。
         *
         * ただし BEEF0004 シグネチャ (0xBEEF0004) のバイト列 "04 00 EF BE" が
         * 名前フィールドに続いて現れる場合、"EF BE" (U+BEEF) は
         * 実際のファイル名ではなく拡張ブロックの開始を示す。
         * そこで "EF BE" が 2バイト単位で現れたらスキャンを打ち切る。
         * （U+BEEF はプライベート用途領域でファイル名には使われない）
         *
         * 実データ例（type=0x36 "ﾛﾜｰﾙﾏﾝｼｮﾝ和白）ご\?.zip"）:
         *   0x2A: 5C 00 = U+005C '\'  ← ファイル名中のバックスラッシュ
         *   0x2C: 08 00 = U+0008     ← 制御文字（文字化けの原因）
         *   0x2E: 04 00 EF BE        ← BEEF0004 シグネチャ開始 → ここで打ち切り
         */
        uint16_t ulen = 0;
        while ((uint32_t)0x0E + ulen + 2 <= item_size) {
            uint8_t lo = item[0x0E + ulen];
            uint8_t hi = item[0x0E + ulen + 1];
            /* U+0000 = 名前の終端 */
            if (lo == 0x00 && hi == 0x00) {
                ulen += 2; break;
            }
            /* U+BEEF = BEEF0004 シグネチャ (EF BE) → 名前の実質的な終端 */
            if (lo == 0xEF && hi == 0xBE) {
                break;
            }
            /*
             * 制御文字 (U+0001〜U+001F) はファイル名に出現しない。
             * BEEF0004 の cb/ver フィールド（小さな整数値）が
             * 名前フィールドに連続している場合に混入するため打ち切る。
             * 実データ例: 08 00 04 00 EF BE → cb=8, ver=4, sig...
             */
            if (hi == 0x00 && lo > 0x00 && lo < 0x20) {
                break;
            }
            ulen += 2;
        }
        /* 有効な名前がなければフォールバック */
        if (ulen < 2) {
            snprintf(dst, dst_len, "[0x35:no name]");
            return (int)strlen(dst);
        }
        /* U+0000 または U+BEEF の手前まで (= ulen-2 or ulen バイト) を変換 */
        {
            /* 末尾が U+0000 なら除く、U+BEEF で打ち切った場合はそのまま */
            size_t name_bytes = ulen;
            if (ulen >= 2 &&
                item[0x0E + ulen - 2] == 0x00 &&
                item[0x0E + ulen - 1] == 0x00)
                name_bytes = ulen - 2;  /* NUL を除く */
            if (name_bytes == 0 ||
                utf16le_to_utf8(item + 0x0E, name_bytes, dst, dst_len) == 0) {
                snprintf(dst, dst_len, "[0x35:no name]");
                return (int)strlen(dst);
            }
        }

        /*
         * BEEF0004 からアクセス日時を取得。
         * ulen 後の 2バイトアライン位置が ext_start。
         */
        {
            uint16_t ext35 = (uint16_t)(0x0E + ulen);
            if (ext35 & 1) ext35++;
            beef0004_info(item, item_size, ext35,
                          created_out, cr_len,
                          accessed_out, ac_len,
                          mftref_out, mf_len);
        }

        return (int)strlen(dst);
    }

    /* ── 0x01: Control Panel カテゴリ ── */
    case 0x01: {
        /*
         * size=14固定
         *   0x04: magic 0x39DE2184 (固定)
         *   0x08: uint32 category index
         *     0=All Items, 2=Appearance, 5=Hardware,
         *     6=Network, 7=Clock/Language, 8=Security
         * タイムスタンプなし
         */
        if (item_size >= 0x0C) {
            uint32_t cat = *(const uint32_t *)(item + 0x08);
            static const char *cat_names[] = {
                "Control Panel (All)",   /* 0 */
                "Control Panel",         /* 1 */
                "Appearance",            /* 2 */
                "Hardware",              /* 3 */
                "Control Panel",         /* 4 */
                "Hardware",              /* 5 */
                "Network",               /* 6 */
                "Clock/Language",        /* 7 */
                "Security",              /* 8 */
                "Control Panel",         /* 9 */
            };
            if (cat < 10)
                snprintf(dst, dst_len, "%s", cat_names[cat]);
            else
                snprintf(dst, dst_len, "Control Panel (cat=%u)", cat);
        } else {
            snprintf(dst, dst_len, "Control Panel");
        }
        return (int)strlen(dst);
    }

    /* ── 0x71: Control Panel 個別項目 (GUID) ── */
    case 0x71: {
        /*
         * size=32固定、flags=0x80
         *   0x04: 10バイト (全ゼロ)
         *   0x0E: GUID 16バイト
         * タイムスタンプなし
         *
         * 実データ確認済み GUID:
         *   7B81BE6A-CE2B-4676-A29E-EB907A5126C5 = Control Panel
         *   17CD9488-1228-4B2F-88CE-4298E93E0966 = Printers
         *   BB06C0E4-D293-4F75-8A90-CB05B6477EEE = This PC
         *   BB64F8A7-BEE7-4E1A-AB8D-7D8273F7FDB6 = Notification Area
         *   4026492F-2F69-46B8-B9BF-5654FC07E423 = BitLocker
         *   D20EA4E1-3957-11D2-A40B-0C5020524153 = Administrative Tools
         */
        if (item_size < 0x1E) {
            snprintf(dst, dst_len, "[CtrlPanel]");
            return (int)strlen(dst);
        }
        static const struct { uint8_t guid[16]; const char *name; } cp_table[] = {
            { {0x6A,0xBE,0x81,0x7B,0x2B,0xCE,0x76,0x46,0xA2,0x9E,0xEB,0x90,0x7A,0x51,0x26,0xC5}, "Control Panel" },
            { {0x88,0x94,0xCD,0x17,0x28,0x12,0x2F,0x4B,0x88,0xCE,0x42,0x98,0xE9,0x3E,0x09,0x66}, "Printers" },
            { {0xE4,0xC0,0x06,0xBB,0x93,0xD2,0x75,0x4F,0x8A,0x90,0xCB,0x05,0xB6,0x47,0x7E,0xEE}, "This PC" },
            { {0xA7,0xF8,0x64,0xBB,0xE7,0xBE,0x1A,0x4E,0xAB,0x8D,0x7D,0x82,0x73,0xF7,0xFD,0xB6}, "Notification Area" },
            { {0x2F,0x49,0x26,0x40,0x69,0x2F,0xB8,0x46,0xB9,0xBF,0x56,0x54,0xFC,0x07,0xE4,0x23}, "BitLocker" },
            { {0xE1,0xA4,0x0E,0xD2,0x57,0x39,0xD2,0x11,0xA4,0x0B,0x0C,0x50,0x20,0x52,0x41,0x53}, "Administrative Tools" },
            { {0xDB,0xF7,0xEE,0x36,0xAD,0x88,0x81,0x4E,0xAD,0x49,0x0E,0x31,0x3F,0x0C,0x35,0xF8}, "Sync Center" },
        };
        const char *cp_name = NULL;
        for (size_t ki = 0; ki < sizeof(cp_table)/sizeof(cp_table[0]); ki++) {
            if (memcmp(item + 0x0E, cp_table[ki].guid, 16) == 0) {
                cp_name = cp_table[ki].name;
                break;
            }
        }
        snprintf(dst, dst_len, "%s", cp_name ? cp_name : "Control Panel Item");
        return (int)strlen(dst);
    }


    case 0x2E: {
        /*
         * 実データ検証（UsrClass.DAT）より判明した3バリアント:
         *
         * [A] size=22, flags=0x80 — GUID のみ
         *   0x00: size (uint16)
         *   0x02: type (0x2E)
         *   0x03: flags = 0x80
         *   0x04: Known Folder GUID (16 bytes)
         *   → タイムスタンプなし
         *
         * [B] size=60, flags=0x80 — GUID + FILETIME ブロック
         *   0x04: Known Folder GUID (16 bytes)
         *   0x14: cb (uint16) = 0x26
         *   0x16: ver (uint16) = 0x0001
         *   0x20: FILETIME created (uint64)
         *   0x28: FILETIME accessed (uint64)  ← 調査の主目的
         *   0x30: FILETIME modified (uint64)
         *
         * [C] size≥200, flags=0x00 — MTP / ポータブルデバイス
         *   0x28: UTF-16LE デバイス名 (U+0000 終端)
         *   → タイムスタンプなし（複雑な構造につきデコードは名前のみ）
         */
        if (item_size < 0x14) {
            snprintf(dst, dst_len, "[0x2E: too short]");
            return (int)strlen(dst);
        }

        uint8_t flags2e = item[3];

        if (flags2e == 0x00 && item_size >= 0x30) {
            /* [C] MTP / ポータブルデバイス: offset 0x28 に UTF-16LE 名 */
            size_t max_dev = item_size - 0x28;
            if (0x28 < item_size &&
                utf16le_to_utf8(item + 0x28, max_dev, dst, dst_len) > 0)
                return (int)strlen(dst);
            snprintf(dst, dst_len, "[PortableDevice]");
            return (int)strlen(dst);
        }

        /* [A] / [B]: flags=0x80、GUID を既知フォルダ名に変換 */
        /*
         * Windows Known Folder GUID → ラベル (LE バイト順)
         * 実データ確認済み:
         *   B4BFCC3A-DB2C-424C-B029-7FE99A87C641 = Desktop ✓
         *   D3162B92-9365-467A-956B-92703ACA08AF = Recent    ✓
         *   24AD3AD4-A569-4530-98E1-AB02F9417AA8 = Saved Games ✓
         *   F86FA3AB-70D2-4FC7-9C99-FCBF05467F3A = Videos    ✓
         */
        static const struct { uint8_t guid[16]; const char *name; } kf_table[] = {
            /* B4BFCC3A-DB2C-424C-B029-7FE99A87C641 = Desktop */
            { {0x3A,0xCC,0xBF,0xB4,0x2C,0xDB,0x4C,0x42,0xB0,0x29,0x7F,0xE9,0x9A,0x87,0xC6,0x41}, "Desktop" },
            /* FDD39AD0-238F-46AF-ADB4-6C85480369C7 = Documents */
            { {0xD0,0x9A,0xD3,0xFD,0x8F,0x23,0xAF,0x46,0xAD,0xB4,0x6C,0x85,0x48,0x03,0x69,0xC7}, "Documents" },
            /* A8CDFF1C-4878-43BE-B5FD-F8091C1C60D0 = Documents (This PC) */
            { {0x1C,0xFF,0xCD,0xA8,0x78,0x48,0xBE,0x43,0xB5,0xFD,0xF8,0x09,0x1C,0x1C,0x60,0xD0}, "Documents" },
            /* 374DE290-123F-4565-9164-39C4925E467B = Downloads */
            { {0x90,0xE2,0x4D,0x37,0x3F,0x12,0x65,0x45,0x91,0x64,0x39,0xC4,0x92,0x5E,0x46,0x7B}, "Downloads" },
            /* 33E28130-4E1E-4676-835A-98395C3BC3BB = Pictures */
            { {0x30,0x81,0xE2,0x33,0x1E,0x4E,0x76,0x46,0x83,0x5A,0x98,0x39,0x5C,0x3B,0xC3,0xBB}, "Pictures" },
            /* 4BD8D571-6D19-48D3-BE97-422220080E43 = Music */
            { {0x71,0xD5,0xD8,0x4B,0x19,0x6D,0xD3,0x48,0xBE,0x97,0x42,0x22,0x20,0x08,0x0E,0x43}, "Music" },
            /* 18989B1D-99B5-4557-8406-AB142721021D = Videos */
            { {0x1D,0x9B,0x98,0x18,0xB5,0x99,0x57,0x45,0x84,0x06,0xAB,0x14,0x27,0x21,0x02,0x1D}, "Videos" },
            /* D3162B92-9365-467A-956B-92703ACA08AF = Recent */
            { {0x92,0x2B,0x16,0xD3,0x65,0x93,0x7A,0x46,0x95,0x6B,0x92,0x70,0x3A,0xCA,0x08,0xAF}, "Recent" },
            /* 24AD3AD4-A569-4530-98E1-AB02F9417AA8 = Saved Games */
            { {0xD4,0x3A,0xAD,0x24,0x69,0xA5,0x30,0x45,0x98,0xE1,0xAB,0x02,0xF9,0x41,0x7A,0xA8}, "Saved Games" },
            /* F86FA3AB-70D2-4FC7-9C99-FCBF05467F3A = Videos (alt) */
            { {0xAB,0xA3,0x6F,0xF8,0xD2,0x70,0xC7,0x4F,0x9C,0x99,0xFC,0xBF,0x05,0x46,0x7F,0x3A}, "Videos" },
            /* AB5FB87B-7CE2-4F83-915D-550846C9537B = Camera Roll */
            { {0x7B,0xFB,0x87,0xA5,0xE2,0xC2,0x83,0x4F,0x91,0x5D,0x55,0x08,0x46,0xC9,0x53,0x7B}, "Camera Roll" },
            /* B7BEDE81-DF94-4682-A7D8-57A52620B86F = Screenshots */
            { {0x81,0xDE,0xF4,0xB7,0x94,0xDF,0x82,0x46,0xA7,0xD8,0x57,0xA5,0x26,0x20,0xB8,0x6F}, "Screenshots" },
            /* AE50C081-EBD2-438A-8655-8A092E34987A = OneDrive */
            { {0x81,0xC0,0x50,0xAE,0xD2,0xEB,0x8A,0x43,0x86,0x55,0x8A,0x09,0x2E,0x34,0x98,0x7A}, "OneDrive" },
        };
        const char *kf_name = NULL;
        for (size_t ki = 0;
             ki < sizeof(kf_table)/sizeof(kf_table[0]); ki++) {
            if (memcmp(item + 0x04, kf_table[ki].guid, 16) == 0) {
                kf_name = kf_table[ki].name;
                break;
            }
        }
        if (kf_name)
            snprintf(dst, dst_len, "%s", kf_name);
        else
            snprintf(dst, dst_len, "KnownFolder");

        /* [B] FILETIME ブロック (size >= 0x38) */
        if (item_size >= 0x38) {
            uint64_t ft_ac = read_filetime(item + 0x28);
            uint64_t ft_mo = read_filetime(item + 0x30);
            if (ft_ac) filetime_to_str(ft_ac, accessed_out, ac_len);
            if (ft_mo) filetime_to_str(ft_mo, modified_out, mod_len);
        }

        return (int)strlen(dst);
    }


    case 0x74: {
        /*
         * 構造（実データ検証済み）:
         *   0x00: size (uint16)
         *   0x02: type (0x74)
         *   0x04: unknown (uint16)
         *   0x06: "CFSF" シグネチャ (4 bytes)
         *   0x0A: unknown (8 bytes)
         *   0x12: FATDate modified (uint16)  ← 0x31 とは date/time の順が逆
         *   0x14: FATTime modified (uint16)
         *   0x16: unknown (uint16)
         *   0x18: ASCII name (NUL終端)
         *   [name NUL + 2バイトアライン + 2バイト + 32バイト]: BEEF0004
         *
         * 実データ検証:
         *   AppData:     name="AppData"(7) → ext_start=0x18+8=0x20+2+32=0x42 → BEEF0004 sig ✓
         *   iCloudDrive: name="iCloudDrive"(11) → ext_start=0x20+2+32=0x44 → BEEF0004 sig ✓
         */
        if (item_size < 0x1A) {
            snprintf(dst, dst_len, "[0x74: too short]");
            return (int)strlen(dst);
        }

        /* シグネチャ確認: offset 0x06 = "CFSF" */
        if (memcmp(item + 0x06, "CFSF", 4) != 0) {
            snprintf(dst, dst_len, "[0x74: bad sig]");
            return (int)strlen(dst);
        }

        /* FATタイムスタンプ: 0x12=date, 0x14=time（0x31 とは逆順）*/
        uint16_t fat_date = *(const uint16_t *)(item + 0x12);
        uint16_t fat_time = *(const uint16_t *)(item + 0x14);
        fattime_to_str(fat_date, fat_time, modified_out, mod_len);

        /* ASCII name at 0x18 */
        const char *name74 = (const char *)(item + 0x18);
        size_t max74  = item_size - 0x18;
        size_t nlen74 = strnlen(name74, max74);

        /* BEEF0004 開始位置:
         *   0x18 + nlen74 + 1(NUL) → 2バイトアライン → +2 → +32
         *   実データ: AppData(7) → 0x18+8=0x20, +2+32=0x42 ✓
         */
        uint16_t ext74 = (uint16_t)(0x18 + nlen74 + 1);
        if (ext74 & 1) ext74++;   /* 2バイトアライン */
        ext74 += 2 + 32;          /* 固定オフセット */

        beef0004_info(item, item_size, ext74,
                      created_out, cr_len,
                      accessed_out, ac_len,
                      mftref_out, mf_len);

        snprintf(dst, dst_len, "%.*s", (int)nlen74, name74);
        return (int)strlen(dst);
    }

    /* ── 0xC3: Network Location (UNCパス) ──
     * ネットワーク共有への参照。UNCパスがASCII NUL終端文字列として
     * offset 0x05 から格納されている。
     *
     * 実データ例:
     *   1E 00 C3 00 00 5C 5C 31 37 32 2E 31 36 2E 32 38 2E 31
     *   5C 66 69 6C 65 73 65 72 76 65 72 00
     *   → "\\172.16.28.1\fileserver"
     *
     * サブフォルダのタイムスタンプは親ノードに BEEF0004 を持たないため
     * N/A となる。サブキー走査は継続する（item_name を返すことで保証）。
     */
    case 0xC3: {
        if (item_size < 6) {
            snprintf(dst, dst_len, "[Network]");
            return (int)strlen(dst);
        }
        /* offset 0x05 から ASCII UNC パス */
        const char *unc = (const char *)(item + 0x05);
        size_t unc_max = item_size - 0x05;
        size_t unc_len = strnlen(unc, unc_max);
        if (unc_len > 0) {
            snprintf(dst, dst_len, "%.*s", (int)unc_len, unc);
        } else {
            snprintf(dst, dst_len, "[Network]");
        }
        return (int)strlen(dst);
    }

    default:
        /* 未対応typeはHEXで出力してTODOマーク */
        snprintf(dst, dst_len, "[type=0x%02X TODO]", type);
        return (int)strlen(dst);
    }
}

/* ─────────────────────────────────────────────────────────────────
   CSV出力
   Timeline統合フォーマット:
   accessed_time,modified_time,source,artifact,decoded_path,bagmru_path
   ───────────────────────────────────────────────────────────────── */
void emit_csv(const char *mru_time,
                     const char *accessed_time,
                     const char *modified_time,
                     const char *created_time,
                     const char *mft_ref,
                     const char *source,
                     const char *decoded_path,
                     const char *bagmru_path)
{
    /* タイムスタンプ等は裸（他ツール出力と cat|sort しやすいように）。
     * decoded_path のみ空白・稀にカンマを含みうるので引用符で囲む。
     * 時刻は M,A,C 順（modified,accessed,created）＝mft_decode と同順。 */
    printf("%s,%s,%s,%s,%s,%s,ShellBag,\"%s\",%s\n",
           mru_time, modified_time, accessed_time, created_time, mft_ref,
           source, decoded_path, bagmru_path);
}
