/*
 * srum_decode.c - Windows SRUM (System Resource Usage Monitor) decoder
 *
 * 対象: C:\Windows\System32\sru\SRUDB.dat
 *       = ESE / JET Blue (Extensible Storage Engine) データベース。
 *
 * SRUM は「どのアプリが・いつ・どれだけ(CPU/IO/ネットワーク送受信)」を、稼働中およそ
 * 60分ごとのスナップショットで約30〜60日ぶん記録する。中でも Network Data Usage テーブル
 * (アプリ別の送受信バイト)はデータ持ち出し(exfiltration)の決定打になる。
 * TimeStamp はスナップショットの実時刻(分精度・秒00、毎時00分ではない)。各スナップショットには
 * アプリ別行に加え「総量(集計)行」(AppId=1/UserId=2)が1本入る(-n 既定では除外、--full で表示)。
 *
 * 方針: ライブラリ(libesedb 等)に頼らず、ESE を一から読む(車輪の再発明)。
 *       まずは DB ヘッダを解く。以降、ページ構造 → カタログ(MSysObjects) →
 *       SRUM の各テーブル(GUID)・SruDbIdMapTable、と段階的に拡張する。
 *
 * ---- 進捗 ----
 *   [x] 第1段: DB ヘッダの解析と表示
 *   [x] 第2段: ページ構造(ヘッダ + 末尾のタグ配列)の走査
 *   [x] 第3段: カタログ(MSysObjects)からテーブル/列を引く
 *   [x] 第4段: SruDbIdMapTable(IdIndex→アプリ/SID)の解決
 *   [x] 第5段: Network Data Usage {973F5D5C-...} のレコード抽出 → CSV  ← 完成
 *
 * Compile: gcc -Wall -Wextra -O2 -std=gnu11 -o srum_decode srum_decode.c  (または make)
 * Usage:   srum_decode SRUDB.dat          # DB ヘッダを表示
 *          srum_decode -p SRUDB.dat       # 全ページを走査してマップを表示(+種別集計)
 *          srum_decode -c SRUDB.dat       # カタログ=テーブル/列の定義を表示
 *          srum_decode -m SRUDB.dat       # IdMap=IdIndex -> アプリ名/SID
 *          srum_decode -n SRUDB.dat       # Network Data Usage を CSV(アプリ別。総量行は除外)
 *          srum_decode -n --full SRUDB.dat # 総量(集計)行 #1/#2 も含める
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

/* ---- ESE DB ヘッダ(先頭ページ)の確定済みオフセット(実データ SRUDB.dat で確認) ----
 * 0x00 Checksum(4)  0x04 Signature(4)=0x89ABCDEF  0x08 FormatVersion(4)=0x620
 * 0x0C FileType(4)  0x10 DatabaseTime(8)  0x18 DatabaseSignature(28)
 * 0x34 DatabaseState(4)  ...  0xEC PageSize(4)=4096 */
#define ESE_SIGNATURE   0x89ABCDEFu
#define OFF_CHECKSUM      0x00
#define OFF_SIGNATURE     0x04
#define OFF_FORMAT_VER    0x08
#define OFF_FILE_TYPE     0x0C
#define OFF_DB_TIME       0x10
#define OFF_DB_STATE      0x34
#define OFF_PAGE_SIZE     0xEC
#define OFF_FORMAT_REV    0xE8   /* 参考: format revision(推定)。確証は今後 */

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

static const char *db_state_str(uint32_t s) {
    switch (s) {
        case 1: return "Just created";
        case 2: return "Dirty shutdown";
        case 3: return "Clean shutdown";
        case 4: return "Being converted";
        case 5: return "Force detach";
        default: return "Unknown";
    }
}

/* ESE の "古い" XOR-ECC チェックサム: ページ全体を 4バイト語で XOR し、
 * 先頭4バイト(格納チェックサム)を除いた値が格納値と一致するはず。
 * ※ 新しい ECC チェックサムのページもあるため、ヘッダページの簡易検証に留める。 */
static uint32_t ese_xor_checksum(const uint8_t *page, size_t page_size) {
    uint32_t x = 0x89ABCDEFu;           /* ヘッダページの XOR 種(経験則) */
    for (size_t i = 4; i + 4 <= page_size; i += 4)
        x ^= rd_le32(page + i);
    return x;
}

