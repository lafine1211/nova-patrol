#include "game.h"
#include "platform.h"
#include "record.h"
#include "ttf.h"
#include <stdlib.h>
#include "lang.h"
#include <string.h>
#include <time.h>

static Game game;
static Frame frame;
static unsigned char *snap;   /* 途中保存の読み書き用 */

/* チェックポイントの要約。これが大きく変わったときだけ保存する */
typedef struct { int days, enemies, bases, upg, wrecks, started; } Mark;
static Mark mark_of(const Game *g) {
    Mark m = {g->days, game_enemies_total(g), 0, g->upg, g->wrecks, 1};
    for (int i = 0; i < GN * GN; i++) m.bases += g->gal_base[i] ? 1 : 0;
    return m;
}
static int big_change(const Mark *a, const Mark *b) {
    return !a->started || a->enemies != b->enemies || a->bases != b->bases || a->upg != b->upg || a->wrecks != b->wrecks
           || b->days - a->days >= 3 || a->days - b->days >= 3;
}

static void save_now(void) {
    if (!snap || !game_in_progress(&game)) return;
    game_snapshot(&game, snap);
    save_write(snap, game_snapshot_size());
}

int main(void) {
    if (pf_init() != 0) return 1;
    ttf_init();   /* システムフォントがあれば、読む文章をなめらかに描く(なければ、ビットマップ) */
    game_init(&game, (unsigned)pf_ms() | 1u);
    {   /* 初めての表示言語: 環境の言語が日本語なら日本語。記録があれば、その言語 */
        const char *loc = getenv("LC_ALL");
        if (!loc || !*loc) loc = getenv("LC_MESSAGES");
        if (!loc || !*loc) loc = getenv("LANG");
        if (loc && loc[0] == 'j' && loc[1] == 'a') game.lang = LANG_JA;
    }
    {
        int rv[RECORD_N];
        memset(rv, 0, sizeof rv);
        if (rec_load(rv, RECORD_N) >= RECORD_N_OLD) game_record_set(&game, rv);   /* 古い保存は、足りない分を 0 として読む */
    }
    snap = malloc(game_snapshot_size());
    if (snap) {   /* 続きがあれば、タイトルの先頭に CONTINUE を出す。読めない保存は捨てる */
        int n = save_read(snap, game_snapshot_size());
        int days, enemies, lvl;
        if (n > 0 && game_snapshot_info(snap, (size_t)n, &days, &enemies, &lvl)) {
            game.can_continue = 1; game.cont_days = days; game.cont_enemies = enemies; game.cont_lvl = lvl;
        } else if (n > 0) save_delete();
    }
    unsigned prev = 0, next = pf_ms();
    int day_tick = 0;
    unsigned last_ckpt = 0;
    Mark last_mark;
    int last_starts = game.rec_starts;
    memset(&last_mark, 0, sizeof last_mark);
    const unsigned step = 1000 / TICKS_PER_SEC;
    for (;;) {
        PfIn pin;
        if (pf_poll(&pin)) break;
        Input in;
        memset(&in, 0, sizeof in);
        in.held = pin.held;
        in.pressed = pin.held & ~prev;
        in.ntext = pin.ntext;
        memcpy(in.text, pin.text, sizeof in.text);
        prev = pin.held;
        if (day_tick-- <= 0) {   /* 今日の日付(毎日の銀河)。1 分ごとに読み直す */
            time_t now = time(NULL);
            struct tm *lt = localtime(&now);
            if (lt) game_set_today(&game, (lt->tm_year + 1900) * 10000 + (lt->tm_mon + 1) * 100 + lt->tm_mday);
            day_tick = TICKS_PER_SEC * 60;
        }
        game_update(&game, &in);
        if (game.want_load) {   /* CONTINUE */
            int n = snap ? save_read(snap, game_snapshot_size()) : 0;
            if (!(n > 0 && game_restore(&game, snap, (size_t)n))) { game.can_continue = 0; save_delete(); }
            else { last_mark = mark_of(&game); last_ckpt = pf_ms() | 1u; }   /* 続きの状態を、保存済みとして扱う */
            game.want_load = 0;
        }
        if (game.save_clear) { save_delete(); game.can_continue = 0; game.save_clear = 0; }   /* 勝ち負けが決まった */
        if (game.ckpt) {   /* 銀河マップに戻った。カードの書き込みを減らすため、大きな変化があったときだけ(終了時の保存は必ず行う) */
            Mark m = mark_of(&game);
            unsigned t = pf_ms();
            if (game.rec_starts != last_starts) { last_starts = game.rec_starts; last_mark.started = 0; last_ckpt = 0; }   /* 新しい遊びの最初は、必ず保存する(古い保存を置き換える) */
            if (big_change(&last_mark, &m) && (!last_ckpt || t - last_ckpt >= 20000u)) { save_now(); last_mark = m; last_ckpt = t | 1u; }
            game.ckpt = 0;
        }
        if (game.rec_dirty) {
            int rv[RECORD_N];
            game_record_get(&game, rv);
            rec_save(rv, RECORD_N);
            game.rec_dirty = 0;
        }
        for (int id; (id = game_take_sfx(&game)) != 0;) pf_sound(game_sfx_name(id), game_sfx_vol(&game, id));
        pf_music(game_music(&game), game_music_vol(&game));
        if (game_wants_quit(&game)) break;
        game_render(&game, &frame);
        pf_present(&frame);
        next += step;
        unsigned now = pf_ms();
        if (next > now) pf_sleep_ms(next - now);
        else next = now;
    }
    save_now();   /* 遊びの最中に終わるときは、そこから続けられるように保存する */
    pf_shutdown();
    free(snap);
    return 0;
}
