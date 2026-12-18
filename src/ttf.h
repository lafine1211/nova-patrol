#ifndef TTF_H
#define TTF_H
/* 端末のシステムフォント(Noto Sans CJK など)を読み、gfx の「読む文章」に渡す。見つからなければ、何もしない */
int ttf_init(void);   /* 1: 使える */
#endif
