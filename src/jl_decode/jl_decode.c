/*
 * jl_decode.c - Windows JumpList (AutomaticDestinations) forensic decoder
 *
 * 対象: %APPDATA%\Microsoft\Windows\Recent\AutomaticDestinations\
 *       *.automaticDestinations-ms
 *
 * 形式: OLE Compound File Binary (CFB) コンテナ
 *   - Stream "DestList" : アクセス履歴インデックス
 *   - Stream "1".."N"   : 各エントリのLNKファイル
 *
 * CFBパーサー + DestListパーサー + LNKパーサーを単一ファイルに収録。
 * LNK解析ロジックは lnk_decode.c と同一のものを内蔵している。外部ライブラリ非依存。
 *
 * Usage: jl_decode file.automaticDestinations-ms       # 詳細表示
 *        jl_decode -c file.automaticDestinations-ms    # CSV出力(ヘッダなし)
 *        jl_decode -ch file.automaticDestinations-ms   # CSV出力(ヘッダあり)
 *
 * Compile: gcc -Wall -Wextra -O2 -std=gnu11 -o jl_decode jl_decode.c
 *          (または make)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

/* ============================================================
 * 共通ユーティリティ
 * ============================================================ */

typedef struct { uint32_t low; uint32_t high; } FileTime;

static time_t filetime_to_timet(FileTime ft)
{
    uint64_t t = ((uint64_t)ft.high << 32) | ft.low;
    if (t == 0) return 0;
    t /= 10000000ULL;
    if (t < 11644473600ULL) return 0;
    t -= 11644473600ULL;
    /* 有効範囲: 1970-01-01 〜 2100-01-01 */
    if (t > 4102444800ULL) return 0;
    return (time_t)t;
}

static void format_time(time_t t, char *buf, size_t sz)
{
    if (t == 0) { snprintf(buf, sz, "N/A"); return; }
    struct tm *tm = gmtime(&t);
    strftime(buf, sz, "%Y-%m-%d %H:%M:%S UTC", tm);
}

static void format_time_iso(time_t t, char *buf, size_t sz)
{
    if (t == 0) { buf[0] = '\0'; return; }
    struct tm *tm = gmtime(&t);
    strftime(buf, sz, "%Y-%m-%dT%H:%M:%SZ", tm);
}

static void utf16le_to_utf8(const uint8_t *src, int count, char *dst, size_t dst_size)
{
    size_t i, j = 0;
    for (i = 0; i < (size_t)count && j < dst_size - 1; i++) {
        uint16_t wc = src[i*2] | (src[i*2+1] << 8);
        if (wc < 0x80) {
            dst[j++] = (char)wc;
        } else if (wc < 0x800) {
            if (j+2 >= dst_size) break;
            dst[j++] = (char)(0xC0 | (wc >> 6));
            dst[j++] = (char)(0x80 | (wc & 0x3F));
        } else {
            if (j+3 >= dst_size) break;
            dst[j++] = (char)(0xE0 | (wc >> 12));
            dst[j++] = (char)(0x80 | ((wc >> 6) & 0x3F));
            dst[j++] = (char)(0x80 | (wc & 0x3F));
        }
    }
    dst[j] = '\0';
}

/* ============================================================
 * OLE CFB (Compound File Binary) パーサー
 * 参考: [MS-CFB] v20211019
 * ============================================================ */

#define CFB_MAGIC           "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1"
#define CFB_FREESECT        0xFFFFFFFEUL
#define CFB_ENDOFCHAIN      0xFFFFFFFEUL
#define CFB_FATSECT         0xFFFFFFFDUL
#define CFB_DIFSECT         0xFFFFFFFCUL
#define CFB_NOSTREAM        0xFFFFFFFFUL
#define CFB_MAXREGSECT      0xFFFFFFFAUL

/* Directory Entry オブジェクトタイプ */
#define STGTY_EMPTY         0
#define STGTY_STORAGE       1
#define STGTY_STREAM        2
#define STGTY_ROOT          5

typedef struct {
    uint8_t  magic[8];          /* 0x00 */
    uint8_t  clsid[16];         /* 0x08 */
    uint16_t minor_version;     /* 0x18 */
    uint16_t major_version;     /* 0x1A: 3 or 4 */
    uint16_t byte_order;        /* 0x1C: 0xFFFE = little-endian */
    uint16_t sector_shift;      /* 0x1E: 9=512B, 12=4096B */
    uint16_t mini_sector_shift; /* 0x20: 6=64B */
    uint8_t  reserved[6];       /* 0x22 */
    uint32_t dir_sectors;       /* 0x28 */
    uint32_t fat_sectors;       /* 0x2C */
    uint32_t dir_start;         /* 0x30: 最初のDirectory Sector */
    uint32_t transaction_sig;   /* 0x34 */
    uint32_t mini_stream_cutoff;/* 0x38: 通常 0x1000 */
    uint32_t mini_fat_start;    /* 0x3C */
    uint32_t mini_fat_sectors;  /* 0x40 */
    uint32_t difat_start;       /* 0x44 */
    uint32_t difat_sectors;     /* 0x48 */
    uint32_t difat[109];        /* 0x4C: FATセクター番号一覧 */
} __attribute__((packed)) CfbHeader;

/* Directory Entry (128 bytes) */
typedef struct {
    uint16_t name[32];          /* 0x00: UTF-16LE, NULL終端 */
    uint16_t name_len;          /* 0x40: バイト長 */
    uint8_t  obj_type;          /* 0x42: STGTY_* */
    uint8_t  color_flag;        /* 0x43 */
    uint32_t left_sibling;      /* 0x44 */
    uint32_t right_sibling;     /* 0x48 */
    uint32_t child;             /* 0x4C */
    uint8_t  clsid[16];         /* 0x50 */
    uint32_t state_bits;        /* 0x60 */
    FileTime created;           /* 0x64 */
    FileTime modified;          /* 0x6C */
    uint32_t start_sect;        /* 0x74 */
    uint64_t size;              /* 0x78 */
} __attribute__((packed)) CfbDirEntry;

/* CFBコンテキスト */
typedef struct {
    uint8_t  *buf;          /* ファイル全体 */
    size_t    buf_size;
    uint32_t  sector_size;  /* 512 or 4096 */
    uint32_t  mini_sector_size; /* 64 */
    uint32_t  mini_cutoff;  /* 通常4096 */

    uint32_t *fat;          /* FATテーブル (セクター数分) */
    uint32_t  fat_count;    /* FATエントリ数 */

    uint32_t *mini_fat;     /* Mini FATテーブル */
    uint32_t  mini_fat_count;

    uint8_t  *mini_stream;  /* Mini Stream データ */
    size_t    mini_stream_size;

    CfbDirEntry *dir;       /* Directory Entries */
    uint32_t  dir_count;
} CfbCtx;

