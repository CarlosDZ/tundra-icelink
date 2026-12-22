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
	CHECK(!strcmp(at(0), " icelink \xc2\xb7 Profiles"), "the section on top");
	CHECK(has(1, "profile") && has(1, "interface") && has(1, "network"),
	      "the column names");
	CHECK(!strncmp(at(3), " \xe2\x97\x8f 100-casa", 13) && has(3, "enp8s0"),
	      "the active one has its dot");
	CHECK(has(5, "510-ana") && has(5, "Casa Ana"), "names decoded");
	CHECK(!strncmp(at(6), " ! roto", 7) &&
	          has(6, "dns: line 6: invalid dns: x"),
	      "a broken one says why, with !");
	CHECK(has(8, "interfaces root") && has(8, "enp8s0") && has(9, "wlp3s0") &&
	          has(9, "random"),
	      "the bases after a gap, marked root");
	CHECK(!strncmp(at(10), " ! interfaces root", 18) && has(10, "enp9s0") &&
	          has(10, "metric: line 2: invalid metric: x"),
	      "a broken base says why");
	const struct layer *cur = layer(LAYER_PROF_CUR);
	CHECK(cur && cur->row == 3, "the cursor is a frost layer on its row");
	CHECK(has(23, "Enter edit") && has(23, "x delete"), "the keys below");
	const struct zone *z = scene_zone(&sc, 40, 5);
	CHECK(z && z->kind == ZONE_NODE && z->ref == 2, "each row is a zone");

	keys("j");
	keys("r");
	build();
	int fy = find_row("name cafe");
	CHECK(fy >= 3 && fy <= 5 && layer(LAYER_PROF_BOX),
	      "r opens its field in a box by the row");
	keys("\x1b");

	keys("\r");
	answer(REQ_KEYS, pf_keys);
	answer(REQ_PROFILE, pf_cafe);
	build();
	CHECK(has(1, "500-cafe") && !has(1, "changed"), "the editor names it");
	int ry = find_row("passphrase");
	CHECK(ry > 0 && has(ry, "set"), "a kept passphrase only says it is set");
	CHECK(find_row("+ add a key") > 0, "the row to add a key");
	CHECK(has(23, "Ctrl+S save"), "the editor keys below");

	to_row("security");
	keys("\r");
	build();
	int oy = find_row("> wpa3");
	CHECK(oy > 0 && find_row("unset") == oy + 3 && layer(LAYER_PROF_BOX),
	      "a list of its values, and unset");
	keys("\r");
	build();
	CHECK(has(1, "changed") && has(find_row("security"), "wpa3"),
	      "the draft shows its change");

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

	keys("\x1b");
	keys("\x1b");
	a.prof.cur[0] = '\0';
	a.prof.row = 4;
	keys("\r");
	build();
	CHECK(has(1, "base of enp8s0 root"), "a base says it needs root");

	answer(REQ_FINGERPRINT,
	       (const char *const[]){"fingerprint 02:00:00:00:01:00", "OK", NULL});
	char v[256];
	profscene_value(&a, "fingerprint", "02:00:00:00:01:00,0a:0b:0c:0d:0e:0f", v,
	                sizeof(v));
	CHECK(!strcmp(v, "cafe, 0a:0b:0c:0d:0e:0f"),
	      "the fingerprint by its names when around");

	return test_summary();
}
