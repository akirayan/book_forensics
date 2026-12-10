/* sb_main.h — sb_decode 共通定数・グローバル */

#if !defined( SB_MAIN_H )
#define SB_MAIN_H

#include <stdint.h>

#define MAX_PATH_LEN   1024
#define MAX_DEPTH      32

/* CLI フラグ（main.c で定義） */
extern int g_verbose;     /* -v */
extern int g_dump_type;   /* -t TYPE（-1=全type） */

#endif /* !defined( SB_MAIN_H ) */