/* セクター番号→ファイルオフセット */
static size_t cfb_sect_offset(const CfbCtx *cfb, uint32_t sect)
{
    return (size_t)(sect + 1) * cfb->sector_size;
}

/* FATチェーンを辿ってストリームデータを取得 (通常ストリーム) */
static uint8_t *cfb_read_stream(const CfbCtx *cfb, uint32_t start, size_t size,
                                 size_t *out_size)
{
    uint8_t *data = (uint8_t *)malloc(size + 1);
    if (!data) return NULL;

    size_t pos = 0;
    uint32_t sect = start;
    while (sect <= CFB_MAXREGSECT && pos < size) {
        size_t off = cfb_sect_offset(cfb, sect);
        size_t copy = cfb->sector_size;
        if (pos + copy > size) copy = size - pos;
        if (off + copy > cfb->buf_size) {
            free(data); return NULL;
        }
        memcpy(data + pos, cfb->buf + off, copy);
        pos += copy;
        if (sect >= cfb->fat_count) { free(data); return NULL; }
        sect = cfb->fat[sect];
    }
    data[size] = 0;
    if (out_size) *out_size = pos;
    return data;
}

/* Mini FATチェーンを辿ってMini Streamデータを取得 */
static uint8_t *cfb_read_mini_stream(const CfbCtx *cfb, uint32_t start,
                                      size_t size, size_t *out_size)
{
    uint8_t *data = (uint8_t *)malloc(size + 1);
    if (!data) return NULL;

    size_t pos = 0;
    uint32_t sect = start;
    while (sect <= CFB_MAXREGSECT && pos < size) {
        size_t off = (size_t)sect * cfb->mini_sector_size;
        size_t copy = cfb->mini_sector_size;
        if (pos + copy > size) copy = size - pos;
        if (off + copy > cfb->mini_stream_size) { free(data); return NULL; }
        memcpy(data + pos, cfb->mini_stream + off, copy);
        pos += copy;
        if (sect >= cfb->mini_fat_count) { free(data); return NULL; }
        sect = cfb->mini_fat[sect];
    }
    data[size] = 0;
    if (out_size) *out_size = pos;
    return data;
}

/* CFBを初期化・解析 */
static int cfb_open(CfbCtx *cfb, uint8_t *buf, size_t buf_size)
{
    memset(cfb, 0, sizeof(CfbCtx));
    cfb->buf = buf;
    cfb->buf_size = buf_size;

    if (buf_size < sizeof(CfbHeader)) return -1;
    if (memcmp(buf, CFB_MAGIC, 8) != 0) return -1;

    CfbHeader *hdr = (CfbHeader *)buf;
    cfb->sector_size      = (uint32_t)1 << hdr->sector_shift;
    cfb->mini_sector_size = (uint32_t)1 << hdr->mini_sector_shift;
    cfb->mini_cutoff      = hdr->mini_stream_cutoff;

    /* ---- FATテーブル構築 ---- */
    /* DIFAT[0..108] から最初の109セクターのFAT位置を取得 */
    uint32_t total_sects = (uint32_t)((buf_size - cfb->sector_size) / cfb->sector_size);
    cfb->fat_count = total_sects;
    cfb->fat = (uint32_t *)malloc(total_sects * 4 + 4);
    if (!cfb->fat) return -1;
    memset(cfb->fat, 0xFF, total_sects * 4 + 4);

    uint32_t fat_entries_per_sect = cfb->sector_size / 4;

    /* DIFAT配列からFATセクターを処理 */
    for (int i = 0; i < 109 && hdr->difat[i] <= CFB_MAXREGSECT; i++) {
        uint32_t fat_sect = hdr->difat[i];
        size_t fat_off = cfb_sect_offset(cfb, fat_sect);
        if (fat_off + cfb->sector_size > buf_size) continue;
        for (uint32_t j = 0; j < fat_entries_per_sect; j++) {
            uint32_t entry;
            memcpy(&entry, buf + fat_off + j * 4, 4);
            uint32_t idx = i * fat_entries_per_sect + j;
            if (idx < total_sects) cfb->fat[idx] = entry;
        }
    }

    /* 追加のDIFATセクターがあれば処理 */
    uint32_t difat_sect = hdr->difat_start;
    while (difat_sect <= CFB_MAXREGSECT) {
        size_t off = cfb_sect_offset(cfb, difat_sect);
        if (off + cfb->sector_size > buf_size) break;
        /* 各DIFATセクターの最後の4バイトは次のDIFATセクター番号 */
        uint32_t entries = fat_entries_per_sect - 1;
        for (uint32_t j = 0; j < entries; j++) {
            uint32_t fat_sect;
            memcpy(&fat_sect, buf + off + j * 4, 4);
            if (fat_sect > CFB_MAXREGSECT) continue;
            size_t fat_off = cfb_sect_offset(cfb, fat_sect);
            if (fat_off + cfb->sector_size > buf_size) continue;
            for (uint32_t k = 0; k < fat_entries_per_sect; k++) {
                uint32_t entry;
                memcpy(&entry, buf + fat_off + k * 4, 4);
                uint32_t idx = (109 + j) * fat_entries_per_sect + k;
                if (idx < total_sects) cfb->fat[idx] = entry;
            }
        }
        memcpy(&difat_sect, buf + off + (fat_entries_per_sect - 1) * 4, 4);
    }

    /* ---- Directory Entries 読み込み ---- */
    /* dirセクターチェーンのセクター数を数える */
    uint32_t dir_sect_count = 0;
    {
        uint32_t s = hdr->dir_start;
        while (s <= CFB_MAXREGSECT && s < cfb->fat_count && dir_sect_count < 4096) {
            dir_sect_count++;
            s = cfb->fat[s];
        }
    }
    size_t dir_stream_size_est = (size_t)dir_sect_count * cfb->sector_size;
    size_t dir_stream_size = 0;
    uint8_t *dir_data = cfb_read_stream(cfb, hdr->dir_start,
                                         dir_stream_size_est, &dir_stream_size);
    if (!dir_data) return -1;

    cfb->dir_count = (uint32_t)(dir_stream_size / 128);
    cfb->dir = (CfbDirEntry *)malloc(cfb->dir_count * 128 + 128);
    if (!cfb->dir) { free(dir_data); return -1; }
    memcpy(cfb->dir, dir_data, cfb->dir_count * 128);
    free(dir_data);

    /* ---- Mini FAT 構築 ---- */
    if (hdr->mini_fat_start <= CFB_MAXREGSECT && hdr->mini_fat_sectors > 0) {
        size_t mini_fat_size = (size_t)hdr->mini_fat_sectors * cfb->sector_size;
        size_t mf_actual = 0;
        uint8_t *mf_data = cfb_read_stream(cfb, hdr->mini_fat_start,
                                            mini_fat_size, &mf_actual);
        if (mf_data) {
            cfb->mini_fat_count = (uint32_t)(mf_actual / 4);
            cfb->mini_fat = (uint32_t *)mf_data;
        }
    }

    /* ---- Mini Stream 取得 (Root Directory Entry のストリーム) ---- */
    if (cfb->dir_count > 0 && cfb->dir[0].start_sect <= CFB_MAXREGSECT) {
        size_t ms_size = (size_t)cfb->dir[0].size;
        size_t ms_actual = 0;
        cfb->mini_stream = cfb_read_stream(cfb, cfb->dir[0].start_sect,
                                            ms_size, &ms_actual);
        cfb->mini_stream_size = ms_actual;
    }

    return 0;
}

