/*
 * lnk_decode.c - Windows LNK (Shell Link) file forensic decoder
 *
 * MS-SHLLINK仕様に基づいたLNKファイルパーサー。外部ライブラリ非依存。
 * Usage: lnk_decode file.lnk [...]     # 詳細表示(複数ファイル可)
 *        lnk_decode -c  file.lnk [...] # CSV出力(ヘッダなし)
 *        lnk_decode -ch *.lnk          # CSV出力(ヘッダは先頭1回)
 *
 * Compile: gcc -Wall -Wextra -O2 -std=gnu11 -o lnk_decode lnk_decode.c
 *          (または make)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

/* ============================================================
 * 定数定義
 * ============================================================ */

#define LNK_HEADER_SIZE         0x4C
#define LNK_MAGIC               0x0000004C
#define CLSID_SHELL_LINK        "\x01\x14\x02\x00\x00\x00\x00\x00\xC0\x00\x00\x00\x00\x00\x00\x46"

/* LinkFlags (ShellLinkHeader.LinkFlags) */
#define LF_HAS_LINK_TARGET_ID   (1 << 0)
#define LF_HAS_LINK_INFO        (1 << 1)
#define LF_HAS_NAME             (1 << 2)
#define LF_HAS_RELATIVE_PATH    (1 << 3)
#define LF_HAS_WORKING_DIR      (1 << 4)
#define LF_HAS_ARGUMENTS        (1 << 5)
#define LF_HAS_ICON_LOCATION    (1 << 6)
#define LF_IS_UNICODE           (1 << 7)
#define LF_FORCE_NO_LINK_INFO   (1 << 8)
#define LF_HAS_EXP_STRING       (1 << 9)
#define LF_RUN_IN_SEPARATE      (1 << 10)
#define LF_HAS_LOGO3ID          (1 << 11)
#define LF_HAS_DARWIN_ID        (1 << 12)
#define LF_RUN_AS_USER          (1 << 13)
#define LF_HAS_EXP_ICON         (1 << 14)
#define LF_NO_PIDL_ALIAS        (1 << 15)
#define LF_UNUSED               (1 << 16)
#define LF_RUN_WITH_SHIM        (1 << 17)
#define LF_FORCE_NO_LINK_TRACK  (1 << 18)
#define LF_ENABLE_TARGET_METADATA (1 << 19)

/* FileAttributes */
#define FA_READONLY             (1 << 0)
#define FA_HIDDEN               (1 << 1)
#define FA_SYSTEM               (1 << 2)
#define FA_DIRECTORY            (1 << 4)
#define FA_ARCHIVE              (1 << 5)
#define FA_NORMAL               (1 << 7)
#define FA_TEMP                 (1 << 8)
#define FA_SPARSE               (1 << 9)
#define FA_REPARSE              (1 << 10)
#define FA_COMPRESSED           (1 << 11)
#define FA_OFFLINE              (1 << 12)
#define FA_NOT_INDEXED          (1 << 13)
#define FA_ENCRYPTED            (1 << 14)

/* ShowCommand */
#define SW_SHOWNORMAL           0x01
#define SW_SHOWMAXIMIZED        0x03
#define SW_SHOWMINNOACTIVE      0x07

/* LinkInfoFlags */
#define LIF_VOLUME_ID_AND_LOCAL_BASE  (1 << 0)
#define LIF_COMMON_NET_REL_LINK       (1 << 1)

/* DriveType */
#define DRIVE_UNKNOWN       0
#define DRIVE_NO_ROOT_DIR   1
#define DRIVE_REMOVABLE     2
#define DRIVE_FIXED         3
#define DRIVE_REMOTE        4
#define DRIVE_CDROM         5
#define DRIVE_RAMDISK       6

/* ============================================================
 * 構造体定義
 * ============================================================ */

/* Windows FILETIME (100ナノ秒単位、1601-01-01基準) */
typedef struct {
    uint32_t low;
    uint32_t high;
} FileTime;

