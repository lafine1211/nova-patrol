/* CardputerZero 実機用: /dev/fb0 (320x170 RGB565) と evdev のキーボード */
#include "platform.h"
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int fb_fd = -1, nkb;
static int kb_fd[8];
static uint8_t *fb_mem;
static size_t fb_len;
static unsigned fb_stride = SCR_W * 2;
static unsigned held_bits;
static volatile sig_atomic_t stop;

static void on_sig(int s) { (void)s; stop = 1; }

static int device_is_keyboard(int n) {
    char path[96], name[96] = "";
    snprintf(path, sizeof path, "/sys/class/input/event%d/device/name", n);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    if (fgets(name, sizeof name, fp)) {}
    fclose(fp);
    return strcasestr(name, "tca8418") || strcasestr(name, "keyboard") || strcasestr(name, "kbd");
}

int pf_init(void) {
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    signal(SIGCHLD, SIG_IGN);   /* 効果音の子プロセスを後始末しない(ゾンビを残さない) */
    fb_fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fb_fd < 0) { perror("/dev/fb0"); return -1; }
    struct fb_fix_screeninfo fix;
    if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &fix) == 0 && fix.line_length >= SCR_W * 2) fb_stride = fix.line_length;
    fb_len = (size_t)fb_stride * SCR_H;
    fb_mem = mmap(0, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) { perror("mmap fb0"); return -1; }
    for (int pass = 0; pass < 2 && nkb == 0; pass++)
        for (int n = 0; n < 32 && nkb < 8; n++) {
            if (pass == 0 && !device_is_keyboard(n)) continue;
            char path[48];
            snprintf(path, sizeof path, "/dev/input/event%d", n);
            int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd >= 0) kb_fd[nkb++] = fd;
        }
    if (nkb == 0) { fprintf(stderr, "キーボードの入力デバイスが開けません\n"); return -1; }
    if (write(1, "\033[?25l", 6) < 0) {}
    return 0;
}

static pid_t music_pid;
static char music_cur[32];

static void music_stop(void) {
    if (music_pid > 0) kill(-music_pid, SIGTERM);
    music_pid = 0;
    music_cur[0] = 0;
}

void pf_shutdown(void) {
    music_stop();
    if (write(1, "\033[?25h", 6) < 0) {}
    if (fb_mem && fb_mem != MAP_FAILED) munmap(fb_mem, fb_len);
    if (fb_fd >= 0) close(fb_fd);
    for (int i = 0; i < nkb; i++) close(kb_fd[i]);
}

static unsigned bit_for(int code) {
    switch (code) {
    case KEY_UP: return IN_UP;
    case KEY_DOWN: return IN_DOWN;
    case KEY_LEFT: return IN_LEFT;
    case KEY_RIGHT: return IN_RIGHT;
    case KEY_ENTER: case KEY_KPENTER: return IN_OK;
    case KEY_ESC: return IN_ESC;
    case KEY_BACKSPACE: return IN_BACK;
    case KEY_4: return IN_K4;
    case KEY_5: return IN_K5;
    case KEY_6: return IN_K6;
    case KEY_7: return IN_K7;
    case KEY_8: return IN_K8;
    default: return 0;
    }
}

/* 英字・数字・空白だけを文字にする(Shift は見ない。ゲーム側で大文字にそろえる) */
static char char_for(int code) {
    static const char row_q[] = "QWERTYUIOP";   /* KEY_Q=16 .. KEY_P=25 */
    static const char row_a[] = "ASDFGHJKL";    /* KEY_A=30 .. KEY_L=38 */
    static const char row_z[] = "ZXCVBNM";      /* KEY_Z=44 .. KEY_M=50 */
    if (code >= KEY_Q && code <= KEY_P) return row_q[code - KEY_Q];
    if (code >= KEY_A && code <= KEY_L) return row_a[code - KEY_A];
    if (code >= KEY_Z && code <= KEY_M) return row_z[code - KEY_Z];
    if (code >= KEY_1 && code <= KEY_9) return (char)('1' + (code - KEY_1));
    if (code == KEY_0) return '0';
    if (code == KEY_SPACE) return ' ';
    return 0;
}