static void cfb_close(CfbCtx *cfb)
{
    free(cfb->fat);
    free(cfb->mini_fat);
    free(cfb->mini_stream);
    free(cfb->dir);
    memset(cfb, 0, sizeof(CfbCtx));
}

/* Directory EntryのUTF-16LE名をUTF-8に変換 */
static void cfb_dir_name(const CfbDirEntry *de, char *buf, size_t sz)
{
    int count = (de->name_len > 0 && de->name_len <= 64)
                ? (de->name_len / 2 - 1) : 0;
    if (count <= 0) { buf[0] = '\0'; return; }
    utf16le_to_utf8((const uint8_t *)de->name, count, buf, sz);
}

/* 名前でDirectoryエントリを検索 (大文字小文字無視) */
static int cfb_find_entry(const CfbCtx *cfb, const char *name)
{
    for (uint32_t i = 0; i < cfb->dir_count; i++) {
        if (cfb->dir[i].obj_type == STGTY_EMPTY) continue;
        char ename[64];
        cfb_dir_name(&cfb->dir[i], ename, sizeof(ename));
        if (strcasecmp(ename, name) == 0) return (int)i;
    }
    return -1;
}

/* Directoryエントリのストリームデータを取得 */
static uint8_t *cfb_get_stream(const CfbCtx *cfb, uint32_t idx, size_t *out_size)
{
    if (idx >= cfb->dir_count) return NULL;
    const CfbDirEntry *de = &cfb->dir[idx];
    if (de->obj_type != STGTY_STREAM) return NULL;

    size_t size = (size_t)de->size;
    if (size == 0) { *out_size = 0; return NULL; }

    if (size < cfb->mini_cutoff && cfb->mini_stream && cfb->mini_stream_size > 0) {
        return cfb_read_mini_stream(cfb, de->start_sect, size, out_size);
    } else {
        return cfb_read_stream(cfb, de->start_sect, size, out_size);
    }
}

/* ============================================================
 * LNK パーサー (lnk_decode.c と同一ロジックを内蔵)
 * ============================================================ */

#define LNK_HEADER_SIZE         0x4C
#define CLSID_SHELL_LINK        "\x01\x14\x02\x00\x00\x00\x00\x00\xC0\x00\x00\x00\x00\x00\x00\x46"

#define LF_HAS_LINK_TARGET_ID   (1 << 0)
#define LF_HAS_LINK_INFO        (1 << 1)
#define LF_HAS_NAME             (1 << 2)
#define LF_HAS_RELATIVE_PATH    (1 << 3)
#define LF_HAS_WORKING_DIR      (1 << 4)
#define LF_HAS_ARGUMENTS        (1 << 5)
#define LF_HAS_ICON_LOCATION    (1 << 6)
#define LF_IS_UNICODE           (1 << 7)

#define FA_READONLY     (1<<0)
#define FA_HIDDEN       (1<<1)
#define FA_SYSTEM       (1<<2)
#define FA_DIRECTORY    (1<<4)
#define FA_ARCHIVE      (1<<5)

#define LIF_VOLUME_ID_AND_LOCAL_BASE  (1 << 0)
#define LIF_COMMON_NET_REL_LINK       (1 << 1)

#define DRIVE_UNKNOWN       0
#define DRIVE_NO_ROOT_DIR   1
#define DRIVE_REMOVABLE     2
#define DRIVE_FIXED         3
#define DRIVE_REMOTE        4
#define DRIVE_CDROM         5
#define DRIVE_RAMDISK       6

typedef struct {
    uint32_t  header_size;
    uint8_t   link_clsid[16];
    uint32_t  link_flags;
    uint32_t  file_attributes;
    FileTime  creation_time;
    FileTime  access_time;
    FileTime  write_time;
    uint32_t  file_size;
    uint32_t  icon_index;
    uint32_t  show_command;
    uint16_t  hot_key;
    uint16_t  reserved1;
    uint32_t  reserved2;
    uint32_t  reserved3;
} __attribute__((packed)) ShellLinkHeader;

typedef struct {
    uint32_t  size;
    uint32_t  drive_type;
    uint32_t  drive_serial;
    uint32_t  volume_label_offset;
} __attribute__((packed)) VolumeID;

typedef struct {
    uint32_t  size;
    uint32_t  header_size;
    uint32_t  flags;
    uint32_t  volume_id_offset;
    uint32_t  local_base_path_offset;
    uint32_t  common_net_rel_link_offset;
    uint32_t  common_path_suffix_offset;
    uint32_t  local_base_path_offset_unicode;
    uint32_t  common_path_suffix_offset_unicode;
} __attribute__((packed)) LinkInfoHeader;

typedef struct {
    char *name;
    char *relative_path;
    char *working_dir;
    char *arguments;
    char *icon_location;
} StringData;

typedef struct {
    uint32_t  drive_type;
    uint32_t  drive_serial;
    char      volume_label[256];
} VolumeInfo;

typedef struct {
    char      net_name[512];
    char      device_name[256];
    uint32_t  net_type;
} NetworkInfo;

typedef struct {
    ShellLinkHeader header;
    int       has_id_list;
    int       has_link_info;
    int       has_local_path;
    char      local_base_path[1024];
    char      common_path_suffix[512];
    VolumeInfo volume_info;
    int       has_net_path;
    NetworkInfo net_info;
    StringData strings;
    char      target_path[2048];
} LnkFile;

static const char *drive_type_str(uint32_t dt)
{
    switch (dt) {
        case DRIVE_UNKNOWN:     return "Unknown";
        case DRIVE_NO_ROOT_DIR: return "No Root Dir";
        case DRIVE_REMOVABLE:   return "Removable";
        case DRIVE_FIXED:       return "Fixed";
        case DRIVE_REMOTE:      return "Remote";
        case DRIVE_CDROM:       return "CD-ROM";
        case DRIVE_RAMDISK:     return "RAM Disk";
        default:                return "Unknown";
    }
}

