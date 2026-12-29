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

#include "net-fixture.h"
#include "prof-fixture.h"

static struct app a;
static struct scene sc;
static char row[4096];

static const char *at(int y) {
	scene_row(&sc, y, row, sizeof(row));
	return row;
}

static int has(int y, const char *s) { return strstr(at(y), s) != NULL; }

static int find_row(const char *s) {
	for (int y = 0; y < sc.h; y++)
		if (has(y, s))
			return y;
	return -1;
}

static const struct layer *layer(int id) {
	for (int i = 0; i < sc.nl; i++)
		if (sc.l[i].id == id)
			return &sc.l[i];
	return NULL;
}

static void keys(const char *bytes) {
	size_t n = strlen(bytes), used = 0;
	struct acts out = {0};
	while (used < n) {
		struct key k;
		size_t u = key_decode(bytes + used, n - used, 1, &k);
		if (!u)
			break;
		app_key(&a, &k, 0, &out);
		used += u;
	}
}

static void answer(enum req r, const char *const *lines) {
	struct acts out = {0};
	model_sent(&a.m, r);
	for (int i = 0; lines[i]; i++)
		app_line(&a, lines[i], 0, &out);
}

static void to_row(const char *key) {
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(&a, rows, MODEL_KEYS + 1);
	for (int i = 0; i < n; i++)
		if (rows[i].kind == ER_KEY && !strcmp(rows[i].key, key))
			a.prof.d.row = i;
}

static void build(void) { scene_build(&sc, &a, 0); }

