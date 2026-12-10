/*
 * main.c — sb_decode（ShellBags パーサ、第2段）
 *
 * regf_decode の出力を標準入力（または -i FILE）で受け取り、BagMRU ツリーを
 * 復元して Shell Item をデコードし、CSV を出力する。
 *
 * 使い方:
 *   regf_decode -f -p "/ROOT/Software/Microsoft/Windows/Shell/BagMRU" NTUSER.DAT \
 *     | sb_decode --source NTUSER
 *   regf_decode -f -p "/ROOT/Local Settings/Software/Microsoft/Windows/Shell/BagMRU" UsrClass.DAT \
 *     | sb_decode --source UsrClass
 *
 *   -i FILE        regf_decode 出力をファイルから読む（既定: 標準入力）
 *   --source LABEL CSV の Source 列（既定: ""）
 *   --header       CSV ヘッダ行を出す
 *   -v             詳細（Shell Item の hex ダンプを stderr へ）
 *   -t TYPE        -v 時、指定 type のみダンプ
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sb_main.h"
#include "sb_item.h"
#include "sb_input.h"

int g_verbose   = 0;
int g_dump_type = -1;

static const char *g_source = "";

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
        if (decoded_path[0] == '\0')
            snprintf(new_decoded, sizeof(new_decoded), "%s", item_name);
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
        } else if (!strcmp(argv[i], "-t") && i + 1 < argc) {
            g_dump_type = (int)strtol(argv[++i], NULL, 0);
        } else if (!strcmp(argv[i], "--source") && i + 1 < argc) {
            g_source = argv[++i];
        } else if (!strcmp(argv[i], "-i") && i + 1 < argc) {
            infile = argv[++i];
        } else if (!strcmp(argv[i], "--header")) {
            header = 1;
        } else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            fprintf(stderr,
                "usage: regf_decode -f -p <BagMRU> <hive> | %s [--source LABEL] [-v [-t TYPE]] [--header]\n"
                "       %s -i <regf_output.txt> [--source LABEL]\n", argv[0], argv[0]);
            return 1;
        } else {
            fprintf(stderr, "unknown arg: %s\n", argv[i]);
            return 1;
        }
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

    if (t.truncated)
        fprintf(stderr,
            "# warning: 値が切り詰められています。regf_decode は -f 付きで実行してください。\n");

    if (!t.bagmru_root) {
        fprintf(stderr, "# error: BagMRU ルートが入力に見つかりません（-p で BagMRU を指定したか確認）。\n");
        sb_table_free(&t);
        return 1;
    }

    if (header)
        printf("\"MRU Time\",\"Accessed\",\"Modified\",\"Created\",\"MFT Ref\","
               "\"Source\",\"Kind\",\"Decoded Path\",\"BagMRU Path\"\n");

    walk(&t, sb_lookup(&t, t.bagmru_root), "", "", 0);

    sb_table_free(&t);
    return 0;
}
