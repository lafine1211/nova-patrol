#include "record.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static int rec_path(char *out, size_t n, int mkdirs) {
    const char *home = getenv("HOME");
    if (!home || !*home) return 0;
    if (mkdirs) {
        snprintf(out, n, "%s/.config", home); mkdir(out, 0755);
        snprintf(out, n, "%s/.config/nova-patrol", home); mkdir(out, 0755);
    }
    snprintf(out, n, "%s/.config/nova-patrol/record", home);
    return 1;
}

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
