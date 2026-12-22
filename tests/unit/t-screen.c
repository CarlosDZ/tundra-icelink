#include "app.c"
#include "ipout.c"
#include "keys.c"
#include "model.c"
#include "netmap.c"
#include "netscene.c"
#include "network.c"
#include "profiles.c"
#include "profscene.c"
#include "proto.c"
#include "scene.c"
#include "screen.c"
#include "test.h"
#include "text.c"
#include "width.c"

static int count(const char *s, const char *what) {
	int n = 0;
	for (const char *p = s; (p = strstr(p, what)); p += strlen(what))
		n++;
	return n;
}

int main(void) {
	static struct app a;
	static struct scene sc;
	static struct screen scr;
	struct buf b = {0};
	app_init(&a, 80, 24);
	a.m.online = 1;
	scene_build(&sc, &a, 0);
	CHECK(screen_encode(&scr, &sc, &b) == 0 && strstr(b.s, "\x1b[2J") &&
	          count(b.s, "\x1b_frost layer") == 4,
	      "the first frame clears and sends every layer");
	CHECK(strstr(b.s, "\x1b_frost layer 1 below; rect 0.25 0.25 27.50 8.50 "
	                  "radius 0.60 fill surface line focus 2"),
	      "a layer is anchored rects in cells");
	b.n = 0;
	scene_build(&sc, &a, 0);
	screen_encode(&scr, &sc, &b);
	CHECK(b.n == 0, "the same frame sends nothing");

	a.sel = 1;
	b.n = 0;
	scene_build(&sc, &a, 0);
	screen_encode(&scr, &sc, &b);
	CHECK(count(b.s, "\x1b_frost layer") == 2 && !strstr(b.s, "\x1b[2J") &&
	          strstr(b.s, "layer 1 below") && strstr(b.s, "layer 2 below"),
	      "a move sends only the two buttons that changed");

	a.sec = SEC_NETWORK;
	b.n = 0;
	scene_build(&sc, &a, 0);
	screen_encode(&scr, &sc, &b);
	CHECK(count(b.s, "\x1b_frost delete") == 4,
	      "leaving the menu deletes its layers");

	a.sec = SEC_MENU;
	a.w = 100;
	b.n = 0;
	scene_build(&sc, &a, 0);
	screen_encode(&scr, &sc, &b);
	CHECK(strstr(b.s, "\x1b[2J") && count(b.s, "\x1b_frost layer") == 4 &&
	          !strstr(b.s, "delete"),
	      "a new size redraws everything");

	buf_free(&b);
	screen_forget(&scr);
	scene_free(&sc);
	return test_summary();
}