static char *lnk_read_string(const uint8_t *data, size_t offset,
                              size_t total, int is_unicode, size_t *consumed)
{
    if (offset + 2 > total) { *consumed = 0; return NULL; }
    uint16_t count;
    memcpy(&count, data + offset, 2);
    size_t byte_len = is_unicode ? (size_t)count * 2 : (size_t)count;
    if (offset + 2 + byte_len > total) { *consumed = 2 + byte_len; return NULL; }
    char *str = (char *)malloc(count * 4 + 1);
    if (!str) { *consumed = 2 + byte_len; return NULL; }
    if (is_unicode) {
        utf16le_to_utf8(data + offset + 2, count, str, count * 4 + 1);
    } else {
        memcpy(str, data + offset + 2, count);
        str[count] = '\0';
    }
    *consumed = 2 + byte_len;
    return str;
}

/* LNKをメモリバッファから解析 */
static int lnk_parse_buf(const uint8_t *buf, size_t fsize, LnkFile *lnk)
{
    memset(lnk, 0, sizeof(LnkFile));
    if (fsize < LNK_HEADER_SIZE) return -1;

    memcpy(&lnk->header, buf, sizeof(ShellLinkHeader));
    if (lnk->header.header_size != LNK_HEADER_SIZE) return -1;

    size_t offset = LNK_HEADER_SIZE;

    /* LinkTargetIDList */
    if (lnk->header.link_flags & LF_HAS_LINK_TARGET_ID) {
        if (offset + 2 > fsize) goto assemble;
        uint16_t idlist_size;
        memcpy(&idlist_size, buf + offset, 2);
        lnk->has_id_list = 1;
        offset += 2 + idlist_size;
    }

    /* LinkInfo */
    if (lnk->header.link_flags & LF_HAS_LINK_INFO) {
        if (offset + sizeof(LinkInfoHeader) > fsize) goto assemble;
        LinkInfoHeader li;
        memcpy(&li, buf + offset, sizeof(LinkInfoHeader));
        lnk->has_link_info = 1;
        size_t li_base = offset;

        if (li.flags & LIF_VOLUME_ID_AND_LOCAL_BASE) {
            lnk->has_local_path = 1;

            /* VolumeID */
            size_t vid_off = li_base + li.volume_id_offset;
            if (vid_off + sizeof(VolumeID) <= fsize) {
                VolumeID vid;
                memcpy(&vid, buf + vid_off, sizeof(VolumeID));
                lnk->volume_info.drive_type   = vid.drive_type;
                lnk->volume_info.drive_serial = vid.drive_serial;
                size_t label_off = vid_off + vid.volume_label_offset;
                if (label_off < fsize) {
                    size_t avail = fsize - label_off;
                    size_t len = strnlen((char *)(buf + label_off),
                                        sizeof(lnk->volume_info.volume_label) - 1);
                    if (len > avail) len = avail;
                    memcpy(lnk->volume_info.volume_label, buf + label_off, len);
                    lnk->volume_info.volume_label[len] = '\0';
                }
                /* VolumeLabel Unicode */
                if (vid.volume_label_offset == 0x14 && vid_off + 0x18 <= fsize) {
                    uint32_t lu_rel;
                    memcpy(&lu_rel, buf + vid_off + 0x14, 4);
                    size_t lu_off = vid_off + lu_rel;
                    if (lu_off < fsize) {
                        size_t avail = fsize - lu_off;
                        size_t wlen = 0;
                        while (wlen*2+1 < avail &&
                               (buf[lu_off+wlen*2] || buf[lu_off+wlen*2+1]))
                            wlen++;
                        if (wlen > 0)
                            utf16le_to_utf8(buf + lu_off, (int)wlen,
                                            lnk->volume_info.volume_label,
                                            sizeof(lnk->volume_info.volume_label));
                    }
                }
            }

            /* LocalBasePath (ANSI) */
            size_t lbp_off = li_base + li.local_base_path_offset;
            if (lbp_off < fsize) {
                size_t avail = fsize - lbp_off;
                size_t len = strnlen((char *)(buf + lbp_off),
                                     sizeof(lnk->local_base_path) - 1);
                if (len > avail) len = avail;
                memcpy(lnk->local_base_path, buf + lbp_off, len);
                lnk->local_base_path[len] = '\0';
            }
            /* LocalBasePath Unicode */
            if (li.header_size >= 0x24 && li.local_base_path_offset_unicode != 0) {
                size_t lbpu_off = li_base + li.local_base_path_offset_unicode;
                if (lbpu_off < fsize) {
                    size_t avail = fsize - lbpu_off;
                    size_t wlen = 0;
                    while (wlen*2+1 < avail &&
                           (buf[lbpu_off+wlen*2] || buf[lbpu_off+wlen*2+1]))
                        wlen++;
                    if (wlen > 0)
                        utf16le_to_utf8(buf + lbpu_off, (int)wlen,
                                        lnk->local_base_path,
                                        sizeof(lnk->local_base_path));
                }
            }
        }

        /* CommonPathSuffix (ANSI) */
        size_t cps_off = li_base + li.common_path_suffix_offset;
        if (cps_off < fsize) {
            size_t avail = fsize - cps_off;
            size_t len = strnlen((char *)(buf + cps_off),
                                 sizeof(lnk->common_path_suffix) - 1);
            if (len > avail) len = avail;
            memcpy(lnk->common_path_suffix, buf + cps_off, len);
            lnk->common_path_suffix[len] = '\0';
        }
        /* CommonPathSuffix Unicode */
        if (li.header_size >= 0x24 && li.common_path_suffix_offset_unicode != 0) {
            size_t cpsu_off = li_base + li.common_path_suffix_offset_unicode;
            if (cpsu_off < fsize) {
                size_t avail = fsize - cpsu_off;
                size_t wlen = 0;
                while (wlen*2+1 < avail &&
                       (buf[cpsu_off+wlen*2] || buf[cpsu_off+wlen*2+1]))
                    wlen++;
                if (wlen > 0)
                    utf16le_to_utf8(buf + cpsu_off, (int)wlen,
                                    lnk->common_path_suffix,
                                    sizeof(lnk->common_path_suffix));
            }
        }

        /* CommonNetworkRelativeLink */
        if (li.flags & LIF_COMMON_NET_REL_LINK) {
            lnk->has_net_path = 1;
            size_t cnrl_off = li_base + li.common_net_rel_link_offset;
            if (cnrl_off + 20 <= fsize) {
                uint32_t net_name_off, dev_name_off, net_type;
                memcpy(&net_name_off, buf + cnrl_off + 8,  4);
                memcpy(&dev_name_off, buf + cnrl_off + 12, 4);
                memcpy(&net_type,     buf + cnrl_off + 16, 4);
                lnk->net_info.net_type = net_type;
                size_t nn_off = cnrl_off + net_name_off;
                if (nn_off < fsize) {
                    size_t len = strnlen((char *)(buf + nn_off),
                                        sizeof(lnk->net_info.net_name) - 1);
                    memcpy(lnk->net_info.net_name, buf + nn_off, len);
                    lnk->net_info.net_name[len] = '\0';
                }
            }
        }

        offset += li.size;
    }

    /* StringData */
    {
        int is_unicode = (lnk->header.link_flags & LF_IS_UNICODE) ? 1 : 0;
        size_t consumed;
        if (lnk->header.link_flags & LF_HAS_NAME) {
            lnk->strings.name = lnk_read_string(buf, offset, fsize,
                                                  is_unicode, &consumed);
            offset += consumed;
        }
        if (lnk->header.link_flags & LF_HAS_RELATIVE_PATH) {
            lnk->strings.relative_path = lnk_read_string(buf, offset, fsize,
                                                           is_unicode, &consumed);
            offset += consumed;
        }
        if (lnk->header.link_flags & LF_HAS_WORKING_DIR) {
            lnk->strings.working_dir = lnk_read_string(buf, offset, fsize,
                                                         is_unicode, &consumed);
            offset += consumed;
        }
        if (lnk->header.link_flags & LF_HAS_ARGUMENTS) {
            lnk->strings.arguments = lnk_read_string(buf, offset, fsize,
                                                       is_unicode, &consumed);
            /* offset += consumed; */
        }
    }

assemble:
    /* TargetPath 組み立て: WorkingDir + RelativePath filename を優先 */
    if (lnk->strings.working_dir && lnk->strings.relative_path) {
        const char *rel = lnk->strings.relative_path;
        const char *last_sep = NULL, *p = rel;
        while (*p) { if (*p == '\\') last_sep = p; p++; }
        const char *fname = last_sep ? last_sep + 1 : rel;
        if (*fname) {
            snprintf(lnk->target_path, sizeof(lnk->target_path),
                     "%s\\%s", lnk->strings.working_dir, fname);
            return 0;
        }
    }
    if (lnk->has_local_path && lnk->local_base_path[0]) {
        strncpy(lnk->target_path, lnk->local_base_path,
                sizeof(lnk->target_path) - 1);
        if (lnk->common_path_suffix[0])
            strncat(lnk->target_path, lnk->common_path_suffix,
                    sizeof(lnk->target_path) - strlen(lnk->target_path) - 1);
    } else if (lnk->has_net_path) {
        snprintf(lnk->target_path, sizeof(lnk->target_path),
                 "%s\\%s", lnk->net_info.net_name, lnk->common_path_suffix);
    } else if (lnk->strings.relative_path) {
        strncpy(lnk->target_path, lnk->strings.relative_path,
                sizeof(lnk->target_path) - 1);
    }
    return 0;
}

