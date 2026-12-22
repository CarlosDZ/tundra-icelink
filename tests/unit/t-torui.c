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
static struct acts out;
static struct scene sc;
static char row[4096];

static const char *const circuits[] = {
    "circuit 7 BUILT purpose GENERAL path $AAAA,$BBBB,$CCCC names "
    "alpha,beta,gamma countries de,nl,?? program git target "
    "github.com%3A443 pq yes",
    "circuit 8 BUILT purpose GENERAL path $DDDD,$EEEE,$FFFF names d,e,f "
    "countries fr,se,us program curl target example.org%3A80 target-marks "
    "mixed,bidi pq no",
    "circuit 9 EXTENDED purpose HS_CLIENT_REND path $1,$2 names a,b "
    "countries ch,at program - target - pq no",
    "OK",
    NULL,
};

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

static const char *at(int y) {
	scene_row(&sc, y, row, sizeof(row));
	return row;
}

static int find_row(const char *s) {
	for (int y = 0; y < sc.h; y++)
		if (strstr(at(y), s))
			return y;
	return -1;
}

static void build(void) { scene_build(&sc, &a, 0); }

int main(void) {
	app_init(&a, 100, 24);
	a.m.online = 1;
	fx_feed(&a.m, REQ_STATUS, fx_status);
	keys("3");
	CHECK(a.sec == SEC_TOR && sent("TOR") && sent("TOR-CIRCUITS") &&
	          sent("PROFILES"),
	      "opening asks for tor, its circuits and the profiles");
	answer(REQ_TOR, (const char *const[]){"tor on progress 100 iface wlp3s0 "
	                                      "bridge snowflake from switch",
	                                      "OK", NULL});
	answer(REQ_CIRCUITS, circuits);
	answer(REQ_PROFILES,
	       (const char *const[]){"profile 100-casa interface enp8s0 "
	                             "autoconnect yes trusted yes ssid - security "
	                             "- mac - tor -",
	                             "profile 500-cafe interface wlp3s0 "
	                             "autoconnect yes trusted no ssid cafe "
	                             "security wpa2 mac - tor on",
	                             "OK", NULL});
	build();
	CHECK(!strcmp(at(1), " tor on \xc2\xb7 wlp3s0 \xc2\xb7 bridge snowflake "
	                     "\xc2\xb7 from the switch"),
	      "the state of tor on top");
	CHECK(find_row("de alpha \xe2\x94\x80 nl beta \xe2\x94\x80 ?? gamma") ==
	              3 &&
	          strstr(at(3), "git \xe2\x86\x92 github.com:443"),
	      "a circuit per row, with its relays and what it carries");
	CHECK(strstr(at(4), "curl \xe2\x86\x92 example.org:80 [mixed, bidi]") &&
	          strstr(at(5), "HS_CLIENT_REND"),
	      "the marks of a text after it, and the purpose when it carries "
	      "nothing known");
	CHECK(find_row("bridge, relay 1 of 3") > 3 &&
	          find_row("post-quantum entry") > 3 &&
	          find_row("guards usable") < 0,
	      "the card of the relay under the cursor");
	line("event tor on progress 100 iface wlp3s0 bridge - from profile guards "
	     "2871/3186");
	build();
	CHECK(find_row("guard, relay 1 of 3") > 3 &&
	          find_row("2871 of 3186 guards usable") > 3,
	      "a guard says how many there are");

	keys("j");
	CHECK(!strcmp(a.tor.cur, "8") && a.tor.hop == 0, "j goes to the next");
	keys("ll");
	CHECK(a.tor.hop == 2, "l walks to the exit");
	keys("l");
	CHECK(a.tor.hop == 2, "and stops there");
	build();
	CHECK(find_row("exit, relay 3 of 3") > 0, "the card follows");
	keys("hk");
	CHECK(!strcmp(a.tor.cur, "7") && a.tor.hop == 0,
	      "another circuit starts at its entry");

	keys("/ExAm");
	CHECK(a.tor.searching && !strcmp(a.tor.cur, "8"),
	      "/ takes the circuit of what is written, as it is written");
	keys("\x1b");
	CHECK(!a.tor.searching && !strcmp(a.tor.cur, "7"), "Esc goes back");
	keys("/git\r");
	CHECK(!a.tor.searching && !strcmp(a.tor.cur, "7"), "Enter keeps it");

	line("event circuit 7 CLOSED purpose GENERAL path - names - countries - "
	     "program - target - pq no");
	CHECK(torui_cursor(&a) == 0 && !strcmp(a.m.t.circ[0].id, "8"),
	      "a closed circuit leaves the cursor on the first");

	keys("n");
	CHECK(sent("TOR-IDENTITY") && out.a[0].req == REQ_IDENTITY,
	      "n asks a new identity");
	answer(REQ_IDENTITY,
	       (const char *const[]){"ERROR new identity in 7 s", NULL});
	CHECK(a.tor.msg_err && !strcmp(a.tor.msg, "new identity in 7 s"),
	      "too soon, it says when");
	keys("p");
	CHECK(!strcmp(a.tor.msg, "the portal mode needs tundra-caribou"),
	      "p waits for caribou");

	keys("b");
	CHECK(a.tor.step == TV_KIND, "b asks which bridges");
	keys("j\r");
	CHECK(a.tor.step == TV_PROFILE && !strcmp(a.tor.kind, "webtunnel"),
	      "then where to save them");
	build();
	CHECK(find_row("500-cafe active") > 0, "the active one first");
	keys("\r");
	CHECK(sent("TOR-MOAT webtunnel") && a.tor.step == TV_WAIT &&
	          !strcmp(a.tor.profile, "500-cafe"),
	      "and moat is asked");
	answer(REQ_MOAT, (const char *const[]){"OK", NULL});
	line("event moat captcha");
	CHECK(sent("TOR-MOAT-CAPTCHA"), "its captcha is fetched");
	answer(REQ_CAPTCHA, (const char *const[]){"captcha 1/2 QUJD",
	                                          "captcha 2/2 REVG", "OK", NULL});
	CHECK(a.tor.step == TV_ANSWER, "then answered");
	build();
	CHECK(sc.nim == 1 && sc.im[0].id == TORSCENE_CAPTCHA &&
	          sc.im[0].nchunk == 2,
	      "the picture goes to frost");
	struct screen scr = {0};
	struct buf b = {0};
	screen_encode(&scr, &sc, &b);
	CHECK(b.s && strstr(b.s, "\x1b_frost image 2 part QUJD\x1b\\") &&
	          strstr(b.s, "\x1b_frost image 2 data REVG\x1b\\") &&
	          strstr(b.s, "; draw 2 "),
	      "in its pieces, and drawn in the box");
	buf_free(&b);
	b = (struct buf){0};
	screen_encode(&scr, &sc, &b);
	CHECK(!b.s || !strstr(b.s, "image 2 part"), "only once");
	buf_free(&b);
	keys("x7 Kq\r");
	CHECK(sent("TOR-MOAT-SOLVE 500-cafe x7%20Kq") && a.tor.step == TV_WAIT &&
	          !a.tor.answer[0],
	      "Enter sends the answer");
	answer(REQ_SOLVE, (const char *const[]){"OK", NULL});
	line("event moat wrong");
	CHECK(a.tor.msg_err, "a wrong one is said");
	line("event moat captcha");
	CHECK(sent("TOR-MOAT-CAPTCHA"), "and the next captcha fetched");
	answer(REQ_CAPTCHA, (const char *const[]){"captcha 1/1 QUJD", "OK", NULL});
	keys("abc\r");
	answer(REQ_SOLVE, (const char *const[]){"OK", NULL});
	line("event moat bridges 500-cafe 2");
	CHECK(a.tor.step == TV_NONE &&
	          !strcmp(a.tor.msg, "2 bridges saved in 500-cafe"),
	      "the bridges, saved");
	build();
	b = (struct buf){0};
	screen_encode(&scr, &sc, &b);
	CHECK(b.s && strstr(b.s, "\x1b_frost image 2 drop\x1b\\"),
	      "and the picture let go");
	buf_free(&b);
	screen_forget(&scr);

	keys("b\r\r");
	answer(REQ_MOAT, (const char *const[]){"OK", NULL});
	keys("\x1b");
	CHECK(sent("TOR-MOAT-CANCEL") && a.tor.step == TV_NONE, "Esc cancels moat");
	keys("b\r\r");
	answer(REQ_MOAT, (const char *const[]){"ERROR moat busy", NULL});
	CHECK(a.tor.step == TV_NONE && !strcmp(a.tor.msg, "moat busy"),
	      "a refusal ends it");
	keys("\x1b");
	CHECK(a.sec == SEC_MENU, "Esc goes back to the menu");

	static struct tormap tm;
	tm.w = 48;
	tm.h = 20;
	buf_adds(&tm.b64, "QUJD");
	tormap_countries(&tm, "de 24 4\nnl 23 4\nfr 22 6\nse 26 2\nus 8 7\n"
	                      "ch 24 6\nat 25 6\n");
	a.map = &tm;
	keys("3");
	answer(REQ_CIRCUITS, circuits);
	build();
	struct torscene_map mp = torscene_layout(&sc, &a);
	CHECK(mp.on && mp.x == 1 && mp.y == 3 && mp.w == 43 && mp.h == 9,
	      "the map on top, in the shape of its picture");
	CHECK(find_row("   7     BUILT") == 13, "the circuits under it");
	CHECK(strstr(at(4), "guard, relay 1 of 3") >= at(4) + 49,
	      "the card on its right");
	CHECK(sc.nim == 5, "the map, a canvas per circuit and the relay");
	int lyr[3] = {0};
	for (int i = 0; i < sc.nl; i++) {
		lyr[0] +=
		    sc.l[i].id == LAYER_TOR_ONE || sc.l[i].id == LAYER_TOR_ONE + 1;
		lyr[1] += sc.l[i].id == LAYER_TOR_SEL;
		lyr[2] += sc.l[i].id == LAYER_TOR_REST;
	}
	CHECK(lyr[0] == 2 && lyr[1] == 1 && !lyr[2],
	      "a layer per circuit, the chosen one on top");
	struct screen s2 = {0};
	b = (struct buf){0};
	screen_encode(&s2, &sc, &b);
	CHECK(strstr(b.s, "\x1b_frost image 3 data QUJD\x1b\\") &&
	          strstr(b.s, "\x1b_frost image 10 canvas 48 20\x1b\\") &&
	          strstr(b.s, "\x1b_frost image 12 canvas 48 20\x1b\\") &&
	          strstr(b.s, "\x1b_frost image 4 canvas 48 20\x1b\\"),
	      "they go to frost");
	CHECK(strstr(b.s, "draw 3 0.00 0.00 43.00 9.00") &&
	          strstr(b.s, "draw 11 0.00 0.00 43.00 9.00 alpha 70") &&
	          strstr(b.s, "draw 10 0.00 0.00 43.00 9.00;") &&
	          strstr(b.s, "draw 4 "),
	      "the chosen circuit whole, over the others");
	buf_free(&b);
	keys("j");
	build();
	b = (struct buf){0};
	screen_encode(&s2, &sc, &b);
	CHECK(strstr(b.s, "image 4 canvas") && !strstr(b.s, "image 10 canvas") &&
	          !strstr(b.s, "image 11 canvas") && !strstr(b.s, "image 3 "),
	      "another circuit only moves the relay");
	CHECK(strstr(b.s, "draw 10 0.00 0.00 43.00 9.00 alpha 70") &&
	          strstr(b.s, "draw 11 0.00 0.00 43.00 9.00;"),
	      "and the alpha");
	buf_free(&b);
	screen_forget(&s2);
	const char *many[TOR_CIRCUITS + 2];
	static char lines[TOR_CIRCUITS][160];
	for (int i = 0; i < 20; i++) {
		snprintf(lines[i], sizeof(lines[i]),
		         "circuit %d BUILT purpose GENERAL path $A,$B names a,b "
		         "countries de,fr program - target - pq no",
		         100 + i);
		many[i] = lines[i];
	}
	many[20] = "OK";
	many[21] = NULL;
	answer(REQ_CIRCUITS, many);
	build();
	int own = 0, rest = 0, first = -1;
	for (int i = 0; i < sc.nl; i++) {
		own += sc.l[i].id >= LAYER_TOR_ONE && sc.l[i].id < LAYER_TOR_REST;
		if (sc.l[i].id == LAYER_TOR_REST) {
			rest++;
			first = i;
		}
	}
	CHECK(own == TORSCENE_OWN && rest == 1 && sc.l[first].n == 3,
	      "past sixteen, the rest share a layer");
	buf_free(&tm.b64);
	scene_free(&sc);
	return test_summary();
}
