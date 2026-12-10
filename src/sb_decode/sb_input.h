/* sb_input.h — regf_decode の出力を読み、BagMRU ノード表を組む（第1段の代替入口） */

#if !defined( SB_INPUT_H )
#define SB_INPUT_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

/* 1つの値（vk 相当）。name は値名（"0","1","MRUListEx",…）、data はバイナリのバイト列。 */
typedef struct sb_value {
    char            *name;
    uint8_t         *data;     /* REG_BINARY のバイト列。非バイナリは NULL */
    uint32_t         data_len;
    struct sb_value *next;     /* 格納順 */
} sb_value_t;

/* 1つのキー（nk 相当）。 */
typedef struct sb_node {
    char            *keypath;  /* regf_decode のフルキーパス（例 /ROOT/.../BagMRU/0） */
    char            *mru_time;  /* KEY 行の時刻（= MRU Time） */
    sb_value_t      *values;   /* 格納順の値リスト */
    sb_value_t      *vtail;    /* 末尾（追加を O(1) に） */
    struct sb_node  *next;
} sb_node_t;

typedef struct {
    sb_node_t *head;
    char      *bagmru_root;    /* BagMRU ルートのキーパス（basename=="BagMRU"） */
    int        truncated;      /* "...[N bytes]" を検出＝-f 無しの疑い */
} sb_table_t;

void       sb_table_init(sb_table_t *t);
int        sb_load(sb_table_t *t, FILE *fp);          /* regf_decode 出力を読む。0=OK */
sb_node_t *sb_lookup(const sb_table_t *t, const char *keypath);
void       sb_table_free(sb_table_t *t);

#endif /* !defined( SB_INPUT_H ) */