/* ShellLinkHeader (76バイト固定) */
typedef struct {
    uint32_t  header_size;       /* 0x00: 常に0x4C */
    uint8_t   link_clsid[16];    /* 0x04: CLSID */
    uint32_t  link_flags;        /* 0x14: LinkFlags */
    uint32_t  file_attributes;   /* 0x18: FileAttributes */
    FileTime  creation_time;     /* 0x1C: ターゲットファイルの作成時刻 */
    FileTime  access_time;       /* 0x24: ターゲットファイルのアクセス時刻 */
    FileTime  write_time;        /* 0x2C: ターゲットファイルの書込時刻 */
    uint32_t  file_size;         /* 0x34: ターゲットファイルサイズ(下位32bit) */
    uint32_t  icon_index;        /* 0x38: アイコンインデックス */
    uint32_t  show_command;      /* 0x3C: 表示コマンド */
    uint16_t  hot_key;           /* 0x40: ホットキー */
    uint16_t  reserved1;         /* 0x42 */
    uint32_t  reserved2;         /* 0x44 */
    uint32_t  reserved3;         /* 0x48 */
} __attribute__((packed)) ShellLinkHeader;

/* VolumeID 構造体 */
typedef struct {
    uint32_t  size;
    uint32_t  drive_type;
    uint32_t  drive_serial;
    uint32_t  volume_label_offset;
    /* オプション: volume_label_offset_unicode (offset==0x14の場合) */
} __attribute__((packed)) VolumeID;

/* LinkInfo 固定部分 */
typedef struct {
    uint32_t  size;
    uint32_t  header_size;
    uint32_t  flags;
    uint32_t  volume_id_offset;
    uint32_t  local_base_path_offset;
    uint32_t  common_net_rel_link_offset;
    uint32_t  common_path_suffix_offset;
    /* header_size >= 0x24 の場合のみ存在するUnicode版オフセット群 */
    uint32_t  local_base_path_offset_unicode;
    uint32_t  common_path_suffix_offset_unicode;
} __attribute__((packed)) LinkInfoHeader;

/* StringData セクション (可変長文字列) */
typedef struct {
    char *name;           /* Description */
    char *relative_path;  /* RelativePath */
    char *working_dir;    /* WorkingDir */
    char *arguments;      /* CommandLineArguments */
    char *icon_location;  /* IconLocation */
} StringData;

/* VolumeInfo (解析済み) */
typedef struct {
    uint32_t  drive_type;
    uint32_t  drive_serial;
    char      volume_label[256];
} VolumeInfo;

/* NetworkInfo (解析済み) */
typedef struct {
    char      net_name[512];
    char      device_name[256];
    uint32_t  net_type;
} NetworkInfo;

/* LnkFile: 全解析結果を格納するメインstructure */
typedef struct {
    /* ヘッダ情報 */
    ShellLinkHeader header;

    /* LinkTarget (IDList) */
    int       has_id_list;
    uint16_t  id_list_size;

    /* LinkInfo */
    int       has_link_info;
    int       has_local_path;
    char      local_base_path[1024];      /* ローカルパス */
    char      common_path_suffix[512];    /* 共通パスサフィックス */
    VolumeInfo volume_info;

    int       has_net_path;
    NetworkInfo net_info;

    /* StringData */
    StringData strings;

    /* ファイルパス (最終的に使うパス) */
    char      target_path[2048];

    /* メタ情報 */
    size_t    file_size_on_disk;
} LnkFile;

/* ============================================================
 * ユーティリティ関数
 * ============================================================ */

/* Windows FILETIME → time_t 変換 */
static time_t filetime_to_timet(FileTime ft)
{
    uint64_t t = ((uint64_t)ft.high << 32) | ft.low;
    if (t == 0) return 0;
    /* 1601-01-01から1970-01-01までのオフセット: 11644473600秒 */
    t /= 10000000ULL;    /* 100ns → 秒 */
    if (t < 11644473600ULL) return 0;
    t -= 11644473600ULL;              /* 1601→1970エポック変換 */
    if (t > 4102444800ULL) return 0;  /* 2100年以降は無効値とみなす(誤読防止) */
    return (time_t)t;
}

/* time_t → "YYYY-MM-DD HH:MM:SS UTC" 文字列 */
static void format_time(time_t t, char *buf, size_t buf_size)
{
    if (t == 0) {
        snprintf(buf, buf_size, "N/A");
        return;
    }
    struct tm *tm_info = gmtime(&t);
    strftime(buf, buf_size, "%Y-%m-%d %H:%M:%S UTC", tm_info);
}

/* time_t → ISO8601 (CSV用) */
static void format_time_iso(time_t t, char *buf, size_t buf_size)
{
    if (t == 0) {
        buf[0] = '\0';
        return;
    }
    struct tm *tm_info = gmtime(&t);
    strftime(buf, buf_size, "%Y-%m-%dT%H:%M:%SZ", tm_info);
}

