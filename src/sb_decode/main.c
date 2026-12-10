/*
 * main.c — sb_decode（ShellBags パーサ、第2段）
 *
 * regf_decode の出力を標準入力（または引数のファイル名）で受け取り、BagMRU ツリーを
 * 復元して Shell Item をデコードし、CSV を出力する。
 *
 * 使い方:
 *   regf_decode -f -p "/ROOT/Software/Microsoft/Windows/Shell/BagMRU" NTUSER.DAT | sb_decode
 *   sb_decode <regf_output.txt>                 # パイプの代わりにファイル名を直接渡す
 *
 *   [FILE]          regf_decode 出力をこのファイルから読む（既定: 標準入力）
 *   --source LABEL  CSV の source 列を明示指定
 *                   （既定: BagMRU パスから NTUSER / UsrClass を自動判定）
 *   --header        CSV ヘッダ行を出す
 *   -v              詳細（Shell Item の hex ダンプを stderr へ）
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "sb_main.h"
#include "sb_item.h"
#include "sb_input.h"

int g_verbose   = 0;
int g_dump_type = -1;

static const char *g_source = "";
static int g_source_set = 0;   /* --source で明示指定されたか（未指定なら自動判定） */

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: regf_decode -f -p <BagMRU> <hive> | %s [--source LABEL] [--header] [-v]\n"
        "       %s <regf_output.txt> [--source LABEL] [--header]\n",
        prog, prog);
}

/* vname が数字のみか */
static int is_numeric(const char *s)
{
    if (!*s) return 0;
    for (const char *p = s; *p; p++)
        if (*p < '0' || *p > '9') return 0;
    return 1;
}

/* data 内に "1SPS" シグネチャ（AutoList/Serialized Property Store）があるか */
static int has_1sps(const uint8_t *data, uint32_t len)
{
    if (len <= 0x1A) return 0;
    for (uint32_t x = 2; x + 4 <= len; x++)
        if (memcmp(data + x, "1SPS", 4) == 0) return 1;
    return 0;
}

static void walk(const sb_table_t *t, const sb_node_t *node,
                 const char *decoded_path, const char *bagmru_path, int depth)
{
    if (!node || depth > MAX_DEPTH) return;

    for (sb_value_t *v = node->values; v; v = v->next) {
        if (!is_numeric(v->name)) continue;             /* 数字値名のみ＝PIDL */
        const uint8_t *data = v->data;
        uint32_t len = v->data_len;
        if (!data || len < 3) continue;

        char child_key[MAX_PATH_LEN];
        snprintf(child_key, sizeof(child_key), "%s/%s", node->keypath, v->name);

        char new_bagmru[MAX_PATH_LEN];
        if (bagmru_path[0] == '\0')
            snprintf(new_bagmru, sizeof(new_bagmru), "Desktop\\%s", v->name);
        else
            snprintf(new_bagmru, sizeof(new_bagmru), "%s\\%s", bagmru_path, v->name);

        /* type=0x00 かつ 1SPS: CSV は飛ばしてサブキーのみ走査 */
        if (data[2] == 0x00) {
            if (has_1sps(data, len))
                walk(t, sb_lookup(t, child_key), decoded_path, new_bagmru, depth + 1);
            continue;
        }

        char item_name[512] = "";
        char item_mod[64] = "N/A", item_ac[64] = "N/A";
        char item_cr[64] = "N/A", item_mf[32] = "N/A";
        int decoded = decode_shell_item(data, (uint16_t)len,
                                        item_name, sizeof(item_name),
                                        item_mod,  sizeof(item_mod),
                                        item_ac,   sizeof(item_ac),
                                        item_cr,   sizeof(item_cr),
                                        item_mf,   sizeof(item_mf));
        if (!decoded || item_name[0] == '\0') continue;

        char new_decoded[MAX_PATH_LEN];
        size_t dp_len = strlen(decoded_path);
        /* 区切り '\' は、親が既に '\' で終わる（ドライブ "C:\"）か、子が '\' で始まる
         * （UNC "\\host\share"）ときは足さない。二重・三重バックスラッシュを防ぐ。 */
        if (dp_len == 0)
            snprintf(new_decoded, sizeof(new_decoded), "%s", item_name);
        else if (decoded_path[dp_len - 1] == '\\' || item_name[0] == '\\')
            snprintf(new_decoded, sizeof(new_decoded), "%s%s", decoded_path, item_name);
        else
            snprintf(new_decoded, sizeof(new_decoded), "%s\\%s", decoded_path, item_name);

        if (g_verbose) {
            fprintf(stderr, "# [%s] vname=%s type=0x%02X -> %s\n",
                    g_source, v->name, data[2], item_name);
            dump_shell_item(g_source, v->name, data, (uint16_t)len);
        }

        const char *mru = node->mru_time ? node->mru_time : "N/A";
        emit_csv(mru, item_ac, item_mod, item_cr, item_mf,
                 g_source, new_decoded, new_bagmru);

        walk(t, sb_lookup(t, child_key), new_decoded, new_bagmru, depth + 1);
    }
}

int main(int argc, char *argv[])
{
    const char *infile = NULL;
    int header = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) {
            g_verbose = 1;
        } else if (!strcmp(argv[i], "--source") && i + 1 < argc) {
            g_source = argv[++i];
            g_source_set = 1;
        } else if (!strcmp(argv[i], "--header")) {
            header = 1;
        } else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage(argv[0]);
            return 1;
        } else if (argv[i][0] != '-' && !infile) {
            infile = argv[i];            /* 位置引数＝入力ファイル名 */
        } else {
            fprintf(stderr, "unknown arg: %s\n", argv[i]);
            return 1;
        }
    }

    /* パイプもファイル名も無い（端末に直結）なら使い方を出して終わる */
    if (!infile && isatty(fileno(stdin))) {
        usage(argv[0]);
        return 1;
    }

    FILE *fp = stdin;
    if (infile) {
        fp = fopen(infile, "r");
        if (!fp) { perror(infile); return 1; }
    }

    sb_table_t t;
    sb_table_init(&t);
    sb_load(&t, fp);
    if (infile) fclose(fp);

    /* 入力が空（パイプに何も来なかった等）＝1行も解析できなかったら使い方を出す */
    if (!t.head) {
        usage(argv[0]);
        sb_table_free(&t);
        return 1;
    }

    if (t.truncated)
        fprintf(stderr,
            "# warning: 値が切り詰められています。regf_decode は -f 付きで実行してください。\n");

    if (!t.bagmru_root) {
        fprintf(stderr, "# error: BagMRU ルートが入力に見つかりません（-p で BagMRU を指定したか確認）。\n");
        sb_table_free(&t);
        return 1;
    }

    /* --source 未指定なら BagMRU のキーパスから NTUSER / UsrClass を自動判定する。
     * UsrClass は "<SID>_Classes/Local Settings/..." 配下、NTUSER は "/ROOT/Software/..." 配下。 */
    if (!g_source_set) {
        if (strstr(t.bagmru_root, "_Classes") || strstr(t.bagmru_root, "Local Settings"))
            g_source = "UsrClass";
        else
            g_source = "NTUSER";
    }

    if (header)
        printf("mru_time,accessed,modified,created,mft_ref,"
               "source,kind,decoded_path,bagmru_path\n");

    walk(&t, sb_lookup(&t, t.bagmru_root), "", "", 0);

    sb_table_free(&t);
    return 0;
}