static void lnk_free(LnkFile *lnk)
{
    free(lnk->strings.name);
    free(lnk->strings.relative_path);
    free(lnk->strings.working_dir);
    free(lnk->strings.arguments);
    free(lnk->strings.icon_location);
    memset(lnk, 0, sizeof(LnkFile));
}

/* ============================================================
 * DestList パーサー
 * 参考: https://github.com/libyal/libfwsi / forensic community docs
 * ============================================================ */

/* DestList Header */
typedef struct {
    uint32_t version;           /* 0x00: 1, 3, or 4 */
    uint32_t entry_count;       /* 0x04: 全エントリ数 */
    uint32_t pinned_count;      /* 0x08 */
    uint32_t unknown0;          /* 0x0C */
    uint32_t last_entry_id;     /* 0x10 */
    uint32_t unknown1;          /* 0x14 */
    uint32_t unknown2;          /* 0x18 */
    uint32_t unknown3;          /* 0x1C */
} __attribute__((packed)) DestListHeader;

/* DestList Entry固定部 (Version 3/4: 0x264 bytes固定部 + 可変長Path) */
typedef struct {
    uint64_t  checksum;         /* 0x00: Stream名 (FNVハッシュの16進) */
    uint8_t   unknown0[8];      /* 0x08 */
    uint8_t   unknown1[4];      /* 0x10 */
    uint8_t   netbios_name[16]; /* 0x14: NetBIOS machine name (ANSI) */
    uint32_t  entry_id;         /* 0x24 */
    uint8_t   unknown2[8];      /* 0x28 */
    uint32_t  birth_drive_type; /* 0x30 */
    uint32_t  birth_drive_serial;/* 0x34 */
    uint8_t   birth_path[520];  /* 0x38: ターゲットパス(UTF-16LE, 260文字) */
    uint32_t  access_count;     /* 0x240 */
    uint8_t   unknown3[16];     /* 0x244 */
    FileTime  last_modified;    /* 0x254: 最終アクセス時刻 */
    uint32_t  pin_status;       /* 0x25C: 0xFFFFFFFF=unpinned */
    uint16_t  unknown4;         /* 0x260 (V3/4のみ) */
    uint16_t  path_size;        /* 0x262: 以降のUTF-16LE文字列の文字数 */
    /* path_size * 2 バイトのUTF-16LE文字列が続く */
} __attribute__((packed)) DestListEntryFixed;

/* Version 1 (Windows 7) の固定部は短い */
typedef struct {
    uint64_t  checksum;
    uint8_t   unknown0[8];
    uint8_t   unknown1[4];
    uint8_t   netbios_name[16];
    uint32_t  entry_id;
    uint8_t   unknown2[8];
    uint32_t  birth_drive_type;
    uint32_t  birth_drive_serial;
    uint8_t   birth_path[520];
    uint32_t  access_count;
    uint8_t   unknown3[16];
    FileTime  last_modified;
    uint32_t  pin_status;
    uint16_t  path_size;       /* Version 1はここで終わり (unknown4なし) */
} __attribute__((packed)) DestListEntryV1Fixed;

/*
 * Version 6 (Windows 10 20H2以降) の固定部: 0xEA bytes
 * Stream名は entry_id の10進数文字列 ("1","2",...)
 *
 * 0x00: checksum (8)
 * 0x08: unknown (0x40 bytes = 64 bytes)
 * 0x48: NetBIOS name (ANSI 16 bytes)
 * 0x58: entry_id (4)  → Stream名
 * 0x5C: unknown (4)
 * 0x60: unknown (4)  ← float様の値。FILETIMEではない
 * 0x64: last_modified FILETIME (8)  ← V6の最終アクセス時刻(実データで確認)
 * 0x6C: unknown (4)  ← 順序カウンタ的な値
 * 0x70: unknown (4)
 * 0x74: access_count (4)
 * 0x78: unknown (8)
 * 0x80: path_size (2) = UTF-16LE文字数
 * 0x82: path (path_size * 2 bytes)
 * trailing: (0xEA - 0x82 - path_size*2) bytes
 */
#define DESTLIST_V6_ENTRY_SIZE  0xEA
#define DESTLIST_V6_FIXED       0x82