/* UTF-16LE → UTF-8 (ASCII範囲のみ簡易変換) */
static void utf16le_to_utf8(const uint8_t *src, int count, char *dst, size_t dst_size)
{
    size_t i, j = 0;
    for (i = 0; i < (size_t)count && j < dst_size - 1; i++) {
        uint16_t wc = src[i * 2] | (src[i * 2 + 1] << 8);
        if (wc < 0x80) {
            dst[j++] = (char)wc;
        } else if (wc < 0x800) {
            if (j + 2 >= dst_size) break;
            dst[j++] = (char)(0xC0 | (wc >> 6));
            dst[j++] = (char)(0x80 | (wc & 0x3F));
        } else {
            if (j + 3 >= dst_size) break;
            dst[j++] = (char)(0xE0 | (wc >> 12));
            dst[j++] = (char)(0x80 | ((wc >> 6) & 0x3F));
            dst[j++] = (char)(0x80 | (wc & 0x3F));
        }
    }
    dst[j] = '\0';
}

/* DriveType文字列 */
static const char *drive_type_str(uint32_t dt)
{
    switch (dt) {
        case DRIVE_UNKNOWN:     return "Unknown";
        case DRIVE_NO_ROOT_DIR: return "No Root Dir";
        case DRIVE_REMOVABLE:   return "Removable";
        case DRIVE_FIXED:       return "Fixed (Local)";
        case DRIVE_REMOTE:      return "Remote (Network)";
        case DRIVE_CDROM:       return "CD-ROM";
        case DRIVE_RAMDISK:     return "RAM Disk";
        default:                return "Unknown";
    }
}

/* ShowCommand文字列 */
static const char *show_command_str(uint32_t sc)
{
    switch (sc) {
        case SW_SHOWNORMAL:      return "Normal";
        case SW_SHOWMAXIMIZED:   return "Maximized";
        case SW_SHOWMINNOACTIVE: return "Minimized";
        default:                 return "Normal";
    }
}

/* ============================================================
 * 文字列読み込み (StringData セクション共通処理)
 * ============================================================ */

