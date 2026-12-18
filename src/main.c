#include "game.h"
#include "platform.h"
#include "record.h"
#include <string.h>
#include <time.h>

static Game game;
static Frame frame;

int main(void) {
    if (pf_init() != 0) return 1;
    game_init(&game, (unsigned)pf_ms() | 1u);
    {
        int rv[RECORD_N];
        if (rec_load(rv, RECORD_N) == RECORD_N) game_record_set(&game, rv);
    }
    unsigned prev = 0, next = pf_ms();
    int day_tick = 0;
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
        if (game.rec_dirty) {
            int rv[RECORD_N];
            game_record_get(&game, rv);
            rec_save(rv, RECORD_N);
            game.rec_dirty = 0;
        }
        for (int id; (id = game_take_sfx(&game)) != 0;) pf_sound(game_sfx_name(id));
        pf_music(game_music(&game));
        if (game_wants_quit(&game)) break;
        game_render(&game, &frame);
        pf_present(&frame);
        next += step;
        unsigned now = pf_ms();
        if (next > now) pf_sleep_ms(next - now);
        else next = now;
    }
    pf_shutdown();
    return 0;
}
