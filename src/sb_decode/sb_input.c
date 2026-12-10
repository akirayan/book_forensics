/*
 * sb_input.c
 *
 * regf_decode の出力（`-f -p <BagMRU>` のテキスト）を読み、BagMRU のノード表を作る。
 * これが sb_decode の「第1段」入口＝旧来の自前ハイブ解析（cell_ptr/find_key 等）の代替。
 *
 * 入力の行形式（regf_decode）:
 *   <keypath>|KEY|<ISO8601>                  … キー（nk）。時刻＝MRU Time
 *   <keypath>/<name>|REG_BINARY|XX XX …      … 値（vk）。name が数字なら PIDL
 *   <keypath>/<name>|REG_DWORD|0xN (N)       … 値（NodeSlot 等。本層では未使用）
 */

#define _POSIX_C_SOURCE 200809L   /* getline */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "sb_input.h"

void sb_table_init(sb_table_t *t)
{
    t->head = NULL;
    t->bagmru_root = NULL;
    t->truncated = 0;
}

/* keypath でノードを検索（線形）。 */
sb_node_t *sb_lookup(const sb_table_t *t, const char *keypath)
{
    for (sb_node_t *n = t->head; n; n = n->next)
        if (strcmp(n->keypath, keypath) == 0) return n;
    return NULL;
}

/* keypath のノードを取得。無ければ作る。 */
static sb_node_t *node_get(sb_table_t *t, const char *keypath)
{
    sb_node_t *n = sb_lookup(t, keypath);
    if (n) return n;
    n = calloc(1, sizeof(*n));
    if (!n) return NULL;
    n->keypath = strdup(keypath);
    n->next = t->head;
    t->head = n;

    /* BagMRU ルート判定: basename == "BagMRU" */
    const char *base = strrchr(keypath, '/');
    base = base ? base + 1 : keypath;
    if (!t->bagmru_root && strcmp(base, "BagMRU") == 0)
        t->bagmru_root = strdup(keypath);
    return n;
}

/* "XX XX XX ..." を bytes に。戻り値=バイト数、*out に malloc して格納。 */
static uint32_t parse_hex_bytes(const char *s, uint8_t **out)
{
    /* まずバイト数を数える（2桁 hex の塊） */
    uint32_t count = 0;
    const char *p = s;
    while (*p) {
        while (*p == ' ') p++;
        if (!isxdigit((unsigned char)p[0]) || !isxdigit((unsigned char)p[1])) break;
        count++;
        p += 2;
    }
    if (count == 0) { *out = NULL; return 0; }

    uint8_t *buf = malloc(count);
    if (!buf) { *out = NULL; return 0; }
    p = s;
    for (uint32_t i = 0; i < count; i++) {
        while (*p == ' ') p++;
        unsigned v;
        sscanf(p, "%2x", &v);
        buf[i] = (uint8_t)v;
        p += 2;
    }
    *out = buf;
    return count;
}

/* 値を node に末尾追加。 */
static void node_add_value(sb_node_t *n, const char *name,
                           uint8_t *data, uint32_t len)
{
    sb_value_t *v = calloc(1, sizeof(*v));
    if (!v) return;
    v->name = strdup(name);
    v->data = data;
    v->data_len = len;
    if (n->vtail) n->vtail->next = v; else n->values = v;
    n->vtail = v;
}

int sb_load(sb_table_t *t, FILE *fp)
{
    char *line = NULL;
    size_t cap = 0;
    ssize_t len;

    while ((len = getline(&line, &cap, fp)) != -1) {
        /* 改行除去 */
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r'))
            line[--len] = '\0';
        if (len == 0) continue;

        /* path | type | data に分割（左から2つの '|'） */
        char *p1 = strchr(line, '|');
        if (!p1) continue;
        char *p2 = strchr(p1 + 1, '|');
        if (!p2) continue;
        *p1 = '\0'; *p2 = '\0';
        const char *path = line;
        const char *type = p1 + 1;
        const char *data = p2 + 1;

        if (strcmp(type, "KEY") == 0) {
            sb_node_t *n = node_get(t, path);
            if (n && !n->mru_time) n->mru_time = strdup(data);
            continue;
        }

        /* 値行: path = "<parent>/<name>" を最後の '/' で分割 */
        char *slash = strrchr((char *)path, '/');
        if (!slash || slash == path) continue;
        *slash = '\0';
        const char *parent = path;
        const char *vname  = slash + 1;

        sb_node_t *n = node_get(t, parent);
        if (!n) continue;

        /* -f 無しの切り詰め検出 */
        if (strstr(data, "...[")) t->truncated = 1;

        uint8_t *bytes = NULL;
        uint32_t nb = 0;
        if (strncmp(type, "REG_BINARY", 10) == 0 || strstr(type, "BINARY"))
            nb = parse_hex_bytes(data, &bytes);
        node_add_value(n, vname, bytes, nb);
    }
    free(line);
    return 0;
}

void sb_table_free(sb_table_t *t)
{
    sb_node_t *n = t->head;
    while (n) {
        sb_node_t *nn = n->next;
        sb_value_t *v = n->values;
        while (v) { sb_value_t *vn = v->next; free(v->name); free(v->data); free(v); v = vn; }
        free(n->keypath); free(n->mru_time); free(n);
        n = nn;
    }
    free(t->bagmru_root);
    t->head = NULL; t->bagmru_root = NULL;
}
