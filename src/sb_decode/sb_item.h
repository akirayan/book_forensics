/* sb_item.h — ShellBags 構造(PIDL)デコード層の公開 API */

#if !defined( SB_ITEM_H )
#define SB_ITEM_H

#include <stdint.h>
#include <stddef.h>

/* Shell Item 1個をデコード。name＋3時刻（modified/accessed/created）＋MFT参照を埋める。
 * 戻り値: デコードできたら 1、できなければ 0。 */
int  decode_shell_item(const uint8_t *item, uint16_t item_size,
                       char *dst,          size_t dst_len,
                       char *modified_out, size_t mod_len,
                       char *accessed_out, size_t ac_len,
                       char *created_out,  size_t cr_len,
                       char *mftref_out,   size_t mf_len);

/* CSV 1行出力。列: MRU/Accessed/Modified/Created/MFT/Source/"ShellBag"/DecodedPath/BagMRUPath */
void emit_csv(const char *mru_time, const char *accessed_time,
              const char *modified_time, const char *created_time,
              const char *mft_ref, const char *source,
              const char *decoded_path, const char *bagmru_path);

/* -v 用: 1 Shell Item の hex ダンプ（stderr） */
void dump_shell_item(const char *label, const char *vname,
                     const uint8_t *data, uint16_t size);

#endif /* !defined( SB_ITEM_H ) */
