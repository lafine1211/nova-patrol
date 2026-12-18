#include "lang.h"
#include <string.h>

typedef struct { const char *en, *ja; } Tr;
#include "lang_ja.h"   /* static const Tr TR_JA[]; TR_JA_N (tools/make_lang.py が作る) */

static int cur_lang = LANG_EN;
static int missing, hash_ready;
static const char *missing_last = "";
#define HSIZE 2048
static const Tr *htab[HSIZE];

void lang_set(int lang) { cur_lang = lang >= 0 && lang < LANG_COUNT ? lang : LANG_EN; }
int lang_get(void) { return cur_lang; }

static unsigned fnv(const char *s) {
    unsigned h = 2166136261u;
    for (; *s; s++) { h ^= (unsigned char)*s; h *= 16777619u; }
    return h;
}

static void build(void) {
    for (int i = 0; i < TR_JA_N; i++) {
        unsigned h = fnv(TR_JA[i].en) % HSIZE;
        while (htab[h]) h = (h + 1) % HSIZE;
        htab[h] = &TR_JA[i];
    }
    hash_ready = 1;
}

const char *T(const char *en) {
    if (cur_lang != LANG_JA) return en;
    if (!hash_ready) build();
    unsigned h = fnv(en) % HSIZE;
    while (htab[h]) {
        if (!strcmp(htab[h]->en, en)) return htab[h]->ja;
        h = (h + 1) % HSIZE;
    }
    /* 文字のない文字列(数字や記号だけ)は、翻訳の対象にならない */
    for (const char *p = en; *p; p++)
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) { missing++; missing_last = en; break; }
    return en;
}

int lang_missing_count(void) { return missing; }
const char *lang_missing_last(void) { return missing_last; }
void lang_missing_reset(void) { missing = 0; missing_last = ""; }
