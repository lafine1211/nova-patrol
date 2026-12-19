/* デスクトップ用(開発・試遊)。実機は platform_linux.c */
#include "platform.h"
#include <SDL.h>
#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static unsigned held_bits;

int pf_init(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return -1;
    win = SDL_CreateWindow("Nova Patrol", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCR_W * 3, SCR_H * 3, 0);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    SDL_RenderSetLogicalSize(ren, SCR_W, SCR_H);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, SCR_W, SCR_H);
    SDL_StartTextInput();
    signal(SIGCHLD, SIG_IGN);
    return win && ren && tex ? 0 : -1;
}
static void music_stop_all(void);
void pf_shutdown(void) { music_stop_all(); SDL_Quit(); }

static unsigned bit_for(SDL_Keycode k) {
    switch (k) {
    case SDLK_UP: return IN_UP;
    case SDLK_DOWN: return IN_DOWN;
    case SDLK_LEFT: return IN_LEFT;
    case SDLK_RIGHT: return IN_RIGHT;
    case SDLK_RETURN: case SDLK_KP_ENTER: return IN_OK;
    case SDLK_ESCAPE: return IN_ESC;
    case SDLK_BACKSPACE: return IN_BACK;
    case SDLK_4: return IN_K4;
    case SDLK_5: return IN_K5;
    case SDLK_6: return IN_K6;
    case SDLK_7: return IN_K7;
    case SDLK_8: return IN_K8;
    default: return 0;
    }
}

int pf_poll(PfIn *in) {
    SDL_Event e;
    int quit = 0;
    in->ntext = 0;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit = 1;
        else if (e.type == SDL_KEYDOWN) held_bits |= bit_for(e.key.keysym.sym);
        else if (e.type == SDL_KEYUP) held_bits &= ~bit_for(e.key.keysym.sym);
        else if (e.type == SDL_TEXTINPUT) {
            for (const char *p = e.text.text; *p && in->ntext < 8; p++)
                if (isalnum((unsigned char)*p) || *p == ' ') in->text[in->ntext++] = *p;
        }
    }
    in->held = held_bits;
    return quit;
}
void pf_present(const Frame *f) {
    SDL_UpdateTexture(tex, 0, f->px, SCR_W * 2);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, 0, 0);
    SDL_RenderPresent(ren);
}
void pf_sleep_ms(unsigned ms) { SDL_Delay(ms); }
unsigned pf_ms(void) { return SDL_GetTicks(); }

/* 効果音(試遊用): macOS は afplay、ほかは aplay。ファイルは assets/sounds(NOVA_SOUND_DIR で変更) */
void pf_sound(const char *name, int pct) {
    static unsigned last_ms;
    static char last_name[32];
    unsigned now = SDL_GetTicks();
    if (!name[0] || pct <= 0 || (now - last_ms < 60 && strcmp(name, last_name) == 0)) return;
    last_ms = now;
    snprintf(last_name, sizeof last_name, "%s", name);
    const char *dir = getenv("NOVA_SOUND_DIR");
    char path[256];
    snprintf(path, sizeof path, "%s/%s.wav", dir ? dir : "assets/sounds", name);
    if (access(path, R_OK) != 0) {   /* 音声は assets/voice */
        snprintf(path, sizeof path, "assets/voice/%s.wav", name);
        if (access(path, R_OK) != 0) return;
    }
    if (fork() != 0) return;
#ifdef __APPLE__
    char vol[16];
    snprintf(vol, sizeof vol, "%.2f", pct / 100.0);
    execlp("afplay", "afplay", "-v", vol, path, (char *)0);
#else
    execlp("aplay", "aplay", "-q", path, (char *)0);
#endif
    _exit(127);
}

/* 音楽(試遊用)。afplay / aplay をくり返す。親が生きている間だけ */
static pid_t music_pid;
static char music_cur[32];

void pf_music(const char *name, int pct) {
    char key[48];
    snprintf(key, sizeof key, "%s@%d", pct > 0 ? name : "", pct);
    if (strcmp(key, music_cur) == 0) return;
    if (music_pid > 0) kill(-music_pid, SIGTERM);
    music_pid = 0;
    snprintf(music_cur, sizeof music_cur, "%s", key);
    if (!name[0] || pct <= 0) return;
    const char *dir = getenv("NOVA_SOUND_DIR");
    char path[256];
    snprintf(path, sizeof path, "%s/%s.wav", dir ? dir : "assets/music", name);
    if (access(path, R_OK) != 0) return;
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        setpgid(0, 0);
#ifdef __APPLE__
        char vol[16];
        snprintf(vol, sizeof vol, "%.2f", pct / 100.0);
        execl("/bin/sh", "sh", "-c", "while kill -0 $PPID 2>/dev/null; do afplay -v \"$1\" \"$0\" || sleep 5; done", path, vol, (char *)0);
#else
        execl("/bin/sh", "sh", "-c", "while kill -0 $PPID 2>/dev/null; do aplay -q \"$0\" || sleep 5; done", path, (char *)0);
#endif
        _exit(127);
    }
    setpgid(pid, pid);
    music_pid = pid;
}

static void music_stop_all(void) {
    if (music_pid > 0) kill(-music_pid, SIGTERM);
    music_pid = 0;
}