/* ---- ESE ページ構造(実データ SRUDB.dat で確認) ----
 * ページヘッダ40バイト:
 *   0x00 XOR checksum(4)   0x04 ECC checksum(4)   0x08 dbtime(8)
 *   0x10 previous page(4)  0x14 next page(4)       0x18 FDP(4) ← 所属するツリーの根ページ
 *   0x1C available_data_size(2)   0x1E available_uncommitted(2)
 *   0x20 available_data_offset(2) 0x22 available_page_tag(2) ← タグ数
 *   0x24 page_flags(4)
 * ページデータは 0x28 から前方へ、タグ配列はページ末尾から後方へ(各4バイト)。
 * タグ = { uint16 value_size, uint16 value_offset }(各 下位13bit=実値、上位3bit=フラグ)。 */
#define PGHDR_SIZE 0x28

/* page_flags */
#define PF_ROOT        0x00000001u
#define PF_LEAF        0x00000002u
#define PF_PARENT      0x00000004u
#define PF_EMPTY       0x00000008u
#define PF_SPACE_TREE  0x00000010u
#define PF_INDEX       0x00000020u
#define PF_LONG_VALUE  0x00000040u
#define PF_NEW_RECORD  0x00000400u
#define PF_SCRUBBED    0x00000800u
#define PF_NEW_CHECKSUM 0x00002000u

typedef struct {
    uint64_t dbtime;
    uint32_t prev_page, next_page, fdp;
    uint16_t avail_size, avail_offset, tag_count;
    uint32_t flags;
} PageHeader;

static void parse_page_header(const uint8_t *pg, uint32_t page_size, PageHeader *h) {
    h->dbtime       = rd_le64(pg + 0x08);
    h->prev_page    = rd_le32(pg + 0x10);
    h->next_page    = rd_le32(pg + 0x14);
    h->fdp          = rd_le32(pg + 0x18);
    h->avail_size   = rd_le16(pg + 0x1C);
    h->avail_offset = rd_le16(pg + 0x20);
    /* available_page_tag の上位ビットはフラグ(root/index ページで bit12 等が立つ)。
     * タグ数は物理上限 page_size/4 を超えないので、その幅でマスクする。 */
    h->tag_count    = (uint16_t)(rd_le16(pg + 0x22) & (page_size / 4 - 1));
    h->flags        = rd_le32(pg + 0x24);
}

/* page_flags を短い記号列に(root/leaf/branch/index/lv/space/empty) */
static void page_flags_str(uint32_t f, char *buf, size_t n) {
    buf[0] = '\0';
    #define ADD(s) do { if (buf[0]) strncat(buf,"+",n-strlen(buf)-1); \
                        strncat(buf,s,n-strlen(buf)-1); } while(0)
    if (f & PF_ROOT)       ADD("root");
    if (f & PF_LEAF)       ADD("leaf"); else if (!(f & PF_EMPTY)) ADD("branch");
    if (f & PF_PARENT)     ADD("parent");
    if (f & PF_EMPTY)      ADD("empty");
    if (f & PF_SPACE_TREE) ADD("space");
    if (f & PF_INDEX)      ADD("index");
    if (f & PF_LONG_VALUE) ADD("longvalue");
    if (buf[0] == '\0')    ADD("(none)");
    #undef ADD
}

/* 論理ページ P のファイルオフセット = (P+1)*page_size
 * (ブロック0=ヘッダ, ブロック1=シャドウ, 以降が論理ページ1,2,…) */
static int read_logical_page(FILE *fp, uint32_t page_size, uint32_t p, uint8_t *buf) {
    long off = (long)(p + 1) * page_size;
    if (fseek(fp, off, SEEK_SET) != 0) return -1;
    if (fread(buf, 1, page_size, fp) != page_size) return -1;
    return 0;
}

