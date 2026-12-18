#include "record.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static int rec_path_name(char *out, size_t n, int mkdirs, const char *name) {
    const char *home = getenv("HOME");
    if (!home || !*home) return 0;
    if (mkdirs) {
        snprintf(out, n, "%s/.config", home); mkdir(out, 0755);
        snprintf(out, n, "%s/.config/nova-patrol", home); mkdir(out, 0755);
    }
    snprintf(out, n, "%s/.config/nova-patrol/%s", home, name);
    return 1;
}
static int rec_path(char *out, size_t n, int mkdirs) { return rec_path_name(out, n, mkdirs, "record"); }

int rec_load(int *v, int n) {
    char p[512];
    if (!rec_path(p, sizeof p, 0)) return 0;
    FILE *fp = fopen(p, "r");
    if (!fp) return 0;
    int k = 0;
    while (k < n && fscanf(fp, "%d", &v[k]) == 1) k++;
    fclose(fp);
    return k;
}

void rec_save(const int *v, int n) {
    char p[512];
    if (!rec_path(p, sizeof p, 1)) return;
    FILE *fp = fopen(p, "w");
    if (!fp) return;
    for (int i = 0; i < n; i++) fprintf(fp, "%d%c", v[i], i + 1 < n ? ' ' : '\n');
    fclose(fp);
}

int save_read(void *buf, size_t n) {
    char p[512];
    if (!rec_path_name(p, sizeof p, 0, "save")) return 0;
    FILE *fp = fopen(p, "rb");
    if (!fp) return 0;
    size_t got = fread(buf, 1, n, fp);
    int extra = fgetc(fp);   /* 大きさが合わない保存は、読まない */
    fclose(fp);
    return extra == EOF ? (int)got : 0;
}

int save_write(const void *buf, size_t n) {
    char p[512], tmp[520];
    if (!rec_path_name(p, sizeof p, 1, "save")) return 0;
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *fp = fopen(tmp, "wb");
    if (!fp) return 0;
    int ok = fwrite(buf, 1, n, fp) == n;
    ok = fclose(fp) == 0 && ok;
    if (ok) ok = rename(tmp, p) == 0;
    else remove(tmp);
    return ok;
}

void save_delete(void) {
    char p[512];
    if (rec_path_name(p, sizeof p, 0, "save")) remove(p);
}