/* 解析済みDestListエントリ */
typedef struct {
    uint64_t  checksum;
    char      netbios_name[17];
    uint32_t  entry_id;
    uint32_t  birth_drive_type;
    uint32_t  birth_drive_serial;
    char      birth_path[1024];   /* UTF-16LE→UTF-8変換済み */
    uint32_t  access_count;
    time_t    last_modified;
    uint32_t  pin_status;
    char      path[1024];         /* 末尾の可変長パス (UTF-16LE→UTF-8) */
    char      stream_name[32];    /* checksumから導出されるStream名 */
} DestListEntry;

/* DestList全体 */
typedef struct {
    uint32_t      version;
    uint32_t      entry_count;
    DestListEntry *entries;
    uint32_t      parsed_count;
} DestList;

static int destlist_parse(const uint8_t *data, size_t size, DestList *dl)
{
    memset(dl, 0, sizeof(DestList));
    if (size < sizeof(DestListHeader)) return -1;

    DestListHeader hdr;
    memcpy(&hdr, data, sizeof(DestListHeader));
    dl->version     = hdr.version;
    dl->entry_count = hdr.entry_count;

    if (hdr.entry_count == 0) return 0;
    dl->entries = (DestListEntry *)calloc(hdr.entry_count + 1,
                                          sizeof(DestListEntry));
    if (!dl->entries) return -1;

    int is_v6 = (hdr.version >= 6);
    int is_v1 = (hdr.version == 1);

    size_t offset = sizeof(DestListHeader);
    uint32_t parsed = 0;

    while (offset < size && parsed < hdr.entry_count) {
        DestListEntry *e = &dl->entries[parsed];

        if (is_v6) {
            /* ---- Version 6: 可変長エントリ ----
             * 固定ヘッダ 0x82 bytes + path(path_size*2) + 末尾4バイト。
             * 旧実装は「固定0xEA」と誤認していた(0xEA = 0x82 + 50文字*2 + 4 に
             * 偶然一致するだけ)。パスが長い/短いエントリでストライドがずれ、
             * 2つ目以降を取りこぼしていた。 */
            if (offset + DESTLIST_V6_FIXED > size) break;

            memcpy(&e->checksum, data + offset + 0x00, 8);

            /* NetBIOS name @ 0x48 */
            memcpy(e->netbios_name, data + offset + 0x48, 16);
            e->netbios_name[16] = '\0';
            /* NULL以降を消す */
            for (int k = 0; k < 16; k++) {
                if ((unsigned char)e->netbios_name[k] == 0) {
                    e->netbios_name[k] = '\0'; break;
                }
            }

            /* entry_id @ 0x58 → Stream名 ("1","2",...) */
            memcpy(&e->entry_id, data + offset + 0x58, 4);
            snprintf(e->stream_name, sizeof(e->stream_name),
                     "%u", e->entry_id);

            /* last_modified FILETIME @ 0x64 (0x60はFILETIMEではない) */
            {
                FileTime ft;
                memcpy(&ft, data + offset + 0x64, 8);
                e->last_modified = filetime_to_timet(ft);
            }

            /* access_count @ 0x74 */
            memcpy(&e->access_count, data + offset + 0x74, 4);

            /* pin_status: V6ではpin情報なし、0にしておく */
            e->pin_status = 0xFFFFFFFF;  /* unpinned扱い */

            /* path @ 0x82 (path_size @ 0x80) */
            uint16_t path_size = 0;
            memcpy(&path_size, data + offset + 0x80, 2);
            if (path_size > 0 &&
                offset + DESTLIST_V6_FIXED + (size_t)path_size * 2 <= size) {
                utf16le_to_utf8(data + offset + DESTLIST_V6_FIXED,
                                path_size, e->path, sizeof(e->path));
            }

            /* 可変長で前進: 0x82(固定) + path_size*2 + 末尾4バイト */
            offset += DESTLIST_V6_FIXED + (size_t)path_size * 2 + 4;

        } else {
            /* ---- Version 1 / 3 / 4 ---- */
            size_t fixed_size = is_v1 ? sizeof(DestListEntryV1Fixed)
                                      : sizeof(DestListEntryFixed);
            if (offset + fixed_size > size) break;

            memcpy(&e->checksum, data + offset, 8);
            /* Stream名: checksumの16進文字列 */
            snprintf(e->stream_name, sizeof(e->stream_name),
                     "%llx", (unsigned long long)e->checksum);

            /* NetBIOS name @ 0x14 */
            memcpy(e->netbios_name, data + offset + 0x14, 16);
            e->netbios_name[16] = '\0';

            memcpy(&e->entry_id,          data + offset + 0x24, 4);
            memcpy(&e->birth_drive_type,  data + offset + 0x30, 4);
            memcpy(&e->birth_drive_serial,data + offset + 0x34, 4);

            /* birth_path (UTF-16LE, 260文字) */
            {
                const uint8_t *bp = data + offset + 0x38;
                size_t wlen = 0;
                while (wlen < 260 && (bp[wlen*2] || bp[wlen*2+1])) wlen++;
                if (wlen > 0)
                    utf16le_to_utf8(bp, (int)wlen,
                                    e->birth_path, sizeof(e->birth_path));
            }

            memcpy(&e->access_count, data + offset + 0x240, 4);

            {
                FileTime ft;
                memcpy(&ft, data + offset + 0x254, 8);
                e->last_modified = filetime_to_timet(ft);
            }

            memcpy(&e->pin_status, data + offset + 0x25C, 4);

            /* path_size と可変長パス */
            uint16_t path_size;
            size_t path_size_offset = is_v1 ? (offset + 0x260)
                                            : (offset + 0x262);
            if (path_size_offset + 2 > size) break;
            memcpy(&path_size, data + path_size_offset, 2);

            size_t var_offset = path_size_offset + 2;
            if (path_size > 0 && var_offset + (size_t)path_size * 2 <= size) {
                utf16le_to_utf8(data + var_offset, path_size,
                                e->path, sizeof(e->path));
            }

            offset = var_offset + (size_t)path_size * 2;
        }

        parsed++;
    }

    dl->parsed_count = parsed;
    return 0;
}

static void destlist_free(DestList *dl)
{
    free(dl->entries);
    memset(dl, 0, sizeof(DestList));
}

/* ============================================================
 * JumpList 全体構造
 * ============================================================ */

typedef struct {
    char          appid[64];        /* ファイル名から取得 */
    DestList      destlist;
    /* 各エントリに対応するLNKファイルは解析時に動的取得 */
} JumpList;

/* ============================================================
 * 出力関数 (詳細モード)
 * ============================================================ */

/* エントリの「本当のパス」を選ぶ。
 * DestListのpathはUTF-16LE由来で日本語も正しく出る。ドライブ文字(X:)やUNC(\\)で
 * 始まる実パスはこれを優先する ―― 埋め込みLNKのLocalBasePathはShift-JIS(ANSI)で
 * 格納され、WorkingDir/RelativePathを欠くと日本語が文字化けするため。
 * knownfolder:{GUID} やプロトコル(ms-...)のときは、LNK側が解決済みの実パスを
 * 持つのでそちらを採る。 */