/* 全論理ページを走査してマップを表示し、種別を集計する */
static void walk_pages(FILE *fp, uint32_t page_size, uint32_t npages) {
    uint8_t *pg = malloc(page_size);
    if (!pg) return;
    unsigned long n_root=0,n_leaf=0,n_branch=0,n_space=0,n_index=0,n_lv=0,n_empty=0;
    unsigned long total_tags=0;

    printf("  %-7s %-8s %-28s %5s %6s %8s %8s\n",
           "page", "FDP", "flags", "tags", "free", "prev", "next");
    printf("  ------------------------------------------------------------------------------\n");
    for (uint32_t p = 1; p <= npages; p++) {
        if (read_logical_page(fp, page_size, p, pg) != 0) break;
        PageHeader h;
        parse_page_header(pg, page_size, &h);
        char fs[64];
        page_flags_str(h.flags, fs, sizeof(fs));

        if (h.flags & PF_ROOT)       n_root++;
        if (h.flags & PF_LEAF)       n_leaf++;
        else if (!(h.flags & PF_EMPTY)) n_branch++;
        if (h.flags & PF_SPACE_TREE) n_space++;
        if (h.flags & PF_INDEX)      n_index++;
        if (h.flags & PF_LONG_VALUE) n_lv++;
        if (h.flags & PF_EMPTY)      n_empty++;
        total_tags += h.tag_count;

        printf("  %-7u %-8u %-28s %5u %6u %8u %8u\n",
               p, h.fdp, fs, h.tag_count, h.avail_size, h.prev_page, h.next_page);
    }
    printf("  ------------------------------------------------------------------------------\n");
    printf("  集計: pages=%u  root=%lu leaf=%lu branch=%lu index=%lu longvalue=%lu space=%lu empty=%lu  tags=%lu\n",
           npages, n_root, n_leaf, n_branch, n_index, n_lv, n_space, n_empty, total_tags);
    free(pg);
}

/* =========================================================================
 *  第3段: カタログ(MSysObjects, FDP=2)の解析
 *  自己記述テーブル。各レコードがテーブル/列/索引を定義する。
 *  リーフタグ = [common_key_size:2][local_key_size:2][local_key][record]
 *  record    = [last_fixed:1][last_var:1][var_off:2][固定データ][null bitmap]
 *              [可変offset配列][可変データ]
 *  固定列(MSysObjects スキーマ): col1 ObjidTable(4)@+4, col2 Type(2)@+8,
 *    col3 Id(4)@+10, col4 Coltyp(4)@+14。Name は可変列128。
 * ========================================================================= */
#define PGTAG_OFF(pg, ps, i, poff, psz) do { \
        size_t _b = (ps) - 4u * ((i) + 1u); \
        *(psz) = (uint16_t)(rd_le16((pg) + _b)     & 0x1FFF); \
        *(poff)= (uint16_t)(rd_le16((pg) + _b + 2) & 0x1FFF); \
    } while (0)

/* JET カラム型(主要なもの) */
static const char *coltyp_str(uint32_t t) {
    switch (t) {
        case 1:  return "Bit";
        case 2:  return "UByte";
        case 3:  return "Short";
        case 4:  return "Long";
        case 5:  return "Currency";
        case 6:  return "Single";
        case 7:  return "Double";
        case 8:  return "DateTime";
        case 9:  return "Binary";
        case 10: return "Text";
        case 11: return "LongBinary";
        case 12: return "LongText";
        case 14: return "ULong";
        case 15: return "LongLong";
        case 16: return "GUID";
        case 17: return "UShort";
        default: return "?";
    }
}

/* SRUM の主要テーブル(GUID→用途) */
static const char *srum_table_note(const char *name) {
    struct { const char *guid, *note; } M[] = {
        { "{973F5D5C-1D90-4944-BE8E-24B94231A174}", "Network Data Usage (送受信バイト=exfil)" },
        { "{D10CA2FE-6FCF-4F6D-848E-B2E99266FA89}", "Application Resource Usage" },
        { "{DD6636C4-8929-4683-974E-22C046A43763}", "Network Connectivity" },
        { "{FEE4E14F-02A9-4550-B5CE-5FA2DA202E37}", "Energy Usage" },
        { "{D10CA2FE-6FCF-4F6D-848E-B2E99266FA86}", "Push Notifications" },
        { "SruDbIdMapTable", "IdIndex -> アプリ/SID の対応表" },
        { NULL, NULL }
    };
    for (int i = 0; M[i].guid; i++)
        if (strcmp(M[i].guid, name) == 0) return M[i].note;
    return NULL;
}

