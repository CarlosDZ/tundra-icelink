#include "app.c"
#include "icewall.c"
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
#include "torui.c"
#include "wallscene.c"
#include "width.c"

#include "net-fixture.h"

static struct app a;
static struct scene sc;
static struct acts out;
static char row[4096];

static const char *const v_profiles[] = {
    "profile 500-cafe interface wlp3s0 autoconnect yes trusted no ssid cafe "
    "security wpa2 mac random tor on mac-device phone mac-vendor apple",
    "profile 510-ana interface wlp3s0 autoconnect no trusted no ssid "
    "Casa%20Ana security wpa3 mac stable tor - mac-device watch mac-vendor "
    "any",
    "OK",
    NULL,
};

static const char *const v_bases[] = {
    "base wlp3s0 metric 600 table - carrier-grace - wifi yes mac random tor - "
    "mac-vendor garmin mac-device watch",
    "OK",
    NULL,
};

static const char *const v_keys[] = {
    "key interface file profile required yes values *,enp8s0,wlp3s0 free "
    "interface",
    "key ssid file profile required no values - free text",
    "key security file profile required no values wpa3,wpa2,open free -",
    "key passphrase file profile required no values - free secret",
    "key address file profile required yes values dhcp free ipv4/prefix",
    "key dns file profile required no values lease free ipv4-list",
    "key autoconnect file profile required no values yes,no free -",
    "key trusted file profile required no values yes,no free -",
    "key mac file profile required no values keep,random,stable free mac",
    "key tor file profile required no values on,off free -",
    "key mac-vendor file profile required no values any,private free vendor",
    "key fingerprint file profile required no values - free text",
    "key mac-device file profile required no values "
    "laptop,phone,tablet,watch,printer,tv,console,speaker free -",
    "key metric file interfaces required no values - free number",
    "key wifi file interfaces required no values yes,no free -",
    "key mac file interfaces required no values keep,random,stable free mac",
    "key mac-vendor file interfaces required no values any,private free "
    "vendor",
    "key mac-device file interfaces required no values "
    "laptop,phone,tablet,watch,printer,tv,console,speaker free -",
    "OK",
    NULL,
};

static const char *const v_vendors[] = {
    "vendor intel devices laptop prefixes 682",
    "vendor apple devices laptop,phone,tablet,watch,tv,speaker prefixes 1553",
    "vendor samsung devices laptop,phone,tablet,watch,tv prefixes 901",
    "vendor garmin devices watch prefixes 15",
    "vendor brother devices printer prefixes 7",
    "OK",
    NULL,
};

static const char *const v_cafe[] = {
    "profile 500-cafe interface wlp3s0 ssid cafe security wpa2 passphrase set "
    "address dhcp gateway - dns lease autoconnect yes trusted no mac random "
    "tor on bridge - mac-vendor - mac-device -",
    "OK",
    NULL,
};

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

static void build(void) { scene_build(&sc, &a, 0); }

static void keys(const char *bytes) {
	size_t n = strlen(bytes), used = 0;
	out.n = 0;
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
	out.n = 0;
	model_sent(&a.m, r);
	for (int i = 0; lines[i]; i++)
		app_line(&a, lines[i], 0, &out);
}

static const struct act *act_of(const char *prefix) {
	for (int i = 0; i < out.n; i++)
		if (!strncmp(out.a[i].line, prefix, strlen(prefix)))
			return &out.a[i];
	return NULL;
}

static int key_row(const char *key) {
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(&a, rows, MODEL_KEYS + 1);
	for (int i = 0; i < n; i++)
		if (rows[i].kind == ER_KEY && !strcmp(rows[i].key, key))
			return i;
	return -1;
}

static void to_row(const char *key) { a.prof.d.row = key_row(key); }

static const char *value(const char *key) {
	return profiles_value(&a.prof.d, key);
}

static char opts[PROF_OPTIONS][MODEL_VALUE];

static int options(const char *key) {
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(&a, rows, MODEL_KEYS + 1), r = key_row(key);
	return r < 0 || r >= n ? -1
	                       : profiles_options(&a, &rows[r], opts, PROF_OPTIONS);
}

static void pick(const char *key, int i) {
	out.n = 0;
	app_click(&a, ZONE_OPTION, key_row(key) * PROF_OPTIONS + i, 0, &out);
}

static int add_offers(const char *key) {
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(&a, rows, MODEL_KEYS + 1);
	if (!n || rows[n - 1].kind != ER_ADD)
		return 0;
	int no = profiles_options(&a, &rows[n - 1], opts, PROF_OPTIONS);
	for (int i = 0; i < no; i++)
		if (!strcmp(opts[i], key))
			return 1;
	return 0;
}

