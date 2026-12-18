#ifndef RECORD_H
#define RECORD_H
/* ベスト記録の保存。$HOME/.config/nova-patrol/record に数字を並べた文字列で書く */
int rec_load(int *v, int n);          /* 読めた個数(なければ 0) */
void rec_save(const int *v, int n);   /* 失敗しても無視する */
#endif