typedef struct { uint32_t objid, id, coltyp; int type; char name[128]; } CatRec;

/* 1レコードを解析。成功で1、無効で0。 */
static int parse_catalog_record(const uint8_t *d, size_t dlen, CatRec *out) {
    if (dlen < 8) return 0;
    uint16_t local_key = rd_le16(d + 2);
    size_t ro = 4u + local_key;              /* record の開始 */
    if (ro + 18 > dlen) return 0;
    const uint8_t *rec = d + ro;
    size_t reclen = dlen - ro;
    uint8_t  last_var = rec[1];
    uint16_t var_off  = rd_le16(rec + 2);
    out->objid  = rd_le32(rec + 4);
    out->type   = rd_le16(rec + 8);
    out->id     = rd_le32(rec + 10);
    out->coltyp = rd_le32(rec + 14);
    out->name[0] = '\0';
    /* Name = 可変列128(最初の可変列)。可変offset配列の先頭 = col128 のデータ長。 */
    if (last_var >= 128 && (size_t)var_off + 2 <= reclen) {
        uint32_t nvar = (uint32_t)last_var - 128 + 1;
        size_t vstart = (size_t)var_off + 2u * nvar;        /* 可変データ領域の先頭 */
        size_t len0   = (size_t)(rd_le16(rec + var_off) & 0x7FFF); /* col128 の長さ */
        if (vstart + len0 <= reclen) {
            size_t n = len0; if (n > sizeof(out->name) - 1) n = sizeof(out->name) - 1;
            memcpy(out->name, rec + vstart, n); out->name[n] = '\0';
        }
    }
    return 1;
}

/* FDP=2 の全リーフページから、テーブル(Type=1)と列(Type=2)を集めて表示 */
static void walk_catalog(FILE *fp, uint32_t page_size, uint32_t npages) {
    uint8_t *pg = malloc(page_size);
    CatRec *recs = NULL; size_t nrec = 0, cap = 0;
    if (!pg) return;
    for (uint32_t p = 1; p <= npages; p++) {
        if (read_logical_page(fp, page_size, p, pg) != 0) break;
        uint32_t fdp   = rd_le32(pg + 0x18);
        uint32_t flags = rd_le32(pg + 0x24);
        if (fdp != 2 || !(flags & PF_LEAF)) continue;      /* カタログのリーフだけ */
        uint16_t tagc = (uint16_t)(rd_le16(pg + 0x22) & (page_size / 4 - 1));
        for (uint16_t i = 1; i < tagc; i++) {               /* tag0 はページ外部ヘッダ */
            uint16_t off, sz;
            PGTAG_OFF(pg, page_size, i, &off, &sz);
            if ((size_t)PGHDR_SIZE + off + sz > page_size) continue;
            CatRec r;
            if (!parse_catalog_record(pg + PGHDR_SIZE + off, sz, &r)) continue;
            if (r.type != 1 && r.type != 2) continue;       /* table / column のみ */
            if (nrec == cap) { cap = cap ? cap * 2 : 256;
                recs = realloc(recs, cap * sizeof(CatRec)); if (!recs) { free(pg); return; } }
            recs[nrec++] = r;
        }
    }
    free(pg);

    /* テーブルごとに列をぶら下げて表示 */
    printf("  %-5s %-40s %s\n", "FDP", "テーブル名", "用途");
    printf("  --------------------------------------------------------------------------------\n");
    for (size_t i = 0; i < nrec; i++) {
        if (recs[i].type != 1) continue;                    /* table */
        const char *note = srum_table_note(recs[i].name);
        printf("  %-5u %-40s %s\n", recs[i].id, recs[i].name, note ? note : "");
        /* その objid を親に持つ列(Type=2)を列挙 */
        for (size_t j = 0; j < nrec; j++) {
            if (recs[j].type == 2 && recs[j].objid == recs[i].id)
                printf("        col %-3u %-14s %s\n", recs[j].id, coltyp_str(recs[j].coltyp), recs[j].name);
        }
    }
    printf("  --------------------------------------------------------------------------------\n");
    free(recs);
}

