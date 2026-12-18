CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
SRC_CORE = src/gfx.c src/game.c src/lang.c

sim: $(SRC_CORE) src/main.c src/record.c src/ttf.c src/platform_sdl.c
	$(CC) $(CFLAGS) $(shell sdl2-config --cflags) -o nova-patrol-sim $^ $(shell sdl2-config --libs) -lm

device: $(SRC_CORE) src/main.c src/record.c src/ttf.c src/platform_linux.c
	$(CC) $(CFLAGS) -D_GNU_SOURCE -o nova-patrol $^ -lm

test: $(SRC_CORE) tests/sim_test.c
	python3 tools/make_lang.py --check
	$(CC) $(CFLAGS) -o sim_test $^ -lm
	./sim_test