static char *read_string_data_entry(const uint8_t *data, size_t offset,
                                    size_t total_size, int is_unicode,
                                    size_t *consumed)
{
    if (offset + 2 > total_size) {
        *consumed = 0;
        return NULL;
    }
    uint16_t count;
    memcpy(&count, data + offset, 2);

    size_t byte_len = is_unicode ? (size_t)count * 2 : (size_t)count;
    if (offset + 2 + byte_len > total_size) {
        *consumed = 2 + byte_len;
        return NULL;
    }

    char *str = (char *)malloc(count * 4 + 1);  /* UTF-8最大4バイト/文字 */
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

/* ============================================================
 * LNKファイル解析 (読み込みロジック)
 * ============================================================ */

int lnk_parse(const char *filename, LnkFile *lnk)
{
    memset(lnk, 0, sizeof(LnkFile));

    /* ファイル読み込み */
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open file: %s\n", filename);
        return -1;
    }

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (fsize < LNK_HEADER_SIZE) {
        fprintf(stderr, "Error: File too small (%ld bytes)\n", fsize);
        fclose(fp);
        return -1;
    }

    uint8_t *buf = (uint8_t *)malloc(fsize);
    if (!buf) {
        fprintf(stderr, "Error: Memory allocation failed\n");
        fclose(fp);
        return -1;
    }

    if ((long)fread(buf, 1, fsize, fp) != fsize) {
        fprintf(stderr, "Error: Read failed\n");
        free(buf);
        fclose(fp);
        return -1;
    }
    fclose(fp);
    lnk->file_size_on_disk = (size_t)fsize;

    /* ---- ShellLinkHeader の解析 ---- */
    memcpy(&lnk->header, buf, sizeof(ShellLinkHeader));

    if (lnk->header.header_size != LNK_HEADER_SIZE) {
        fprintf(stderr, "Error: Invalid header size: 0x%08X\n",
                lnk->header.header_size);
        free(buf);
        return -1;
    }

    /* CLSID検証 */
    if (memcmp(lnk->header.link_clsid, CLSID_SHELL_LINK, 16) != 0) {
        fprintf(stderr, "Warning: CLSID mismatch (not a standard LNK file)\n");
    }

    size_t offset = LNK_HEADER_SIZE;

    /* ---- LinkTargetIDList ---- */
    if (lnk->header.link_flags & LF_HAS_LINK_TARGET_ID) {
        if (offset + 2 > (size_t)fsize) goto done;
        lnk->has_id_list = 1;
        memcpy(&lnk->id_list_size, buf + offset, 2);
        offset += 2 + lnk->id_list_size;
    }

    /* ---- LinkInfo ---- */
    if (lnk->header.link_flags & LF_HAS_LINK_INFO) {
        if (offset + sizeof(LinkInfoHeader) > (size_t)fsize) goto done;

        LinkInfoHeader li_hdr;
        memcpy(&li_hdr, buf + offset, sizeof(LinkInfoHeader));

        lnk->has_link_info = 1;
        size_t li_base = offset;

        /* VolumeID + LocalBasePath */
        if (li_hdr.flags & LIF_VOLUME_ID_AND_LOCAL_BASE) {
            lnk->has_local_path = 1;

            /* VolumeID */
            size_t vid_off = li_base + li_hdr.volume_id_offset;
            if (vid_off + sizeof(VolumeID) <= (size_t)fsize) {
                VolumeID vid;
                memcpy(&vid, buf + vid_off, sizeof(VolumeID));
                lnk->volume_info.drive_type   = vid.drive_type;
                lnk->volume_info.drive_serial = vid.drive_serial;

                /* VolumeLabel */
                size_t label_off = vid_off + vid.volume_label_offset;
                if (label_off < (size_t)fsize) {
                    size_t max_copy = sizeof(lnk->volume_info.volume_label) - 1;
                    size_t avail = (size_t)fsize - label_off;
                    if (avail > max_copy) avail = max_copy;
                    memcpy(lnk->volume_info.volume_label, buf + label_off, avail);
                    lnk->volume_info.volume_label[avail] = '\0';
                }

                /* VolumeLabel Unicode版: volume_label_offset == 0x14 の場合、
                   その直後にUnicodeオフセット(4バイト)が存在する */
                if (vid.volume_label_offset == 0x14 &&
                    vid_off + 0x14 + 4 <= (size_t)fsize) {
                    uint32_t label_unicode_off;
                    memcpy(&label_unicode_off, buf + vid_off + 0x14, 4);
                    size_t lu_off = vid_off + label_unicode_off;
                    if (lu_off < (size_t)fsize) {
                        /* UTF-16LE NULL終端まで読む */
                        size_t avail = (size_t)fsize - lu_off;
                        /* 文字数を数える */
                        size_t wlen = 0;
                        while (wlen * 2 + 1 < avail &&
                               (buf[lu_off + wlen*2] || buf[lu_off + wlen*2+1]))
                            wlen++;
                        if (wlen > 0) {
                            utf16le_to_utf8(buf + lu_off, (int)wlen,
                                            lnk->volume_info.volume_label,
                                            sizeof(lnk->volume_info.volume_label));
                        }
                    }
                }
            }

            /* LocalBasePath: まずANSI版を読み、Unicode版があれば上書き */
            size_t lbp_off = li_base + li_hdr.local_base_path_offset;
            if (lbp_off < (size_t)fsize) {
                size_t max_copy = sizeof(lnk->local_base_path) - 1;
                size_t avail = (size_t)fsize - lbp_off;
                if (avail > max_copy) avail = max_copy;
                size_t len = strnlen((char *)(buf + lbp_off), avail);
                memcpy(lnk->local_base_path, buf + lbp_off, len);
                lnk->local_base_path[len] = '\0';
            }

            /* LocalBasePathUnicode: header_size >= 0x24 の場合に存在 */
            if (li_hdr.header_size >= 0x24 &&
                li_hdr.local_base_path_offset_unicode != 0) {
                size_t lbpu_off = li_base + li_hdr.local_base_path_offset_unicode;
                if (lbpu_off < (size_t)fsize) {
                    size_t avail = (size_t)fsize - lbpu_off;
                    /* UTF-16LE NULL終端まで文字数を数える */
                    size_t wlen = 0;
                    while (wlen * 2 + 1 < avail &&
                           (buf[lbpu_off + wlen*2] || buf[lbpu_off + wlen*2+1]))
                        wlen++;
                    if (wlen > 0) {
                        utf16le_to_utf8(buf + lbpu_off, (int)wlen,
                                        lnk->local_base_path,
                                        sizeof(lnk->local_base_path));
                    }
                }
            }
        }

        /* CommonPathSuffix: まずANSI版を読み、Unicode版があれば上書き */
        size_t cps_off = li_base + li_hdr.common_path_suffix_offset;
        if (cps_off < (size_t)fsize) {
            size_t avail = (size_t)fsize - cps_off;
            size_t len = strnlen((char *)(buf + cps_off), avail);
            if (len < sizeof(lnk->common_path_suffix)) {
                memcpy(lnk->common_path_suffix, buf + cps_off, len);
                lnk->common_path_suffix[len] = '\0';
            }
        }

        /* CommonPathSuffixUnicode: header_size >= 0x24 の場合に存在 */
        if (li_hdr.header_size >= 0x24 &&
            li_hdr.common_path_suffix_offset_unicode != 0) {
            size_t cpsu_off = li_base + li_hdr.common_path_suffix_offset_unicode;
            if (cpsu_off < (size_t)fsize) {
                size_t avail = (size_t)fsize - cpsu_off;
                size_t wlen = 0;
                while (wlen * 2 + 1 < avail &&
                       (buf[cpsu_off + wlen*2] || buf[cpsu_off + wlen*2+1]))
                    wlen++;
                if (wlen > 0) {
                    utf16le_to_utf8(buf + cpsu_off, (int)wlen,
                                    lnk->common_path_suffix,
                                    sizeof(lnk->common_path_suffix));
                }
            }
        }

        /* CommonNetworkRelativeLink */
        if (li_hdr.flags & LIF_COMMON_NET_REL_LINK) {
            lnk->has_net_path = 1;
            size_t cnrl_off = li_base + li_hdr.common_net_rel_link_offset;
            if (cnrl_off + 20 <= (size_t)fsize) {
                /* CommonNetworkRelativeLink: size(4), flags(4), NetNameOffset(4),
                   DeviceNameOffset(4), NetworkProviderType(4), ... */
                uint32_t cnrl_size, cnrl_flags, net_name_off, dev_name_off, net_type;
                memcpy(&cnrl_size,    buf + cnrl_off,      4);
                memcpy(&cnrl_flags,   buf + cnrl_off + 4,  4);
                memcpy(&net_name_off, buf + cnrl_off + 8,  4);
                memcpy(&dev_name_off, buf + cnrl_off + 12, 4);
                memcpy(&net_type,     buf + cnrl_off + 16, 4);
                lnk->net_info.net_type = net_type;

                size_t nn_off = cnrl_off + net_name_off;
                if (nn_off < (size_t)fsize) {
                    size_t avail = (size_t)fsize - nn_off;
                    size_t len = strnlen((char *)(buf + nn_off), avail);
                    if (len < sizeof(lnk->net_info.net_name)) {
                        memcpy(lnk->net_info.net_name, buf + nn_off, len);
                        lnk->net_info.net_name[len] = '\0';
                    }
                }

                size_t dn_off = cnrl_off + dev_name_off;
                if (dn_off < (size_t)fsize) {
                    size_t avail = (size_t)fsize - dn_off;
                    size_t len = strnlen((char *)(buf + dn_off), avail);
                    if (len < sizeof(lnk->net_info.device_name)) {
                        memcpy(lnk->net_info.device_name, buf + dn_off, len);
                        lnk->net_info.device_name[len] = '\0';
                    }
                }
            }
        }

        offset += li_hdr.size;
    }

    /* ---- StringData ---- */
    int is_unicode = (lnk->header.link_flags & LF_IS_UNICODE) ? 1 : 0;

    if (lnk->header.link_flags & LF_HAS_NAME) {
        size_t consumed = 0;
        lnk->strings.name = read_string_data_entry(buf, offset,
                                fsize, is_unicode, &consumed);
        offset += consumed;
    }
    if (lnk->header.link_flags & LF_HAS_RELATIVE_PATH) {
        size_t consumed = 0;
        lnk->strings.relative_path = read_string_data_entry(buf, offset,
                                         fsize, is_unicode, &consumed);
        offset += consumed;
    }
    if (lnk->header.link_flags & LF_HAS_WORKING_DIR) {
        size_t consumed = 0;
        lnk->strings.working_dir = read_string_data_entry(buf, offset,
                                       fsize, is_unicode, &consumed);
        offset += consumed;
    }
    if (lnk->header.link_flags & LF_HAS_ARGUMENTS) {
        size_t consumed = 0;
        lnk->strings.arguments = read_string_data_entry(buf, offset,
                                      fsize, is_unicode, &consumed);
        offset += consumed;
    }
    if (lnk->header.link_flags & LF_HAS_ICON_LOCATION) {
        size_t consumed = 0;
        lnk->strings.icon_location = read_string_data_entry(buf, offset,
                                         fsize, is_unicode, &consumed);
        /* offset += consumed; */ /* 以降は使わないのでコメントアウト */
    }

    /* ---- TargetPath の組み立て ---- */
    /*
     * 優先順位:
     *  1. WorkingDir + RelativePathのファイル名 (Unicode, 最も信頼できる)
     *  2. LocalBasePath + CommonPathSuffix (ANSI/Shift-JIS, 非ASCII文字化けあり)
     *  3. ネットワークパス
     *  4. RelativePath そのまま
     *
     * 理由: LinkInfo.header_size == 0x1C の場合 (Windows 11が生成する典型的なLNK)、
     * LocalBasePathはShift-JISのANSI文字列であり日本語が文字化けする。
     * StringDataのWorking Dir / Relative Path はUTF-16LEで正しく格納されている。
     */

    /* 戦略1: WorkingDir + RelativePathのファイル名部分 */
    if (lnk->strings.working_dir && lnk->strings.relative_path) {
        /* RelativePathの最後の '\\' 以降がファイル名 */
        const char *rel = lnk->strings.relative_path;
        const char *last_sep = NULL;
        const char *p = rel;
        while (*p) {
            if (*p == '\\') last_sep = p;
            p++;
        }
        const char *fname = last_sep ? last_sep + 1 : rel;
        if (*fname) {
            snprintf(lnk->target_path, sizeof(lnk->target_path),
                     "%s\\%s", lnk->strings.working_dir, fname);
            goto done;
        }
    }

    /* 戦略2: LocalBasePath (ANSI) + CommonPathSuffix */
    if (lnk->has_local_path && lnk->local_base_path[0]) {
        strncpy(lnk->target_path, lnk->local_base_path,
                sizeof(lnk->target_path) - 1);
        if (lnk->common_path_suffix[0]) {
            strncat(lnk->target_path, lnk->common_path_suffix,
                    sizeof(lnk->target_path) - strlen(lnk->target_path) - 1);
        }
    } else if (lnk->has_net_path && lnk->net_info.net_name[0]) {
        snprintf(lnk->target_path, sizeof(lnk->target_path),
                 "%s\\%s", lnk->net_info.net_name, lnk->common_path_suffix);
    } else if (lnk->strings.relative_path) {
        strncpy(lnk->target_path, lnk->strings.relative_path,
                sizeof(lnk->target_path) - 1);
    }

done:
    free(buf);
    return 0;
}