/* =========================================================================
 *  第4段: SruDbIdMapTable(FDP=8) ― IdIndex -> アプリ名/SID
 *  列: IdType(UByte)@rec+4, IdIndex(Long)@rec+5, IdBlob(LongBinary=タグ付き列256)
 *  IdType==3 は SID(バイナリ)、それ以外はアプリ名(UTF-16LE 文字列)。
 *  タグ付きデータは offset の 0x4000 ビットが立つと先頭に1バイトのフラグが付く。
 * ========================================================================= */

/* UTF-16LE -> UTF-8(簡易。ASCII中心のアプリ名向け) */
static void u16_to_u8(const uint8_t *s, size_t nbytes, char *out, size_t outsz) {
    size_t j = 0;
    for (size_t i = 0; i + 1 < nbytes && j + 4 < outsz; i += 2) {
        uint16_t w = (uint16_t)(s[i] | (s[i+1] << 8));
        if (w == 0) break;
        if (w < 0x80) out[j++] = (char)w;
        else if (w < 0x800) { out[j++]=(char)(0xC0|(w>>6)); out[j++]=(char)(0x80|(w&0x3F)); }
        else { out[j++]=(char)(0xE0|(w>>12)); out[j++]=(char)(0x80|((w>>6)&0x3F)); out[j++]=(char)(0x80|(w&0x3F)); }
    }
    out[j] = '\0';
}

/* バイナリ SID -> "S-1-5-..." */
static void sid_to_str(const uint8_t *b, size_t n, char *out, size_t outsz) {
    if (n < 8) { snprintf(out, outsz, "(bad SID)"); return; }
    uint8_t rev = b[0], cnt = b[1];
    uint64_t auth = 0;
    for (int i = 0; i < 6; i++) auth = (auth << 8) | b[2 + i];  /* big-endian */
    int off = snprintf(out, outsz, "S-%u-%llu", rev, (unsigned long long)auth);
    for (uint8_t i = 0; i < cnt && (size_t)(8 + i*4 + 4) <= n; i++) {
        uint32_t sub = rd_le32(b + 8 + i*4);
        off += snprintf(out + off, (off < (int)outsz) ? outsz - off : 0, "-%u", sub);
    }
}

/* FDP=8 の全リーフから IdIndex -> 識別子 を表示 */
static void walk_idmap(FILE *fp, uint32_t page_size, uint32_t npages) {
    uint8_t *pg = malloc(page_size);
    if (!pg) return;
    unsigned long n_app = 0, n_sid = 0;
    printf("  %-10s %-6s %s\n", "IdIndex", "Type", "識別子 (アプリ名 / SID)");
    printf("  ------------------------------------------------------------------------\n");
    for (uint32_t p = 1; p <= npages; p++) {
        if (read_logical_page(fp, page_size, p, pg) != 0) break;
        if (rd_le32(pg + 0x18) != 8 || !(rd_le32(pg + 0x24) & PF_LEAF)) continue;
        uint16_t tagc = (uint16_t)(rd_le16(pg + 0x22) & (page_size / 4 - 1));
        for (uint16_t i = 1; i < tagc; i++) {
            uint16_t off, sz; PGTAG_OFF(pg, page_size, i, &off, &sz);
            if ((size_t)PGHDR_SIZE + off + sz > page_size) continue;
            const uint8_t *d = pg + PGHDR_SIZE + off;
            uint16_t local_key = rd_le16(d + 2);
            size_t ro = 4u + local_key;
            if (ro + 10 > sz) continue;
            const uint8_t *rec = d + ro; size_t reclen = sz - ro;
            uint16_t voff = rd_le16(rec + 2);
            uint8_t  idtype = rec[4];
            uint32_t idindex = rd_le32(rec + 5);
            /* タグ付き列256(IdBlob)を探す */
            if ((size_t)voff + 4 > reclen) continue;
            uint16_t tid  = rd_le16(rec + voff);
            uint16_t toff = rd_le16(rec + voff + 2);
            if (tid != 256) continue;
            int has_flags = (toff & 0x4000) ? 1 : 0;
            size_t blob_off = (size_t)voff + (toff & 0x1FFF) + has_flags;
            if (blob_off > reclen) continue;
            const uint8_t *blob = rec + blob_off; size_t bn = reclen - blob_off;
            char ident[512];
            if (idtype == 3) { sid_to_str(blob, bn, ident, sizeof(ident)); n_sid++; }
            else             { u16_to_u8(blob, bn, ident, sizeof(ident)); n_app++; }
            printf("  %-10u %-6u %s\n", idindex, idtype, ident);
        }
    }
    printf("  ------------------------------------------------------------------------\n");
    printf("  集計: app=%lu  sid=%lu\n", n_app, n_sid);
    free(pg);
}