static const char *jl_best_path(const DestListEntry *e, const LnkFile *lnk)
{
    int dest_is_fs = (e->path[0] && e->path[1] == ':') ||
                     (e->path[0] == '\\' && e->path[1] == '\\');
    if (dest_is_fs)        return e->path;
    if (lnk->target_path[0]) return lnk->target_path;
    if (e->path[0])        return e->path;
    return "";
}

/* 既知 AppID → アプリ名の小さな組み込みリスト(参考表示用)。
 * AppID はアプリのパス/AUMID の CRC-64 で、逆引きには表が要る(自作 jl_appid で計算・検証できる)。
 * ファイル名は先頭0が省かれるため15桁になることがある。大小は無視して照合。 */
struct appid_name { const char *id; const char *name; };
static const struct appid_name APPID_NAMES[] = {
    { "a61657a5e5dfbdc",  "Notepad, Windows 11"    },
    { "9b9cdc69c1c24e2b", "Notepad, x64"           },
    { "918e0ecb43d17e23", "Notepad, x86"           },
    { "a52b0784bd667468", "Photos"                 },
    { "ccba5a5986c77e43", "Microsoft Edge"         },
    { "f01b4d95cf55d32a", "Explorer, folders"      },
    { "1b4dd67f29cb1962", "explorer.exe"           },
    { "5f7b5f1e01b83767", "Explorer, files"        },
    { "1c7a9be1b15a03ba", "Snipping Tool"          },
    { "fb3b0dbfee58fac8", "Microsoft Word"         },
    { "b8ab77100df80ab2", "Microsoft Excel"        },
    { "d00655d2aa12ff6d", "Microsoft PowerPoint"   },
    { "d67eec451f4b0a17", "Microsoft Teams"        },
    { "1bc392b8e104a00e", "Remote Desktop"         },
    { "de48a32edcbe79e4", "Acrobat Reader DC"      },
    { NULL, NULL }
};
static const char *appid_name_lookup(const char *id)
{
    for (const struct appid_name *a = APPID_NAMES; a->id; a++)
        if (strcasecmp(a->id, id) == 0) return a->name;
    return NULL;
}

static void print_detail(const JumpList *jl, const CfbCtx *cfb,
                          const char *filename)
{
    printf("==========================================================\n");
    printf("  JumpList File : %s\n", filename);
    const char *app = appid_name_lookup(jl->appid);
    if (app) printf("  AppID         : %s (%s)\n", jl->appid, app);
    else     printf("  AppID         : %s\n", jl->appid);
    printf("  DestList Ver  : %u\n", jl->destlist.version);
    printf("  Entry Count   : %u (parsed: %u)\n",
           jl->destlist.entry_count, jl->destlist.parsed_count);
    printf("==========================================================\n\n");

    for (uint32_t i = 0; i < jl->destlist.parsed_count; i++) {
        const DestListEntry *e = &jl->destlist.entries[i];

        char t_mod[64];
        format_time(e->last_modified, t_mod, sizeof(t_mod));

        printf("[Entry %u]\n", i + 1);
        printf("  Stream Name   : %s\n", e->stream_name);
        printf("  Access Count  : %u\n", e->access_count);
        printf("  Last Modified : %s\n", t_mod);
        printf("  Pin Status    : %s\n",
               e->pin_status == 0xFFFFFFFF ? "Unpinned" : "Pinned");
        printf("  NetBIOS Name  : %s\n",
               e->netbios_name[0] ? e->netbios_name : "N/A");
        if (e->path[0])
            printf("  Path (DestList): %s\n", e->path);

        /* 対応するLNKストリームを取得して解析 */
        int si = cfb_find_entry(cfb, e->stream_name);
        if (si >= 0) {
            size_t lnk_size = 0;
            uint8_t *lnk_data = cfb_get_stream(cfb, (uint32_t)si, &lnk_size);
            if (lnk_data) {
                LnkFile lnk;
                if (lnk_parse_buf(lnk_data, lnk_size, &lnk) == 0) {
                    printf("  [LNK Info]\n");
                    printf("    Target Path   : %s\n",
                           jl_best_path(e, &lnk)[0] ? jl_best_path(e, &lnk) : "N/A");
                    printf("    Drive Type    : %s\n",
                           drive_type_str(lnk.volume_info.drive_type));
                    printf("    Drive Serial  : %08X\n",
                           lnk.volume_info.drive_serial);
                    if (lnk.volume_info.volume_label[0])
                        printf("    Volume Label  : %s\n",
                               lnk.volume_info.volume_label);
                    if (lnk.strings.working_dir)
                        printf("    Working Dir   : %s\n",
                               lnk.strings.working_dir);
                    char tc[64], ta[64], tw[64];
                    format_time(filetime_to_timet(lnk.header.creation_time),
                                tc, sizeof(tc));
                    format_time(filetime_to_timet(lnk.header.access_time),
                                ta, sizeof(ta));
                    format_time(filetime_to_timet(lnk.header.write_time),
                                tw, sizeof(tw));
                    printf("    Target CTime  : %s\n", tc);
                    printf("    Target ATime  : %s\n", ta);
                    printf("    Target MTime  : %s\n", tw);
                    printf("    File Size     : %u bytes\n", lnk.header.file_size);
                    lnk_free(&lnk);
                }
                free(lnk_data);
            }
        } else {
            printf("  [LNK Info]    : Stream '%s' not found\n", e->stream_name);
        }
        printf("\n");
    }
}

/* ============================================================
 * 出力関数 (CSVモード)
 * 列: timestamp,jumplist_file,target_path,target_mtime,target_ctime,
 *     target_size,drive_type,drive_serial,volume_label,
 *     working_dir,arguments,access_count
 *   ※第2列は JumpList ファイル(*.automaticDestinations-ms)。lnk_decode の
 *     lnk_file 列に対応する(統合時は source 等の共通名に揃える)。
 * ============================================================ */

#define CSV_FIELD(s) do { \
    printf("\""); \
    if (s) { \
        const char *_p = (s); \
        while (*_p) { \
            if (*_p == '"') printf("\"\""); \
            else putchar(*_p); \
            _p++; \
        } \
    } \
    printf("\","); \
} while(0)

static void print_csv_header(void)
{
    printf("timestamp,jumplist_file,target_path,"
           "target_mtime,target_ctime,target_size,"
           "drive_type,drive_serial,volume_label,"
           "working_dir,arguments,access_count\n");
}

