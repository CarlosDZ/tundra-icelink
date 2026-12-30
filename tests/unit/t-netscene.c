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

static struct app a;
static struct scene sc;
static char row[4096];

static void start(int w, int h) {
	app_init(&a, w, h);
	a.m.online = 1;
	fx_feed(&a.m, REQ_ALERTS, fx_alerts);
	fx_feed(&a.m, REQ_STATUS, fx_status);
	fx_feed(&a.m, REQ_NETWORKS, fx_networks);
	struct acts out = {0};
	struct key k = {.code = '1', .type = KEY_PRESS};
	app_key(&a, &k, 0, &out);
}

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

static void key(uint32_t code) {
	struct acts out = {0};
	struct key k = {.code = code, .type = KEY_PRESS};
	app_key(&a, &k, 0, &out);
}

int main(void) {
	CHECK(netscene_channel(2437) == 6 && netscene_channel(2484) == 14 &&
	          netscene_channel(5180) == 36 && netscene_channel(5955) == 1 &&
	          netscene_channel(900) == 0,
	      "frequency to channel");

	start(100, 24);
	scene_build(&sc, &a, 3000);
	CHECK(has(SCENE_HEAD, "icelink \xc2\xb7 Network"), "the section on top");
	CHECK(!strncmp(at(4), "   Interfaces   Virtual", 23),
	      "the two tabs, in the panel");
	CHECK(!strncmp(at(6),
	               "    enp8s0 cable \xe2\x94\x80\xe2\x94\x80 100 casa ! "
	               "\xe2\x94\x80\xe2\x94\x80 internet direct",
	               strlen("    enp8s0 cable ── 100 casa ! ── internet direct")),
	      "a cable branch to internet, with the alert");
	CHECK(!strncmp(at(9),
	               "    wlp3s0 wifi \xe2\x94\x80\xe2\x94\x80\xe2\x94\x80 cafe ",
	               strlen("    wlp3s0 wifi ─── cafe ")),
	      "the wifi branch lines up its columns");
	CHECK(has(11, "\xe2\x94\x9c Casa Ana   \xe2\x96\x82"),
	      "a found one hangs from it, bars in a column");
	CHECK(has(13, "\xe2\x94\x9c Libre      ") && has(13, " open"),
	      "an open one says so");
	CHECK(has(4, "more below") && !has(16, "\xe2\x94\x82"),
	      "the tree stops at its panel");
	CHECK(find_row("Old") < 0, "the seventh is not shown");
	CHECK(has(18, "enp8s0") && has(18, "d disconnect") &&
	          has(20, "cable, connected"),
	      "the card of the cursor below, with its keys");
	CHECK(has(23, "hjkl move"), "the keys of the section below");

	const struct layer *tree = layer(LAYER_TREE), *cards = layer(LAYER_CARDS),
	                   *card = layer(LAYER_CARD);
	CHECK(tree && tree->row == SCENE_SUB &&
	          !strcmp(sc.s[tree->first].line, "focus"),
	      "the tree is a panel, with the focus");
	CHECK(cards && cards->row == 6 && cards->col == 0 && cards->n == 9,
	      "a small card for every node in sight in one layer");
	CHECK(card && !card->above && card->row == 17 &&
	          !strcmp(sc.s[card->first].line, "border"),
	      "the card is a panel below");
	CHECK(cards && !strcmp(sc.s[cards->first].line, "focus") &&
	          !strcmp(sc.s[cards->first + 1].line, "border"),
	      "the cursor has the focus");

	const struct zone *z = scene_zone(&sc, 5, 6);
	CHECK(z && z->kind == ZONE_NODE && z->ref == 0, "a node is a zone");
	z = scene_zone(&sc, 17, 4);
	CHECK(z && z->kind == ZONE_TAB && z->ref == 1, "a tab is a zone");
	z = scene_zone(&sc, card->col + 2, card->row + 1);
	CHECK(z && z->kind == ZONE_NONE, "the card takes its clicks");

	snprintf(a.net.cur, sizeof(a.net.cur), "i:wlp3s0");
	scene_build(&sc, &a, 3000);
	int r = find_row("last search");
	CHECK(r >= 0 && has(r, "last search 15 s ago"),
	      "the age of the list grows with the time");
	CHECK(find_row("s search") >= 0, "a wifi interface can search");
	a.net.nscanning = 1;
	snprintf(a.net.scanning[0], MODEL_NAME, "wlp3s0");
	scene_build(&sc, &a, 3000);
	CHECK(has(9, "wlp3s0 wifi, searching") &&
	          find_row("connected \xc2\xb7 searching") >= 0,
	      "while it searches, its card says so");
	a.net.nscanning = 0;

	snprintf(a.m.ifs[1].radio, sizeof(a.m.ifs[1].radio), "airplane");
	scene_build(&sc, &a, 3000);
	CHECK(has(9, "wlp3s0 wifi, airplane") && find_row("radio airplane") >= 0 &&
	          find_row("w airplane") >= 0,
	      "the airplane mode is on its card");
	snprintf(a.m.ifs[1].radio, sizeof(a.m.ifs[1].radio), "on");

	snprintf(a.net.cur, sizeof(a.net.cur), "f:wlp3s0:Uni");
	scene_build(&sc, &a, 3000);
	CHECK(find_row("enterprise is not supported yet") >= 0,
	      "an enterprise card says it is not supported");
	snprintf(a.net.cur, sizeof(a.net.cur), "f:wlp3s0:02:00:00:00:07:00");
	scene_build(&sc, &a, 3000);
	CHECK(find_row("hidden, bssid 02:00:00:00:07:00") >= 0,
	      "a hidden card says it is hidden");

	snprintf(a.net.cur, sizeof(a.net.cur), "f:wlp3s0:Hotel%%20Sol");
	key(KEY_ENTER);
	key('a');
	key('b');
	scene_build(&sc, &a, 3000);
	r = find_row("password");
	CHECK(r == 11 && has(r, "password \xe2\x97\x8f\xe2\x97\x8f") &&
	          !has(r, "ab"),
	      "the field is beside its network, a dot each");
	CHECK(layer(LAYER_FIELD) &&
	          !strcmp(sc.s[layer(LAYER_TREE)->first].line, "border"),
	      "it takes the focus");
	CHECK(has(23, "hold Ctrl+R show"), "and says its keys");
	a.net.field.show = 1;
	scene_build(&sc, &a, 3000);
	CHECK(has(11, "password ab"), "Ctrl+R held shows it");
	key(KEY_ESC);

	a.net.msg_err = 1;
	snprintf(a.net.msg, sizeof(a.net.msg), "key passphrase too short");
	scene_build(&sc, &a, 3000);
	CHECK(has(22, "key passphrase too short") &&
	          sc.cells[22 * sc.w + 1].fg == FG_RED,
	      "an error is said in red");
	a.net.msg[0] = '\0';

	start(50, 24);
	snprintf(a.net.cur, sizeof(a.net.cur), "f:wlp3s0:Libre");
	scene_build(&sc, &a, 3000);
	CHECK(has(17, "  Libre") && has(19, "bssid 02:00:00:00:06:00") &&
	          has(20, "signal -52 dBm"),
	      "a narrow window puts the card below, in lines");

	start(140, 24);
	scene_build(&sc, &a, 3000);
	card = layer(LAYER_CARD);
	r = find_row("cable, connected");
	CHECK(card && card->row == SCENE_SUB && card->col > 80 && r >= 0 &&
	          strstr(at(r), "cable, connected") - row > 80,
	      "a wide window puts the card on the right");

	start(100, 16);
	scene_build(&sc, &a, 3000);
	card = layer(LAYER_CARD);
	CHECK(card && !strcmp(sc.s[card->first].line, "focus") &&
	          card->row == 6 && card->col > 50 &&
	          find_row("cable, connected") == 8,
	      "a short one floats it by its node");

	start(100, 10);
	snprintf(a.net.cur, sizeof(a.net.cur), "m:wlp3s0");
	scene_build(&sc, &a, 3000);
	CHECK(find_row("+1 more") >= 6 && find_row("+1 more") < 8 &&
	          has(4, "more above"),
	      "a long map follows the cursor");

	start(100, 24);
	key(KEY_TAB);
	app_ip(&a, IP_LINKS,
	       "3 - docker0 DOWN 02:42:ac:11:00:01 ethernet <> kind bridge by "
	       "docker (deduced)\n"
	       "4 - veth1 UP 7a:1c:00:00:00:02 ethernet <> master docker0 kind "
	       "veth by docker (deduced)\n");
	app_ip(&a, IP_ADDRS, "docker0:\n\t172.17.0.1/16 global\n");
	scene_build(&sc, &a, 3000);
	CHECK(has(6, "docker0 bridge 172.17.0.1/16"), "a virtual one, its address");
	CHECK(has(8, "\xe2\x94\x94 veth1 veth"), "what is joined to it hangs");
	CHECK(find_row("made by docker (deduced)") >= 0,
	      "its card says who made it");
	a.net.nvirt = 0;
	scene_build(&sc, &a, 3000);
	CHECK(has(6, "no virtual interfaces"), "none, it says so");

	start(100, 24);
	struct acts out = {0};
	const char *const rich[] = {
	    "iface wlp3s0 state connected profile 500-cafe address 10.80.0.119/24 "
	    "trusted no override - alert - ssid Cafe bssid 02:00:00:00:01:00 radio "
	    "on kind wifi signal -61 bars 3 mac 02:aa:bb:cc:dd:ee mac-kind random "
	    "mac-vendor Intel%20Corporate security wpa3 channel 11 gateway "
	    "10.80.0.1 dns 1.1.1.1,9.9.9.9 up 3600 lease 7200 tor off tor-progress "
	    "- tor-bridge - tor-from - scanning yes base-tor on base-mac random "
	    "base-mac-vendor - ssid-safe Cafe%20%28safe%29 ssid-marks mixed",
	    "OK", NULL};
	model_sent(&a.m, REQ_STATUS);
	for (int i = 0; rich[i]; i++)
		app_line(&a, rich[i], 1000, &out);
	const char *const found[] = {
	    "scan wlp3s0 age 0",
	    "network wlp3s0 ssid Cafe bssid 02:00:00:00:01:00 freq 2462 signal -61 "
	    "security wpa3 profile 500-cafe hidden no ssid-safe Cafe%20%28safe%29 "
	    "ssid-marks mixed",
	    "network wlp3s0 ssid Lure bssid 02:00:00:00:09:00 freq 2412 signal -50 "
	    "security wpa2 profile - hidden yes ssid-safe L%CE%BFre ssid-marks "
	    "confusable",
	    "OK", NULL};
	model_sent(&a.m, REQ_NETWORKS);
	for (int i = 0; found[i]; i++)
		app_line(&a, found[i], 1000, &out);
	scene_build(&sc, &a, 62000);
	r = find_row("wlp3s0 wifi, searching");
	CHECK(
	    r >= 0 &&
	        has(r, "Cafe (safe) \xe2\x96\x82\xe2\x96\x84\xe2\x96\x86"
	               "\xe2\x96\x88 [mixed]"),
	    "the safe name, the bars of the state and the marks");
	int col = 0;
	while (col < sc.w && sc.cells[r * sc.w + col].ch[0] != '[')
		col++;
	CHECK(col < sc.w && sc.cells[r * sc.w + col].fg == FG_RED,
	      "the marks in red");
	snprintf(a.net.cur, sizeof(a.net.cur), "i:wlp3s0");
	scene_build(&sc, &a, 62000);
	CHECK(find_row("mac 02:aa:bb:cc:dd:ee random (Intel Corporate)") >= 0 &&
	          find_row("base: tor on, mac random") >= 0 &&
	          find_row("  searching") >= 0,
	      "the interface: its mac, its base, and the search networkd says");
	const char *const classed[] = {
	    "iface wlp3s0 state connected profile 500-cafe address 10.80.0.119/24 "
	    "trusted no override - alert - ssid Cafe bssid 02:00:00:00:01:00 radio "
	    "on kind wifi mac 3c:22:fb:01:02:03 mac-kind random mac-vendor apple "
	    "base-tor - base-mac random base-mac-vendor garmin ssid-safe Cafe "
	    "ssid-marks - mac-device phone base-mac-device watch",
	    "OK", NULL};
	model_sent(&a.m, REQ_STATUS);
	for (int i = 0; classed[i]; i++)
		app_line(&a, classed[i], 1000, &out);
	scene_build(&sc, &a, 62000);
	CHECK(find_row("mac 3c:22:fb:01:02:03 random (phone \xc2\xb7 apple)") >=
	              0 &&
	          find_row("base: tor -, mac random (watch \xc2\xb7 garmin)") >= 0,
	      "the class and the vendor of the mac and of its base");
	const char *const private[] = {
	    "iface wlp3s0 state connected profile 500-cafe address 10.80.0.119/24 "
	    "trusted no override - alert - ssid Cafe bssid 02:00:00:00:01:00 radio "
	    "on kind wifi mac 3e:22:fb:01:02:03 mac-kind stable mac-vendor private "
	    "base-tor - base-mac - base-mac-vendor - ssid-safe Cafe ssid-marks - "
	    "mac-device - base-mac-device -",
	    "OK", NULL};
	model_sent(&a.m, REQ_STATUS);
	for (int i = 0; private[i]; i++)
		app_line(&a, private[i], 1000, &out);
	scene_build(&sc, &a, 62000);
	CHECK(find_row("mac 3e:22:fb:01:02:03 stable (private)") >= 0,
	      "a private one says so");
	model_sent(&a.m, REQ_STATUS);
	for (int i = 0; rich[i]; i++)
		app_line(&a, rich[i], 1000, &out);
	snprintf(a.net.cur, sizeof(a.net.cur), "n:wlp3s0");
	scene_build(&sc, &a, 62000);
	r = find_row("suspicious name [mixed]");
	col = 0;
	while (r >= 0 && col < sc.w && sc.cells[r * sc.w + col].ch[0] != 's')
		col++;
	CHECK(r >= 0 && col < sc.w && sc.cells[r * sc.w + col].fg == FG_RED,
	      "the active network warns of its name");
	CHECK(find_row("security wpa3") >= 0 &&
	          find_row("channel 11, -61 dBm") >= 0 &&
	          find_row("gateway 10.80.0.1") >= 0 &&
	          find_row("dns 1.1.1.1, 9.9.9.9") >= 0 &&
	          find_row("profile 500-cafe, trusted no") >= 0,
	      "the active network, from the state");
	CHECK(find_row("connected 1 h 01 min") >= 0 &&
	          find_row("lease 1 h 58 min left") >= 0,
	      "the times count from the answer");
	snprintf(a.net.cur, sizeof(a.net.cur), "f:wlp3s0:Lure");
	scene_build(&sc, &a, 62000);
	CHECK(find_row("\xe2\x94\x94 L\xce\xbfre") >= 0 &&
	          find_row("[confusable]") >= 0,
	      "a found one by its safe name");
	CHECK(find_row("suspicious name [confusable]") >= 0 &&
	          find_row("hidden, bssid 02:00:00:00:09:00") >= 0,
	      "a found one warns, and says it is hidden");
	app_line(&a, "event state wlp3s0 configuring", 70000, &out);
	CHECK(!strcmp(model_iface(&a.m, "wlp3s0")->state, "configuring"),
	      "event state changes it at once");

	char span[32];
	netscene_span(59, span, sizeof(span));
	CHECK(!strcmp(span, "59 s"), "seconds");
	netscene_span(3599, span, sizeof(span));
	CHECK(!strcmp(span, "59 min"), "minutes");
	netscene_span(90061, span, sizeof(span));
	CHECK(!strcmp(span, "1 d 1 h"), "days");

	scene_free(&sc);
	return test_summary();
}