/* =========================================================================
 *  第5段: Network Data Usage {973F5D5C-...}(FDP=30) -> CSV
 *  固定列: AutoIncId@+4(4) TimeStamp@+8(DateTime=OLE日付double,8) AppId@+16(4)
 *          UserId@+20(4) ... BytesSent@+40(8) BytesRecvd@+48(8)
 *  AppId/UserId は SruDbIdMapTable で解決。TimeStamp は OLE日付->ISO。
 * ========================================================================= */

/* IdIndex -> 識別子 のメモリ表 */
typedef struct { char **name; uint32_t cap; } IdMap;
static const char *idmap_get(const IdMap *m, uint32_t idx) {
    return (idx < m->cap && m->name[idx]) ? m->name[idx] : NULL;
}
static void idmap_set(IdMap *m, uint32_t idx, const char *s) {
    if (idx >= m->cap) {
        uint32_t nc = m->cap ? m->cap : 256; while (nc <= idx) nc *= 2;
        m->name = realloc(m->name, nc * sizeof(char *));
        for (uint32_t k = m->cap; k < nc; k++) m->name[k] = NULL;
        m->cap = nc;
    }
    free(m->name[idx]); m->name[idx] = strdup(s);
}
static void idmap_free(IdMap *m) {
    for (uint32_t k = 0; k < m->cap; k++) free(m->name[k]);
    free(m->name); m->name = NULL; m->cap = 0;
}

/* SruDbIdMapTable(FDP=8) をメモリに読み込む(walk_idmap と同じ解析を格納) */
static void build_idmap(FILE *fp, uint32_t page_size, uint32_t npages, IdMap *m) {
    uint8_t *pg = malloc(page_size);
    if (!pg) return;
    for (uint32_t p = 1; p <= npages; p++) {
        if (read_logical_page(fp, page_size, p, pg) != 0) break;
        if (rd_le32(pg + 0x18) != 8 || !(rd_le32(pg + 0x24) & PF_LEAF)) continue;
        uint16_t tagc = (uint16_t)(rd_le16(pg + 0x22) & (page_size / 4 - 1));
        for (uint16_t i = 1; i < tagc; i++) {
            uint16_t off, sz; PGTAG_OFF(pg, page_size, i, &off, &sz);
            if ((size_t)PGHDR_SIZE + off + sz > page_size) continue;
            const uint8_t *d = pg + PGHDR_SIZE + off;
            size_t ro = 4u + rd_le16(d + 2);
            if (ro + 10 > sz) continue;
            const uint8_t *rec = d + ro; size_t reclen = sz - ro;
            uint16_t voff = rd_le16(rec + 2);
            uint8_t idtype = rec[4]; uint32_t idindex = rd_le32(rec + 5);
            if ((size_t)voff + 4 > reclen) continue;
            if (rd_le16(rec + voff) != 256) continue;
            uint16_t toff = rd_le16(rec + voff + 2);
            size_t blob_off = (size_t)voff + (toff & 0x1FFF) + ((toff & 0x4000) ? 1 : 0);
            if (blob_off > reclen) continue;
            const uint8_t *blob = rec + blob_off; size_t bn = reclen - blob_off;
            char ident[512];
            if (idtype == 3) sid_to_str(blob, bn, ident, sizeof(ident));
            else             u16_to_u8(blob, bn, ident, sizeof(ident));
            idmap_set(m, idindex, ident);
        }
    }
    free(pg);
}

/* OLE automation date(double, 1899-12-30 起点) -> ISO8601(UTC) */
/* OLE オートメーション日付(double) -> ISO8601。SRUM の時刻は UTC なので gmtime で
   変換し、末尾 Z を付ける(現地時間は呼び出し側で時差を足す。JST=UTC+9)。 */