/* ============================================================
 * 出力関数 (詳細モード)
 * ============================================================ */

void lnk_print_detail(const LnkFile *lnk, const char *filename)
{
    char t_create[64], t_access[64], t_write[64];
    time_t tc = filetime_to_timet(lnk->header.creation_time);
    time_t ta = filetime_to_timet(lnk->header.access_time);
    time_t tw = filetime_to_timet(lnk->header.write_time);

    format_time(tc, t_create, sizeof(t_create));
    format_time(ta, t_access, sizeof(t_access));
    format_time(tw, t_write,  sizeof(t_write));

    printf("==========================================================\n");
    printf("  LNK File: %s\n", filename);
    printf("==========================================================\n\n");

    /* ターゲットファイル情報 */
    printf("[Target File Information]\n");
    printf("  Target Path     : %s\n",
           lnk->target_path[0] ? lnk->target_path : "N/A");
    printf("  File Size       : %u bytes\n", lnk->header.file_size);
    printf("  Creation Time   : %s\n", t_create);
    printf("  Access Time     : %s\n", t_access);
    printf("  Write Time      : %s\n", t_write);

    /* ファイル属性 */
    printf("  File Attributes :");
    uint32_t fa = lnk->header.file_attributes;
    if (fa & FA_READONLY)   printf(" ReadOnly");
    if (fa & FA_HIDDEN)     printf(" Hidden");
    if (fa & FA_SYSTEM)     printf(" System");
    if (fa & FA_DIRECTORY)  printf(" Directory");
    if (fa & FA_ARCHIVE)    printf(" Archive");
    if (fa & FA_NORMAL)     printf(" Normal");
    if (fa & FA_COMPRESSED) printf(" Compressed");
    if (fa & FA_ENCRYPTED)  printf(" Encrypted");
    if (fa == 0)            printf(" None");
    printf(" (0x%08X)\n", fa);
    printf("\n");

    /* ボリューム情報 */
    if (lnk->has_link_info && lnk->has_local_path) {
        printf("[Volume Information]\n");
        printf("  Drive Type      : %s\n",
               drive_type_str(lnk->volume_info.drive_type));
        printf("  Drive Serial    : %08X\n", lnk->volume_info.drive_serial);
        printf("  Volume Label    : %s\n",
               lnk->volume_info.volume_label[0]
               ? lnk->volume_info.volume_label : "(none)");
        printf("  Local Base Path : %s", lnk->local_base_path);
        {
            /* 非ASCIIバイトが含まれる場合、Shift-JIS(ANSI)であることを注記 */
            int has_non_ascii = 0;
            const unsigned char *bp = (const unsigned char *)lnk->local_base_path;
            while (*bp) { if (*bp > 0x7F) { has_non_ascii = 1; break; } bp++; }
            if (has_non_ascii) printf("  [ANSI/Shift-JIS - see Target Path]");
        }
        printf("\n");
        if (lnk->common_path_suffix[0])
            printf("  Path Suffix     : %s\n", lnk->common_path_suffix);
        printf("\n");
    }

    /* ネットワーク情報 */
    if (lnk->has_link_info && lnk->has_net_path) {
        printf("[Network Information]\n");
        printf("  Network Name    : %s\n",
               lnk->net_info.net_name[0] ? lnk->net_info.net_name : "N/A");
        printf("  Device Name     : %s\n",
               lnk->net_info.device_name[0] ? lnk->net_info.device_name : "N/A");
        printf("  Net Provider    : 0x%08X\n", lnk->net_info.net_type);
        printf("\n");
    }

    /* StringData */
    printf("[String Data]\n");
    printf("  Description     : %s\n",
           lnk->strings.name          ? lnk->strings.name          : "N/A");
    printf("  Relative Path   : %s\n",
           lnk->strings.relative_path ? lnk->strings.relative_path : "N/A");
    printf("  Working Dir     : %s\n",
           lnk->strings.working_dir   ? lnk->strings.working_dir   : "N/A");
    printf("  Arguments       : %s\n",
           lnk->strings.arguments     ? lnk->strings.arguments     : "N/A");
    printf("  Icon Location   : %s\n",
           lnk->strings.icon_location ? lnk->strings.icon_location : "N/A");
    /* IconIndex: ヘッダ0x38の符号付きLE int32。負値はリソースIDを表す */
    printf("  Icon Index      : %d\n", (int32_t)lnk->header.icon_index);
    printf("\n");

    /* LNKヘッダ情報 */
    printf("[LNK Header]\n");
    printf("  Show Command    : %s\n",
           show_command_str(lnk->header.show_command));
    if (lnk->header.hot_key)
        printf("  Hot Key         : 0x%04X\n", lnk->header.hot_key);

    /* LinkFlags */
    printf("  Link Flags      :");
    uint32_t lf = lnk->header.link_flags;
    if (lf & LF_HAS_LINK_TARGET_ID)  printf(" HasLinkTargetIDList");
    if (lf & LF_HAS_LINK_INFO)       printf(" HasLinkInfo");
    if (lf & LF_HAS_NAME)            printf(" HasName");
    if (lf & LF_HAS_RELATIVE_PATH)   printf(" HasRelativePath");
    if (lf & LF_HAS_WORKING_DIR)     printf(" HasWorkingDir");
    if (lf & LF_HAS_ARGUMENTS)       printf(" HasArguments");
    if (lf & LF_HAS_ICON_LOCATION)   printf(" HasIconLocation");
    if (lf & LF_IS_UNICODE)          printf(" IsUnicode");
    if (lf & LF_RUN_AS_USER)         printf(" RunAsUser");
    printf(" (0x%08X)\n", lf);

    printf("  LNK File Size   : %zu bytes\n", lnk->file_size_on_disk);
    printf("\n");
}

