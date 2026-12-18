#ifndef LANG_H
#define LANG_H
/* 表示言語。文字列は、英語の原文を T() で包んで使う。日本語のときは、翻訳の表を引く(なければ原文のまま) */
enum { LANG_EN, LANG_JA, LANG_COUNT };

void lang_set(int lang);
int lang_get(void);
#if defined(__GNUC__) || defined(__clang__)
const char *T(const char *en) __attribute__((format_arg(1)));
#else
const char *T(const char *en);
#endif
/* 試験用: 日本語のとき、表になかった文字列の数と、最後の 1 つ */
int lang_missing_count(void);
const char *lang_missing_last(void);
void lang_missing_reset(void);
#endif