int main(void) {
	app_init(&a, 100, 24);
	a.m.online = 1;
	fx_feed(&a.m, REQ_STATUS, fx_status);
	fx_feed(&a.m, REQ_NETWORKS, fx_networks);
	keys("2");
	answer(REQ_PROFILES, pf_profiles);
	answer(REQ_BASE, pf_bases);
	answer(REQ_KEYS, pf_keys);
	build();
	CHECK(has(SCENE_HEAD, "icelink \xc2\xb7 Profiles"), "the section on top");
	CHECK(has(6, "profile") && has(6, "interface") && has(6, "network"),
	      "short, the column names");
	CHECK(!strncmp(at(7), "    \xe2\x97\x8f 100 casa", 16) && has(7, "enp8s0"),
	      "the active one has its dot, its number apart");
	CHECK(has(9, "510 ana") && has(9, "Casa Ana"), "names decoded");
	CHECK(!strncmp(at(10), "    !     roto", 14) &&
	          has(10, "dns: line 6: invalid dns: x"),
	      "a broken one says why, with !");
	CHECK(has(16, "Interfaces") && has(18, "enp8s0") && has(18, "root") &&
	          has(19, "wlp3s0") && has(19, "random"),
	      "the bases in their panel, marked root");
	CHECK(has(20, "!") && has(20, "enp9s0") &&
	          has(20, "metric: line 2: invalid metric: x"),
	      "a broken base says why");
	const struct layer *cur = layer(LAYER_PROF_CUR);
	CHECK(cur && cur->n == 1 && sc.s[cur->first].y / 100 - cur->row == 7,
	      "the cursor is a bar on its row");
	CHECK(has(23, "Enter edit") && has(23, "x delete"), "the keys below");
	const struct zone *z = scene_zone(&sc, 40, 9);
	CHECK(z && z->kind == ZONE_NODE && z->ref == 2, "each row is a zone");

	keys("j");
	keys("r");
	build();
	int fy = find_row("name cafe");
	CHECK(fy >= 7 && fy <= 9 && layer(LAYER_PROF_BOX),
	      "r opens its field in a box by the row");
	keys("\x1b");

	a.w = 100;
	a.h = 40;
	build();
	int py = find_row("100 casa"), by = find_row("roto");
	CHECK(py >= 0 && has(py, "connected") && has(py, "enp8s0") &&
	          has(by, "broken") && find_row("510 ana") == py + 4,
	      "with room, a row each two lines, its state first");
	CHECK(has(find_row("500 cafe"), "tor") &&
	          has(find_row("500 cafe"), "random"),
	      "tor and the mac as tags");
	int rr = find_row("root");
	CHECK(rr >= 0 && has(rr, "enp8s0") &&
	          strstr(at(rr), "root") < strstr(at(rr), "enp8s0"),
	      "a base says root first");
	CHECK(find_row("wlp3s0 \xc2\xb7 cafe \xc2\xb7 autoconnect yes") >= 0 &&
	          find_row("r rename") >= 0,
	      "the card of the cursor below, with its keys");
	a.w = 140;
	build();
	int ky = find_row("autoconnect");
	CHECK(ky >= 0 && strstr(at(ky), "autoconnect") - row > 80 &&
	          find_row("now") >= 0 && find_row("10.80.0.119/24") >= 0,
	      "wide, the card on the right, with what it has now");
	a.w = 100;
	a.h = 24;

	keys("\r");
	answer(REQ_KEYS, pf_keys);
	answer(REQ_PROFILE, pf_cafe);
	build();
	CHECK(has(4, "cafe  500") && !has(4, "changed"),
	      "the editor names it, its number apart");
	int ry = find_row("passphrase");
	CHECK(ry > 0 && has(ry, "set"), "a kept passphrase only says it is set");
	CHECK(has(23, "Ctrl+S save") && find_row("Ctrl+S save") < 23,
	      "the editor keys below, and its buttons");

	to_row("security");
	build();
	int sy = find_row("security");
	int sx = (int)(strstr(at(sy), "wpa3") - row);
	z = scene_zone(&sc, sx, sy);
	CHECK(has(sy, "wpa3   wpa2   open   unset") &&
	          sc.cells[sy * sc.w + sx + 7].attr & A_BOLD &&
	          z && z->kind == ZONE_OPTION &&
	          z->ref == a.prof.d.row * PROF_OPTIONS,
	      "its values in a row, the chosen one marked");
	keys("h");
	build();
	CHECK(has(4, "changed") && sc.cells[sy * sc.w + sx].attr & A_BOLD,
	      "the draft shows its change");

	struct erow er[MODEL_KEYS + 1];
	int ne = profiles_erows(&a, er, MODEL_KEYS + 1);
	a.prof.d.row = ne - 1;
	build();
	int ay = find_row("+ add");
	CHECK(ay > 0 && has(ay, "gateway"), "the row to add a key, with them");
	to_row("security");

	to_row("passphrase");
	keys("\r");
	keys("abc");
	build();
	CHECK(find_row("\xe2\x97\x8f\xe2\x97\x8f\xe2\x97\x8f") > 0 &&
	          find_row("abc") < 0,
	      "the passphrase is written hidden");
	keys("\x1b[114;5u");
	build();
	CHECK(find_row("abc") > 0, "Ctrl+R held shows it");
	keys("\x1b[114;5:3u");
	keys("\r");

	struct acts out = {0};
	model_sent(&a.m, REQ_SAVE);
	keys("\x13");
	app_line(&a, "ERROR key security wpa3 needs a passphrase of 8", 0, &out);
	build();
	ry = find_row("security");
	CHECK(has(ry, "wpa3 needs a passphrase of 8"), "the error by its row");

	a.w = 140;
	a.h = 40;
	build();
	int iy = find_row("Interface wlp3s0");
	CHECK(iy >= 0 && strstr(at(iy), "Interface wlp3s0") - row > 80 &&
	          find_row("metric") >= 0,
	      "wide, the base it takes from on the right");
	CHECK(find_row("passphrase") >= 0 &&
	          find_row("it never leaves tundra-networkd") >= 0,
	      "and below, what the row is for");
	a.w = 100;
	a.h = 24;

	keys("\x1b");
	keys("\x1b");
	a.prof.cur[0] = '\0';
	a.prof.row = 4;
	keys("\r");
	build();
	CHECK(has(4, "Interface enp8s0") && has(4, "root"),
	      "a base says it needs root");
	CHECK(find_row("the route with the lowest metric wins") > 0,
	      "with room, what its row is for");

	answer(REQ_FINGERPRINT,
	       (const char *const[]){"fingerprint 02:00:00:00:01:00", "OK", NULL});
	char v[256];
	profscene_value(&a, "fingerprint", "02:00:00:00:01:00,0a:0b:0c:0d:0e:0f", v,
	                sizeof(v));
	CHECK(!strcmp(v, "cafe, 0a:0b:0c:0d:0e:0f"),
	      "the fingerprint by its names when around");

	return test_summary();
}
