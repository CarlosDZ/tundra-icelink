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

static struct app a;
static struct scene sc;

static int row_has(int y, const char *s) {
	char row[1024];
	return scene_row(&sc, y, row, sizeof(row)) >= 0 && strstr(row, s);
}

static int find_row(const char *s) {
	for (int y = 0; y < sc.h; y++)
		if (row_has(y, s))
			return y;
	return -1;
}

static int layer_has(int id, const char *s) {
	for (int i = 0; i < sc.nl; i++)
		if (sc.l[i].id == id) {
			struct buf b = {0};
			screen_layer(&sc, &sc.l[i], &b);
			int r = b.s && strstr(b.s, s);
			buf_free(&b);
			return r;
		}
	return 0;
}

static const char *const alert =
    "ALERT 7 casa alert 111/8 stop by tundra-blueice-arp on enp8s0 ts "
    "1762171512.347 reply force,disconnect info case D -- x";

int main(void) {
	app_init(&a, 80, 24);
	a.m.online = 1;
	CHECK(scene_build(&sc, &a, 0) == 0 && sc.nl == 4 && sc.nz == 4,
	      "the menu is four buttons, each a layer and a zone");
	int top = find_row("1 Network"), bottom = find_row("3 Tor");
	CHECK(top > 0 && top == find_row("2 Profiles") && bottom > top &&
	          bottom == find_row("4 Icewall"),
	      "Network and Profiles above, Tor and Icewall below");
	CHECK(layer_has(1, "line focus") && layer_has(2, "line border") &&
	          layer_has(3, "line border") && layer_has(4, "line border"),
	      "the selected button has the focus");
	CHECK(layer_has(1, "line dim 1"), "each button frames its symbol");
	CHECK(sc.next_ms < 0, "without alerts nothing wakes it");
	CHECK(find_row("does not answer") < 0, "online says nothing");

	const struct zone *z = scene_zone(&sc, sc.l[3].col + 2, sc.l[3].row + 1);
	CHECK(z && z->kind == ZONE_BUTTON && z->ref == 3,
	      "a click on Icewall is its zone");
	CHECK(!scene_zone(&sc, 0, 0), "the corner is no zone");

	a.sel = 3;
	scene_build(&sc, &a, 0);
	CHECK(layer_has(4, "line focus") && layer_has(1, "line border"),
	      "the focus follows the selection");

	struct acts out = {.n = 0};
	app_line(&a, alert, 0, &out);
	scene_build(&sc, &a, 100);
	CHECK(row_has(top, "Network !") && row_has(top, "Profiles !") &&
	          !row_has(bottom, "!"),
	      "an alert marks Network and Profiles");
	CHECK(sc.next_ms == 400, "it wakes for the blink");
	scene_build(&sc, &a, 600);
	CHECK(!row_has(top, "!") && sc.next_ms == 400, "the mark blinks");
	scene_build(&sc, &a, 1000);
	CHECK(row_has(top, "Network !"), "and comes back");
	app_line(&a, "event alert-closed 7 force", 0, &out);
	scene_build(&sc, &a, 0);
	CHECK(!row_has(top, "!") && sc.next_ms < 0, "closed, the mark goes");

	a.m.online = 0;
	scene_build(&sc, &a, 0);
	CHECK(row_has(SCENE_HEAD, "tundra-networkd does not answer"),
	      "offline is said on top");

	a.sec = SEC_TOR;
	scene_build(&sc, &a, 0);
	int menu = 0;
	for (int i = 0; i < sc.nl; i++)
		menu += sc.l[i].id >= 1 && sc.l[i].id <= BUTTONS;
	CHECK(row_has(SCENE_HEAD, "icelink \xc2\xb7 Tor") && !menu &&
	          row_has(sc.h - 1, "Esc menu"),
	      "a section names itself and drops the menu");

	app_init(&a, 20, 8);
	a.m.online = 1;
	scene_build(&sc, &a, 0);
	CHECK(sc.nl == 0 && find_row("too small") >= 0,
	      "a small window says it is too small");

	app_init(&a, 200, 60);
	scene_build(&sc, &a, 0);
	struct box b[BUTTONS];
	scene_menu_layout(200, 60, b);
	CHECK(b[0].w == 56 && b[0].h == 17 && b[1].x - b[0].x == 58 &&
	          b[0].x + b[1].x + b[1].w == 200,
	      "on a big window the buttons keep their size, centred");

	scene_free(&sc);
	return test_summary();
}