/* ============================================================
 * 出力関数 (CSVモード)
 *
 * 列定義:
 *   timestamp    : target_mtime (タイムライン結合キー)
 *   lnk_file     : LNKファイルパス (このレコードのソース、固定第2列)
 *   target_path  : ターゲットファイルのフルパス
 *   target_mtime : ターゲットファイルの最終更新時刻
 *   target_ctime : ターゲットファイルの作成時刻
 *   target_size  : ターゲットファイルサイズ (bytes)
 *   drive_type   : ドライブ種別
 *   drive_serial : ボリュームシリアル番号
 *   volume_label : ボリュームラベル
 *   working_dir  : 作業ディレクトリ
 *   arguments    : コマンドライン引数
 *
 * 注: LNKファイル自身のタイムスタンプはMFT (mft_decode) から取得する
 * ============================================================ */

void lnk_print_csv(const LnkFile *lnk, const char *filename)
{
    char t_mtime[32], t_ctime[32];
    time_t tw = filetime_to_timet(lnk->header.write_time);
    time_t tc = filetime_to_timet(lnk->header.creation_time);

    format_time_iso(tw, t_mtime, sizeof(t_mtime));
    format_time_iso(tc, t_ctime, sizeof(t_ctime));

    /* CSVエスケープ用マクロ: ダブルクォートで囲み内部の"は""にエスケープ */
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

    /* timestamp (= target_mtime, タイムライン結合キー) */
    printf("%s,", t_mtime[0] ? t_mtime : "");

    /* lnk_file (固定第2列: このレコードのソース) */
    printf("\"%s\",", filename);

    /* target_path */
    CSV_FIELD(lnk->target_path[0] ? lnk->target_path : "");

    /* target_mtime */
    printf("%s,", t_mtime[0] ? t_mtime : "");

    /* target_ctime */
    printf("%s,", t_ctime[0] ? t_ctime : "");

    /* target_size */
    printf("%u,", lnk->header.file_size);

    /* drive_type */
    if (lnk->has_link_info && lnk->has_local_path) {
        printf("\"%s\",", drive_type_str(lnk->volume_info.drive_type));
    } else {
        printf(",");
    }

    /* drive_serial */
    if (lnk->has_link_info && lnk->has_local_path) {
        printf("\"%08X\",", lnk->volume_info.drive_serial);
    } else {
        printf(",");
    }

    /* volume_label */
    if (lnk->has_link_info && lnk->has_local_path) {
        CSV_FIELD(lnk->volume_info.volume_label);
    } else {
        printf(",");
    }

    /* working_dir */
    CSV_FIELD(lnk->strings.working_dir ? lnk->strings.working_dir : "");

    /* arguments (末尾、カンマなし) */
    printf("\"");
    if (lnk->strings.arguments) {
        const char *p = lnk->strings.arguments;
        while (*p) {
            if (*p == '"') printf("\"\"");
            else putchar(*p);
            p++;
        }
    }
    printf("\"");

    printf("\n");

#undef CSV_FIELD
}