int main(void) {
	app_init(&a, 100, 30);
	a.m.online = 1;
	fx_feed(&a.m, REQ_STATUS, fx_status);
	answer(REQ_VENDORS, v_vendors);
	keys("2");
	answer(REQ_PROFILES, v_profiles);
	answer(REQ_BASE, v_bases);
	answer(REQ_KEYS, v_keys);
	keys("\r");
	answer(REQ_KEYS, v_keys);
	answer(REQ_PROFILE, v_cafe);
	CHECK(a.prof.d.on && !strcmp(a.prof.d.target, "500-cafe") &&
	          key_row("mac-device") == key_row("mac") + 1 &&
	          key_row("mac-vendor") == key_row("mac") + 2,
	      "with mac random, the class and the vendor under it");

	struct erow er[MODEL_KEYS + 1];
	int ne = profiles_erows(&a, er, MODEL_KEYS + 1);
	CHECK(ne > key_row("mac-vendor") &&
	          profiles_listed(&er[key_row("mac-vendor")]) &&
	          !profiles_listed(&er[key_row("mac-device")]) &&
	          !profiles_listed(&er[key_row("mac")]),
	      "free vendor is picked from VENDORS, in a list");
	CHECK(options("mac-device") == 9 && !strcmp(opts[0], "laptop") &&
	          !strcmp(opts[7], "speaker") && !strcmp(opts[8], OPT_UNSET),
	      "the eight classes and unset");
	to_row("mac-device");
	build();
	int dy = find_row("mac-device");
	int dx = dy >= 0 ? (int)(strstr(at(dy), "phone") - row) : 0;
	const struct zone *z = dy >= 0 ? scene_zone(&sc, dx, dy) : NULL;
	CHECK(dy >= 0 && has(dy, "laptop   phone   tablet   watch   printer") &&
	          z && z->kind == ZONE_OPTION &&
	          z->ref == key_row("mac-device") * PROF_OPTIONS + 1,
	      "as pills, each one clicked");
	a.h = 50;
	build();
	CHECK(find_row("the kind of device a random or stable address passes "
	               "for") > 0,
	      "and what the row is for");
	a.h = 30;

	CHECK(options("mac-vendor") == 7 && !strcmp(opts[0], OPT_PRIVATE) &&
	          !strcmp(opts[1], "apple") && !strcmp(opts[2], "brother") &&
	          !strcmp(opts[3], "garmin") && !strcmp(opts[4], "intel") &&
	          !strcmp(opts[5], "samsung") && !strcmp(opts[6], OPT_UNSET),
	      "without a class, private and then every vendor by name");
	pick("mac-device", 1);
	CHECK(!strcmp(value("mac-device"), "phone") && options("mac-vendor") == 4 &&
	          !strcmp(opts[0], OPT_PRIVATE) && !strcmp(opts[1], "apple") &&
	          !strcmp(opts[2], "samsung") && !strcmp(opts[3], OPT_UNSET),
	      "with one, only the vendors that make it");

	to_row("mac-vendor");
	keys("\r");
	CHECK(a.prof.d.mode == EM_LIST && a.prof.d.choice == 3,
	      "Enter opens the list on the value it has");
	build();
	int py = find_row("> unset"), qy = find_row(" private ");
	CHECK(py > 0 && qy > 0 && qy == py - 3 &&
	          has(qy, "the private address phones use today") &&
	          has(qy + 1, "laptop, phone, tablet") &&
	          has(py, "a maker of phone at random") &&
	          find_row("j k choose") == sc.h - 1,
	      "the list, private first, each with what it means");
	z = scene_zone(&sc, (int)(strstr(at(qy + 2), "samsung") - row), qy + 2);
	CHECK(z && z->kind == ZONE_OPTION &&
	          z->ref == key_row("mac-vendor") * PROF_OPTIONS + 2,
	      "each one a click");
	keys("kk");
	CHECK(a.prof.d.choice == 1 && !strcmp(value("mac-vendor"), "-"),
	      "j k move in it");
	keys("\x1b");
	CHECK(a.prof.d.on && a.prof.d.mode == EM_NONE &&
	          !strcmp(value("mac-vendor"), "-"),
	      "Esc closes it and keeps the editor");
	keys("\rkk\r");
	CHECK(a.prof.d.mode == EM_NONE && !strcmp(value("mac-vendor"), "apple"),
	      "Enter takes the one chosen");
	build();
	int vy = find_row("mac-vendor");
	CHECK(vy > 0 && has(vy, "apple") && has(vy, "laptop, phone, tablet"),
	      "its row says the vendor and what it makes");

	pick("mac-device", 3);
	CHECK(!strcmp(value("mac-device"), "watch") &&
	          !strcmp(value("mac-vendor"), "apple"),
	      "a class the vendor makes keeps it");
	pick("mac-device", 4);
	CHECK(!strcmp(value("mac-device"), "printer") &&
	          !strcmp(value("mac-vendor"), "-") &&
	          !strcmp(a.prof.msg, "apple makes no printer: mac-vendor unset"),
	      "one it does not make unsets it, and says so");
	to_row("mac-vendor");
	keys("\rkk\r");
	CHECK(!strcmp(value("mac-vendor"), "private"),
	      "with a printer, private stays first");
	pick("mac-device", 0);
	CHECK(!strcmp(value("mac-vendor"), "private"), "and goes with any class");
	out.n = 0;
	app_click(&a, ZONE_NODE, key_row("mac-vendor"), 0, &out);
	CHECK(a.prof.d.mode == EM_LIST, "a click on the row opens the list");
	pick("mac-vendor", 2);
	CHECK(!strcmp(value("mac-vendor"), "intel") && a.prof.d.mode == EM_NONE,
	      "and one on a vendor takes it");

	keys("\x13");
	const struct act *x = act_of("PROFILE-SET");
	CHECK(x && !strcmp(x->line, "PROFILE-SET 500-cafe interface wlp3s0 ssid "
	                            "cafe security wpa2 address dhcp dns lease "
	                            "autoconnect yes trusted no mac random tor on "
	                            "mac-vendor intel mac-device laptop"),
	      "both are saved with the profile");
	out.n = 0;
	model_sent(&a.m, REQ_SAVE);
	app_line(&a, "ERROR key mac-vendor intel makes no laptop", 0, &out);
	build();
	vy = find_row("mac-vendor");
	CHECK(!strcmp(a.prof.d.err_key, "mac-vendor") && vy > 0 &&
	          has(vy, "intel makes no laptop"),
	      "a refusal lands on its row");

	to_row("mac");
	keys("h");
	CHECK(!strcmp(value("mac"), "keep") && key_row("mac-device") < 0 &&
	          key_row("mac-vendor") < 0 && !add_offers("mac-device") &&
	          !add_offers("mac-vendor"),
	      "with mac keep, neither row nor a way to add them");
	keys("\x13");
	x = act_of("PROFILE-SET");
	CHECK(x && !strstr(x->line, "mac-vendor") && !strstr(x->line, "mac-device"),
	      "nor are they sent");
	keys("ll");
	CHECK(!strcmp(value("mac"), "stable") && key_row("mac-device") >= 0 &&
	          !strcmp(value("mac-vendor"), "intel"),
	      "with stable they come back as they were");

	a.m.nvendor = 0;
	CHECK(options("mac-vendor") == 4 && !strcmp(opts[0], OPT_PRIVATE) &&
	          !strcmp(opts[1], "any") && !strcmp(opts[2], OPT_OTHER) &&
	          !strcmp(opts[3], OPT_UNSET),
	      "without VENDORS, the values of the key, private first, and other");
	to_row("mac-vendor");
	keys("\rjj");
	CHECK(a.prof.d.mode == EM_LIST && a.prof.d.choice == 2, "other is chosen");
	keys("\r");
	build();
	vy = find_row("mac-vendor");
	CHECK(a.prof.d.mode == EM_TEXT && vy > 0 && has(vy, "\xe2\x96\x8f"),
	      "and Enter writes the vendor in its row");
	keys("fitbit\r");
	CHECK(a.prof.d.mode == EM_NONE && !strcmp(value("mac-vendor"), "fitbit"),
	      "which takes it");
	answer(REQ_VENDORS, v_vendors);

	keys("\x1b\x1b");
	CHECK(!a.prof.d.on, "out of the editor");
	a.w = 100;
	a.h = 40;
	build();
	int cy = find_row("500 cafe"), ay = find_row("510 ana");
	CHECK(cy > 0 && has(cy, "random") && has(cy, "phone \xc2\xb7 apple") &&
	          ay > 0 && has(ay, "stable  watch  manual") && !has(ay, "any") &&
	          !has(ay, "\xc2\xb7"),
	      "the list says the class and the vendor by the mac");
	int by = find_row("root");
	CHECK(by > 0 && has(by, "watch \xc2\xb7 garmin"), "and of a base");
	a.w = 100;
	a.h = 24;
	build();
	CHECK(find_row("mac random (phone \xc2\xb7 apple)") >= 0,
	      "small, the card of the cursor too");

	a.prof.cur[0] = '\0';
	a.prof.row = 2;
	keys("\r");
	CHECK(a.prof.d.on && a.prof.d.is_base &&
	          key_row("mac-device") == key_row("mac") + 1 &&
	          !strcmp(value("mac-device"), "watch"),
	      "a base has the rows too");
	pick("mac-device", 4);
	CHECK(!strcmp(value("mac-vendor"), "-") &&
	          !strcmp(a.prof.msg, "garmin makes no printer: mac-vendor unset"),
	      "and the same reset");
	a.askpass = 1;
	keys("\x13");
	x = act_of("base");
	CHECK(x && x->kind == ACT_SUDO &&
	          !strcmp(x->line,
	                  "base\nset\nwlp3s0\nmetric\n600\nwifi\nyes\nmac\n"
	                  "random\nmac-device\nprinter"),
	      "saved through sudo with its class");
	return test_summary();
}
