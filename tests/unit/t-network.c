#include "app.c"
#include "ipout.c"
#include "keys.c"
#include "model.c"
#include "modelrule.c"
#include "modeltor.c"
#include "netmap.c"
#include "network.c"
#include "profiles.c"
#include "proto.c"
#include "test.h"
#include "text.c"
#include "torfind.c"
#include "torui.c"
#include "icewall.c"
#include "width.c"

#include "net-fixture.h"

static struct app a;
static struct acts out;
static struct netmap map;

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

static void line(const char *s) {
	out.n = 0;
	app_line(&a, s, 0, &out);
}

static int sent(const char *want) {
	for (int i = 0; i < out.n; i++)
		if (out.a[i].kind == ACT_SEND && !strcmp(out.a[i].line, want))
			return 1;
	return 0;
}

static void start(void) {
	app_init(&a, 100, 30);
	a.m.online = 1;
	fx_feed(&a.m, REQ_ALERTS, fx_alerts);
	fx_feed(&a.m, REQ_STATUS, fx_status);
	fx_feed(&a.m, REQ_NETWORKS, fx_networks);
	keys("1");
}

static void go(const char *key) {
	snprintf(a.net.cur, sizeof(a.net.cur), "%s", key);
}

static const struct {
	const char *from, *keys, *want;
	const char *desc;
} moves[] = {
    {"", "", "i:enp8s0", "the cursor starts on the first interface"},
    {"i:enp8s0", "l", "n:enp8s0", "l follows the branch"},
    {"i:enp8s0", "ll", "w:enp8s0", "to internet"},
    {"w:enp8s0", "l", "w:enp8s0", "and stops there"},
    {"w:enp8s0", "hh", "i:enp8s0", "h goes back"},
    {"w:enp8s0", "j", "w:wlp3s0", "j goes to the next branch, same column"},
    {"n:wlp3s0", "j", "f:wlp3s0:Casa%20Ana", "then down the found ones"},
    {"f:wlp3s0:Casa%20Ana", "k", "n:wlp3s0", "k goes back up"},
    {"i:enp8s0", "k", "i:enp8s0", "the top holds"},
    {"n:enp8s0", "\x1b[B", "n:wlp3s0", "the arrows move too"},
};