/* CSVヘッダ出力 */
void lnk_print_csv_header(void)
{
    printf("timestamp,lnk_file,target_path,"
           "target_mtime,target_ctime,target_size,"
           "drive_type,drive_serial,volume_label,"
           "working_dir,arguments\n");
}

/* ============================================================
 * LnkFile メモリ解放
 * ============================================================ */

void lnk_free(LnkFile *lnk)
{
    free(lnk->strings.name);
    free(lnk->strings.relative_path);
    free(lnk->strings.working_dir);
    free(lnk->strings.arguments);
    free(lnk->strings.icon_location);
    memset(lnk, 0, sizeof(LnkFile));
}

/* ============================================================
 * main
 * ============================================================ */

static void usage(const char *prog)
{
    fprintf(stderr, "Usage:\n");
    fprintf(stderr, "  %s file.lnk [...]     # 詳細出力 (複数可)\n", prog);
    fprintf(stderr, "  %s -c  file.lnk [...] # CSV出力 (ヘッダなし)\n", prog);
    fprintf(stderr, "  %s -ch *.lnk          # CSV出力 (ヘッダは先頭1回)\n", prog);
}

int main(int argc, char *argv[])
{
    int csv_mode    = 0;
    int csv_header  = 0;
    const char *filename = NULL;

    if (argc < 2) { usage(argv[0]); return 1; }

    int i;
    /* 第1パス: オプション解釈 */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-c") == 0) {
            csv_mode = 1;
        } else if (strcmp(argv[i], "-ch") == 0) {
            csv_mode   = 1;
            csv_header = 1;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Error: Unknown option: %s\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    /* 第2パス: ファイルを順に処理。複数ファイル(例: *.lnk)を一括処理でき、
       CSVヘッダは先頭で1度だけ出す。1件のパース失敗では止めず次へ進む。 */
    int nfiles = 0, printed_header = 0, rc = 0;
    for (i = 1; i < argc; i++) {
        if (argv[i][0] == '-') continue;
        filename = argv[i];
        nfiles++;

        LnkFile lnk;
        if (lnk_parse(filename, &lnk) != 0) { rc = 1; continue; }

        if (csv_mode) {
            if (csv_header && !printed_header) {
                lnk_print_csv_header();
                printed_header = 1;
            }
            lnk_print_csv(&lnk, filename);
        } else {
            lnk_print_detail(&lnk, filename);
        }
        lnk_free(&lnk);
    }

    if (nfiles == 0) {
        fprintf(stderr, "Error: No input file specified\n");
        usage(argv[0]);
        return 1;
    }
    return rc;
}