int pf_poll(PfIn *in) {
    struct input_event ev;
    in->ntext = 0;
    for (int i = 0; i < nkb; i++)
        while (read(kb_fd[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
            if (ev.type != EV_KEY) continue;
            unsigned b = bit_for(ev.code);
            if (ev.value == 0) held_bits &= ~b;
            else if (ev.value == 1) {
                held_bits |= b;
                char c = char_for(ev.code);
                if (c && in->ntext < 8) in->text[in->ntext++] = c;
            }
        }
    in->held = held_bits;
    return stop;
}

void pf_present(const Frame *f) {
    for (int y = 0; y < SCR_H; y++) memcpy(fb_mem + (size_t)y * fb_stride, f->px[y], SCR_W * 2);
}
void pf_sleep_ms(unsigned ms) {
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, 0);
}
unsigned pf_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

/* 効果音: PipeWire の pw-play で鳴らし、なければ aplay。音声ファイルは /usr/share/nova-patrol/sounds */
void pf_sound(const char *name, int pct) {
    static unsigned last_ms;
    static char last_name[32];
    unsigned now = pf_ms();
    if (!name[0] || pct <= 0 || (now - last_ms < 60 && strcmp(name, last_name) == 0)) return;   /* 同じ音を立て続けに起動しない */
    last_ms = now;
    snprintf(last_name, sizeof last_name, "%s", name);
    const char *dir = getenv("NOVA_SOUND_DIR");
    char path[256];
    snprintf(path, sizeof path, "%s/%s.wav", dir ? dir : "/usr/share/nova-patrol/sounds", name);
    if (access(path, R_OK) != 0) return;
    pid_t pid = fork();
    if (pid != 0) return;
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
    if (!getenv("XDG_RUNTIME_DIR")) {
        char rt[48];
        snprintf(rt, sizeof rt, "/run/user/%d", (int)getuid());
        setenv("XDG_RUNTIME_DIR", rt, 0);
    }
    char vol[24];
    snprintf(vol, sizeof vol, "--volume=%.2f", pct / 100.0);
    execlp("pw-play", "pw-play", vol, path, (char *)0);
    execlp("aplay", "aplay", "-q", path, (char *)0);
    _exit(127);
}

/* 音楽: PipeWire の pw-play を、親が生きている間くり返す。pw-play がなければ鳴らさない(効果音と取り合わないため) */
void pf_music(const char *name, int pct) {
    char key[48];
    snprintf(key, sizeof key, "%s@%d", pct > 0 ? name : "", pct);   /* 曲か音量が変わったら、鳴らし直す */
    if (strcmp(key, music_cur) == 0) return;
    music_stop();
    snprintf(music_cur, sizeof music_cur, "%s", key);
    if (!name[0] || pct <= 0 || access("/usr/bin/pw-play", X_OK) != 0) return;
    const char *dir = getenv("NOVA_SOUND_DIR");
    char path[256];
    snprintf(path, sizeof path, "%s/%s.wav", dir ? dir : "/usr/share/nova-patrol/sounds", name);
    if (access(path, R_OK) != 0) return;
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        setpgid(0, 0);
        int nul = open("/dev/null", O_RDWR);
        if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
        if (!getenv("XDG_RUNTIME_DIR")) {
            char rt[48];
            snprintf(rt, sizeof rt, "/run/user/%d", (int)getuid());
            setenv("XDG_RUNTIME_DIR", rt, 0);
        }
        char vol[16];
        snprintf(vol, sizeof vol, "%.2f", pct / 100.0);
        execl("/bin/sh", "sh", "-c", "while kill -0 $PPID 2>/dev/null; do pw-play --volume=\"$1\" \"$0\" || sleep 5; done", path, vol, (char *)0);
        _exit(127);
    }
    setpgid(pid, pid);
    music_pid = pid;
}