int main(void) {
	start();
	CHECK(a.sec == SEC_NETWORK && sent("NETWORKS") &&
	          out.a[0].req == REQ_NETWORKS,
	      "opening asks for the last list");

	for (size_t i = 0; i < sizeof(moves) / sizeof(moves[0]); i++) {
		go(moves[i].from);
		keys(moves[i].keys);
		network_map(&a, &map);
		int cur = network_cursor(&a, &map);
		CHECK(cur >= 0 && !strcmp(map.n[cur].key, moves[i].want),
		      moves[i].desc);
	}

	go("n:enp8s0");
	keys("d");
	CHECK(sent("DISCONNECT enp8s0"), "d disconnects, without asking");
	go("f:wlp3s0:Casa%20Ana");
	keys("d");
	CHECK(out.n == 0, "d on a found network does nothing");
	go("f:wlp3s0:Casa%20Ana");
	keys("\r");
	CHECK(sent("CONNECT 510-ana wlp3s0"), "Enter on a known one connects it");
	go("f:wlp3s0:Casa%20Ana");
	keys("c");
	CHECK(sent("CONNECT 510-ana wlp3s0"), "c too");

	go("f:wlp3s0:Libre");
	keys("\r");
	CHECK(sent("PROFILE-NEW interface wlp3s0 ssid Libre") &&
	          out.a[0].req == REQ_NEW && !out.a[0].secret,
	      "an open one makes its profile without asking");
	model_sent(&a.m, REQ_NEW);
	line("profile 500-libre interface wlp3s0 ssid Libre security open");
	line("OK");
	CHECK(sent("CONNECT 500-libre wlp3s0"), "and connects it once made");
	line("event connected wlp3s0 500-libre address 10.80.0.5/24");
	CHECK(!sent("CONNECT 500-libre wlp3s0"), "only once");

	go("f:wlp3s0:Uni");
	keys("\r");
	CHECK(out.n == 0 && a.net.msg_err &&
	          !strcmp(a.net.msg, "enterprise networks are not supported"),
	      "enterprise is not connected, and it says so");
	go("m:wlp3s0");
	keys("\r");
	CHECK(a.net.nmore == 1 && !strcmp(a.net.more[0], "wlp3s0"),
	      "Enter on +N more opens the rest");
	go("f:wlp3s0:Old");
	keys("c");
	CHECK(out.n == 0 && !strcmp(a.net.msg, "wep networks are not supported"),
	      "nor wep, the seventh");
	go("f:wlp3s0:02:00:00:00:07:00");
	keys("\r");
	CHECK(out.n == 0 && !strcmp(a.net.msg, "a hidden network needs its name"),
	      "a hidden one needs its name");
	keys("j");
	CHECK(!a.net.msg[0], "the message goes with the next key");

	go("f:wlp3s0:Hotel%20Sol");
	keys("\r");
	CHECK(a.net.field.on && out.n == 0 &&
	          !strcmp(a.net.field.ssid, "Hotel%20Sol"),
	      "a protected one asks for its password");
	keys("se cret");
	CHECK(a.net.field.len == 7 && !a.net.field.show, "it is typed, hidden");
	keys("\x1b[114;5u");
	CHECK(a.net.field.show, "Ctrl+R held shows it");
	keys("\x1b[114;5:2u");
	CHECK(a.net.field.show, "while it repeats");
	keys("\x1b[114;5:3u");
	CHECK(!a.net.field.show, "and hides it when let go");
	keys("\x7f");
	CHECK(a.net.field.len == 6, "Backspace takes one off");
	keys("j\x1b[200~x\ty\x1b[201~");
	CHECK(a.net.field.len == 9 && !strcmp(a.net.field.text, "se crejxy"),
	      "j is a letter there, and a paste drops its controls");
	keys("\x1b[106;5u");
	CHECK(a.net.field.len == 9, "a Ctrl key is not typed");
	keys("\r");
	CHECK(sent("PROFILE-NEW interface wlp3s0 ssid Hotel%20Sol "
	           "passphrase se%20crejxy") &&
	          out.a[0].secret,
	      "Enter makes the profile with it");
	CHECK(!a.net.field.on && !a.net.field.len && !a.net.field.text[0],
	      "and forgets it");
	model_sent(&a.m, REQ_NEW);
	line("ERROR key passphrase too short");
	CHECK(a.net.msg_err && !strcmp(a.net.msg, "key passphrase too short") &&
	          !a.net.connect_if[0],
	      "a refused profile says why and connects nothing");

	go("f:wlp3s0:Hotel%20Sol");
	keys("\rab\x1b");
	CHECK(!a.net.field.on && a.sec == SEC_NETWORK,
	      "Esc leaves the field first");
	keys("\x1b");
	CHECK(a.sec == SEC_MENU, "then the section");
	keys("1");

	go("i:wlp3s0");
	keys("s");
	CHECK(sent("SCAN wlp3s0") && a.net.nscanning == 1,
	      "s searches on that interface");
	line("event scan wlp3s0");
	CHECK(sent("NETWORKS") && a.net.nscanning == 0,
	      "the end of the search asks for the list");
	go("n:enp8s0");
	keys("s");
	CHECK(sent("SCAN") && a.net.nscanning == 1, "elsewhere s searches all");
	line("event scan wlp3s0");

	go("f:wlp3s0:Casa%20Ana");
	keys("p");
	CHECK(a.sec == SEC_PROFILES && !strcmp(a.prof.cur, "p:510-ana") &&
	          sent("PROFILES"),
	      "p takes a known one to its profile");
	a.sec = SEC_NETWORK;
	go("n:wlp3s0");
	keys("p");
	CHECK(a.sec == SEC_PROFILES && !strcmp(a.prof.cur, "p:500-cafe"),
	      "and the active one");
	a.sec = SEC_NETWORK;
	go("f:wlp3s0:Libre");
	keys("p");
	CHECK(a.sec == SEC_NETWORK, "one without a profile stays");

	keys("\t");
	CHECK(a.net.tab == 1 && out.n == 3 && out.a[0].kind == ACT_IP &&
	          out.a[0].ip == IP_LINKS && out.a[2].ip == IP_ROUTES,
	      "Tab goes to the virtual ones and reads them");
	app_ip(&a, IP_LINKS,
	       "3 - docker0 DOWN 02:42:ac:11:00:01 ethernet <> kind bridge by "
	       "docker (deduced)\n");
	CHECK(a.net.nvirt == 1, "what tundra-ip says is kept");
	keys("d");
	CHECK(out.n == 0, "the virtual ones are only seen");
	keys("\t");
	CHECK(a.net.tab == 0 && out.n == 0, "Tab comes back");

	go("n:wlp3s0");
	keys("w");
	CHECK(sent("AIRPLANE on") && out.a[0].req == REQ_AIRPLANE,
	      "w on a wifi one turns every radio off");
	model_sent(&a.m, REQ_AIRPLANE);
	line("OK");
	CHECK(sent("STATUS"), "and asks how they are");
	snprintf(a.m.ifs[1].radio, sizeof(a.m.ifs[1].radio), "airplane");
	go("i:wlp3s0");
	keys("w");
	CHECK(sent("AIRPLANE off"), "w again turns them on");
	snprintf(a.m.ifs[1].radio, sizeof(a.m.ifs[1].radio), "on");
	go("n:enp8s0");
	keys("w");
	CHECK(out.n == 0, "on a cable one w does nothing");

	a.m.ifs[1].state[0] = '\0';
	snprintf(a.m.ifs[1].state, sizeof(a.m.ifs[1].state), "connecting");
	a.net.polled_at = 0;
	CHECK(app_next_ms(&a, 500) == 1500, "while connecting it wakes");
	out.n = 0;
	app_tick(&a, 1999, &out);
	CHECK(out.n == 0, "not before its time");
	app_tick(&a, 2000, &out);
	CHECK(sent("STATUS") && out.a[0].req == REQ_STATUS,
	      "then asks for the status");
	snprintf(a.m.ifs[1].state, sizeof(a.m.ifs[1].state), "connected");
	CHECK(app_next_ms(&a, 2000) < 0, "connected, it sleeps");

	go("f:wlp3s0:Hotel%20Sol");
	keys("\r\x03");
	CHECK(out.n == 1 && out.a[0].kind == ACT_QUIT,
	      "Ctrl+C quits from the field");
	start();
	go("n:wlp3s0");
	keys("t");
	CHECK(sent("TOR wlp3s0 on") && out.a[0].req == REQ_TOR_SET,
	      "t puts tor on the connection");
	line("event tor on progress 100 iface wlp3s0 bridge - from switch");
	go("t:wlp3s0");
	keys("t");
	CHECK(sent("TOR wlp3s0 off"), "and takes it off");
	model_sent(&a.m, REQ_TOR_SET);
	line("OK");
	CHECK(sent("TOR"), "then asks for its state");
	model_sent(&a.m, REQ_TOR);
	line("ERROR unknown command");
	CHECK(!a.net.msg[0], "a tundra-networkd without tor says nothing");
	model_sent(&a.m, REQ_TOR_SET);
	line("ERROR no connection on the interface");
	CHECK(!strcmp(a.net.msg, "no connection on the interface") && a.net.msg_err,
	      "a refusal is said");
	return test_summary();
}
