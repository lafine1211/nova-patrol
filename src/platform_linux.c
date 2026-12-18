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
    fb_fd = open("/dev/fb0", O_RDWR);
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
            int fd = open(path, O_RDONLY | O_NONBLOCK);
            if (fd >= 0) kb_fd[nkb++] = fd;
        }
    if (nkb == 0) { fprintf(stderr, "キーボードの入力デバイスが開けません\n"); return -1; }
    if (write(1, "\033[?25l", 6) < 0) {}
    return 0;
}

void pf_shutdown(void) {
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