static void ole_to_iso(double ole, char *out, size_t n) {
    if (ole == 0.0) { if (n) out[0] = '\0'; return; }
    double days = ole - 25569.0;                /* 1899-12-30 -> 1970-01-01 = 25569日 */
    time_t t = (time_t)(days * 86400.0 + (days >= 0 ? 0.5 : -0.5));
    struct tm tmv;
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    strftime(out, n, "%Y-%m-%dT%H:%M:%SZ", &tmv);
}

/* Network Data Usage(FDP=30) を抽出して CSV 出力
   full=0: アプリ別の行だけ。SRUM が各スナップショットに1本だけ書く「総量(集計)行」
           (AppId=1/UserId=2 の予約値。IdMap に実体なし=採番は3始まり)は除外する。
           総量行は値が巨大でアプリ名も無いため、既定の調査ビューでは紛れになるからだ。
   full=1(--full): 総量行も #1/#2 として含める。 */
static void walk_netdata(FILE *fp, uint32_t page_size, uint32_t npages,
                         const IdMap *m, int full) {
    uint8_t *pg = malloc(page_size);
    if (!pg) return;
    unsigned long rows = 0, skipped = 0;
    printf("timestamp,app,user,bytes_sent,bytes_recvd\n");
    for (uint32_t p = 1; p <= npages; p++) {
        if (read_logical_page(fp, page_size, p, pg) != 0) break;
        if (rd_le32(pg + 0x18) != 30 || !(rd_le32(pg + 0x24) & PF_LEAF)) continue;
        uint16_t tagc = (uint16_t)(rd_le16(pg + 0x22) & (page_size / 4 - 1));
        for (uint16_t i = 1; i < tagc; i++) {
            uint16_t off, sz; PGTAG_OFF(pg, page_size, i, &off, &sz);
            if ((size_t)PGHDR_SIZE + off + sz > page_size) continue;
            const uint8_t *d = pg + PGHDR_SIZE + off;
            size_t ro = 4u + rd_le16(d + 2);
            if (ro + 56 > sz) continue;               /* BytesRecvd@48 + 8 まで必要 */
            const uint8_t *rec = d + ro;
            if (rec[0] < 9) continue;                 /* last_fixed: col9まで要る */
            double ts; memcpy(&ts, rec + 8, 8);
            uint32_t appid  = rd_le32(rec + 16);
            uint32_t userid = rd_le32(rec + 20);
            uint64_t sent   = rd_le64(rec + 40);
            uint64_t recv   = rd_le64(rec + 48);
            /* 総量行(AppId=1)は既定で除外。--full のときだけ出す。 */
            if (appid == 1 && !full) { skipped++; continue; }
            char tsb[32]; ole_to_iso(ts, tsb, sizeof(tsb));
            const char *app = idmap_get(m, appid);
            const char *usr = idmap_get(m, userid);
            /* IdMap に無い参照は空にせず #<id> と残す(総量行の #1/#2 や、万一の採り損ね)。 */
            char appbuf[24], usrbuf[24];
            if (!app) { snprintf(appbuf, sizeof appbuf, "#%u", appid); app = appbuf; }
            if (!usr) { snprintf(usrbuf, sizeof usrbuf, "#%u", userid); usr = usrbuf; }
            printf("%s,\"%s\",\"%s\",%llu,%llu\n", tsb, app, usr,
                   (unsigned long long)sent, (unsigned long long)recv);
            rows++;
        }
    }
    if (skipped) fprintf(stderr, "# %lu rows (総量行 %lu 本を除外。--full で表示)\n", rows, skipped);
    else         fprintf(stderr, "# %lu rows\n", rows);
    free(pg);
}

