#ifndef RECORD_H
#define RECORD_H
#include <stddef.h>
/* ベスト記録の保存。$HOME/.config/nova-patrol/record に数字を並べた文字列で書く */
int rec_load(int *v, int n);          /* 読めた個数(なければ 0) */
void rec_save(const int *v, int n);   /* 失敗しても無視する */

/* 途中保存: $HOME/.config/nova-patrol/save。書き込みは一時ファイルに書いてから置き換える */
int save_read(void *buf, size_t n);          /* 読めたバイト数(なければ 0) */
int save_write(const void *buf, size_t n);   /* 1: 成功 */
void save_delete(void);
#endif