static void print_csv_entry(const DestListEntry *e, const LnkFile *lnk,
                             const char *jl_filename)
{
    char t_mtime[32], t_ctime[32], t_mod[32];
    time_t tw = filetime_to_timet(lnk->header.write_time);
    time_t tc = filetime_to_timet(lnk->header.creation_time);

    format_time_iso(tw, t_mtime, sizeof(t_mtime));
    format_time_iso(tc, t_ctime, sizeof(t_ctime));
    format_time_iso(e->last_modified, t_mod, sizeof(t_mod));

    /* timestamp: DestListのlast_modified（実アクセス時刻）を優先、
       なければtarget_mtime */
    const char *ts = t_mod[0] ? t_mod : t_mtime;
    printf("%s,", ts);

    /* jumplist_file (固定第2列: このレコードのソース JumpList) */
    printf("\"%s\",", jl_filename);

    /* target_path: DestListのUTF-16パス(実パス)を優先、knownfolder等はLNK側 */
    CSV_FIELD(jl_best_path(e, lnk));

    /* target_mtime */
    printf("%s,", t_mtime[0] ? t_mtime : "");

    /* target_ctime */
    printf("%s,", t_ctime[0] ? t_ctime : "");

    /* target_size */
    printf("%u,", lnk->header.file_size);

    /* drive_type */
    if (lnk->has_link_info && lnk->has_local_path)
        printf("\"%s\",", drive_type_str(lnk->volume_info.drive_type));
    else
        printf(",");

    /* drive_serial */
    if (lnk->has_link_info && lnk->has_local_path)
        printf("\"%08X\",", lnk->volume_info.drive_serial);
    else
        printf(",");

    /* volume_label */
    if (lnk->has_link_info && lnk->has_local_path) {
        CSV_FIELD(lnk->volume_info.volume_label);
    } else {
        printf(",");
    }

    /* working_dir */
    CSV_FIELD(lnk->strings.working_dir ? lnk->strings.working_dir : "");

    /* arguments */
    printf("\"");
    if (lnk->strings.arguments) {
        const char *p = lnk->strings.arguments;
        while (*p) { if (*p == '"') printf("\"\""); else putchar(*p); p++; }
    }
    printf("\",");

    /* access_count */
    printf("%u", e->access_count);

    printf("\n");
}

#undef CSV_FIELD

/* ============================================================
 * メイン処理
 * ============================================================ */

static void usage(const char *prog)
{
    fprintf(stderr, "Usage:\n");
    fprintf(stderr, "  %s file.automaticDestinations-ms\n", prog);
    fprintf(stderr, "  %s -c  file.automaticDestinations-ms   # CSV (ヘッダなし)\n", prog);
    fprintf(stderr, "  %s -ch file.automaticDestinations-ms   # CSV (ヘッダあり)\n", prog);
}

/* ファイル名からAppIDを抽出 */
static void extract_appid(const char *filepath, char *appid, size_t sz)
{
    /* 最後の '/' or '\\' 以降 */
    const char *base = filepath;
    const char *p = filepath;
    while (*p) { if (*p == '/' || *p == '\\') base = p + 1; p++; }
    strncpy(appid, base, sz - 1);
    appid[sz - 1] = '\0';
    /* .automaticDestinations-ms を除去 */
    char *dot = strstr(appid, ".automaticDestinations");
    if (dot) *dot = '\0';
}

int main(int argc, char *argv[])
{
    int csv_mode = 0, csv_header = 0;
    const char *filename = NULL;

    for (int i = 1; i < argc; i++) {
        if      (strcmp(argv[i], "-c")  == 0) { csv_mode = 1; }
        else if (strcmp(argv[i], "-ch") == 0) { csv_mode = 1; csv_header = 1; }
        else if (argv[i][0] == '-') {
            fprintf(stderr, "Error: Unknown option: %s\n", argv[i]);
            usage(argv[0]); return 1;
        } else { filename = argv[i]; }
    }
    if (!filename) { usage(argv[0]); return 1; }

    /* ファイル読み込み */
    FILE *fp = fopen(filename, "rb");
    if (!fp) { perror(filename); return 1; }
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc(fsize);
    if (!buf) { fclose(fp); return 1; }
    if (fread(buf, 1, fsize, fp) != (size_t)fsize) {
        free(buf); fclose(fp); return 1;
    }
    fclose(fp);

    /* CFB解析 */
    CfbCtx cfb;
    if (cfb_open(&cfb, buf, fsize) != 0) {
        fprintf(stderr, "Error: Not a valid CFB file: %s\n", filename);
        free(buf); return 1;
    }

    /* DestList取得 */
    int dl_idx = cfb_find_entry(&cfb, "DestList");
    if (dl_idx < 0) {
        fprintf(stderr, "Error: DestList stream not found\n");
        cfb_close(&cfb); free(buf); return 1;
    }
    /* DestList size=0 は履歴なし（正常ケース）*/
    if (cfb.dir[dl_idx].size == 0) {
        if (!csv_mode) {
            char appid_tmp[64];
            extract_appid(filename, appid_tmp, sizeof(appid_tmp));
            printf("==========================================================\n");
            printf("  JumpList File : %s\n", filename);
            printf("  AppID         : %s\n", appid_tmp);
            printf("  Entry Count   : 0 (DestList is empty)\n");
            printf("==========================================================\n\n");
        }
        cfb_close(&cfb); free(buf); return 0;
    }
    size_t dl_size = 0;
    uint8_t *dl_data = cfb_get_stream(&cfb, (uint32_t)dl_idx, &dl_size);
    if (!dl_data || dl_size < 32) {
        fprintf(stderr, "Error: Failed to read DestList (size=%zu)\n", dl_size);
        cfb_close(&cfb); free(buf); return 1;
    }

    JumpList jl;
    memset(&jl, 0, sizeof(jl));
    extract_appid(filename, jl.appid, sizeof(jl.appid));

    if (destlist_parse(dl_data, dl_size, &jl.destlist) != 0) {
        fprintf(stderr, "Error: Failed to parse DestList\n");
        free(dl_data); cfb_close(&cfb); free(buf); return 1;
    }
    free(dl_data);

    /* 出力 */
    if (csv_mode) {
        if (csv_header) print_csv_header();
        for (uint32_t i = 0; i < jl.destlist.parsed_count; i++) {
            const DestListEntry *e = &jl.destlist.entries[i];
            int si = cfb_find_entry(&cfb, e->stream_name);
            if (si < 0) continue;
            size_t lnk_size = 0;
            uint8_t *lnk_data = cfb_get_stream(&cfb, (uint32_t)si, &lnk_size);
            if (!lnk_data) continue;
            LnkFile lnk;
            if (lnk_parse_buf(lnk_data, lnk_size, &lnk) == 0) {
                print_csv_entry(e, &lnk, filename);
                lnk_free(&lnk);
            }
            free(lnk_data);
        }
    } else {
        print_detail(&jl, &cfb, filename);
    }

    destlist_free(&jl.destlist);
    cfb_close(&cfb);
    free(buf);
    return 0;
}