int main(int argc, char **argv) {
    int do_pages = 0, do_catalog = 0, do_idmap = 0, do_netdata = 0, do_full = 0;
    const char *path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--pages") == 0) do_pages = 1;
        else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--catalog") == 0) do_catalog = 1;
        else if (strcmp(argv[i], "-m") == 0 || strcmp(argv[i], "--idmap") == 0) do_idmap = 1;
        else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--netdata") == 0) do_netdata = 1;
        else if (strcmp(argv[i], "--full") == 0) do_full = 1;
        else if (argv[i][0] == '-') { fprintf(stderr, "unknown option: %s\n", argv[i]); return 2; }
        else path = argv[i];
    }
    if (!path) {
        fprintf(stderr, "Usage: %s [-p|-c|-m|-n [--full]] SRUDB.dat\n", argv[0]);
        return 2;
    }
    argv[1] = (char *)path; /* 下流の既存コードが argv[1] を使うため */
    FILE *fp = fopen(argv[1], "rb");
    if (!fp) { perror("fopen"); return 1; }

    /* まず先頭 4096 バイトを読み、page_size を確定してから必要なら読み直す */
    uint8_t hdr[4096];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fprintf(stderr, "Error: file too small for an ESE header\n");
        fclose(fp); return 1;
    }

    uint32_t sig = rd_le32(hdr + OFF_SIGNATURE);
    if (sig != ESE_SIGNATURE) {
        fprintf(stderr, "Error: not an ESE database (signature=0x%08x, want 0x%08x)\n",
                sig, ESE_SIGNATURE);
        fclose(fp); return 1;
    }

    uint32_t stored_cksum = rd_le32(hdr + OFF_CHECKSUM);
    uint32_t fmt_ver   = rd_le32(hdr + OFF_FORMAT_VER);
    uint32_t fmt_rev   = rd_le32(hdr + OFF_FORMAT_REV);
    uint32_t file_type = rd_le32(hdr + OFF_FILE_TYPE);
    uint64_t db_time   = rd_le64(hdr + OFF_DB_TIME);
    uint32_t db_state  = rd_le32(hdr + OFF_DB_STATE);
    uint32_t page_size = rd_le32(hdr + OFF_PAGE_SIZE);

    /* ファイルサイズと論理ページ数(全ブロック数 - ヘッダ2ブロック) */
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    long total_blocks = (page_size > 0) ? (fsize / page_size) : 0;
    long npages = (total_blocks >= 2) ? total_blocks - 2 : 0;

    uint32_t calc_cksum = ese_xor_checksum(hdr, page_size ? page_size : 4096);

    if (page_size == 0) { fclose(fp); return 1; }

    /* -n(CSV) は標準出力をCSVだけにするため、ヘッダ装飾を出さない */
    if (do_netdata) {
        IdMap m = { NULL, 0 };
        build_idmap(fp, page_size, (uint32_t)npages, &m);
        walk_netdata(fp, page_size, (uint32_t)npages, &m, do_full);
        idmap_free(&m);
        fclose(fp);
        return 0;
    }

    printf("==========================================================\n");
    printf("  SRUDB (ESE) Header : %s\n", argv[1]);
    printf("==========================================================\n");
    printf("  Signature        : 0x%08x %s\n", sig, sig == ESE_SIGNATURE ? "(ESE)" : "");
    printf("  Format Version    : 0x%x (%u)\n", fmt_ver, fmt_ver);
    printf("  Format Revision   : %u\n", fmt_rev);
    printf("  File Type         : %u (%s)\n", file_type,
           file_type == 0 ? "database" : file_type == 1 ? "streaming" : "?");
    printf("  Page Size         : %u bytes\n", page_size);
    printf("  Database State    : %u (%s)\n", db_state, db_state_str(db_state));
    printf("  Database Time      : 0x%016llx\n", (unsigned long long)db_time);
    printf("  Checksum (stored)  : 0x%08x\n", stored_cksum);
    printf("  Checksum (xor-calc): 0x%08x %s\n", calc_cksum,
           calc_cksum == stored_cksum ? "(match)" : "(differ - 要確認)");
    printf("  File Size          : %ld bytes (%ld blocks, logical pages 1..%ld @ %u)\n",
           fsize, total_blocks, npages, page_size ? page_size : 4096);
    printf("\n");

    if (do_pages) {
        printf("---- ページ走査 (-p) ----\n");
        walk_pages(fp, page_size, (uint32_t)npages);
    }
    if (do_catalog) {
        printf("---- カタログ MSysObjects (-c) ----\n");
        walk_catalog(fp, page_size, (uint32_t)npages);
    }
    if (do_idmap) {
        printf("---- SruDbIdMapTable (-m) ----\n");
        walk_idmap(fp, page_size, (uint32_t)npages);
    }
    if (!do_pages && !do_catalog && !do_idmap) {
        printf("  (-p ページ走査 / -c カタログ / -m IdMap / -n Network Data Usage(CSV))\n");
    }

    fclose(fp);
    return 0;
}
