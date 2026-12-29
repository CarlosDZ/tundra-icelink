#include "app.c"
#include "ipout.c"
#include "keys.c"
#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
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
#include "torfind.c"
#include "tormap.c"
#include "torscene.c"
#include "wallscene.c"
#include "torui.c"
#include "icewall.c"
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
	CHECK(strstr(b.s, "\x1b_frost layer 1 below; rect 0.25 0.25 36.50 8.50 "
	                  "radius 0.50 fill surface line focus 2 edge pixel"),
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

	static struct scene over;
	sc_reset(&over, 80, 24);
	struct layer *l1 = scene_layer(&over, 7, 0, 0, 0);
	scene_rect(&over, l1, 0, 0, 1000, 500, 0, "surface", NULL, 0);
	struct layer *l2 = scene_layer(&over, 8, 0, 5, 2);
	scene_rect(&over, l2, 0, 0, 1000, 500, 0, "focus", NULL, 0);
	struct layer *l3 = scene_layer(&over, 9, 0, 40, 10);
	scene_rect(&over, l3, 0, 0, 1000, 500, 0, "focus", NULL, 0);
	struct screen so = {0};
	struct buf ob = {0};
	screen_encode(&so, &over, &ob);
	ob.n = 0;
	over.s[0].w = 900;
	screen_encode(&so, &over, &ob);
	CHECK(count(ob.s, "\x1b_frost layer") == 2 && strstr(ob.s, "layer 8 below"),
	      "a layer sent again goes on top: those over it follow");
	buf_free(&ob);
	screen_forget(&so);
	scene_free(&over);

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

	static const unsigned char pix[8] = {1, 2, 1, 2, 0, 0, 0, 0};
	struct scene_image im = {.id = 9,
	                         .serial = 1,
	                         .kind = IMG_CANVAS,
	                         .w = 4,
	                         .h = 2,
	                         .pix = pix,
	                         .colors = "#ff0000 accent#00ff0080"};
	b.n = 0;
	scene_build(&sc, &a, 0);
	scene_image(&sc, &im);
	screen_encode(&scr, &sc, &b);
	CHECK(strstr(b.s,
	             "\x1b_frost image 9 canvas 4 2\x1b\\"
	             "\x1b_frost image 9 colors 1 #ff0000 accent#00ff0080\x1b\\"
	             "\x1b_frost image 9 zone 0 0 4 1 AQIBAg==\x1b\\"),
	      "a canvas goes with its colours and its pixels");
	b.n = 0;
	b.s[0] = '\0';
	scene_build(&sc, &a, 0);
	scene_image(&sc, &im);
	screen_encode(&scr, &sc, &b);
	CHECK(!strstr(b.s, "image 9"), "and only when it changes");

	buf_free(&b);
	screen_forget(&scr);
	scene_free(&sc);
	return test_summary();
}
