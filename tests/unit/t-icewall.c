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

static struct app a;
static struct acts out;
static struct scene sc;
static char row[4096];

static const char *const status[] = {
    "iface enp8s0 state connected profile 100-casa address 10.79.0.100/24 "
    "trusted yes override - alert - ssid - bssid - radio - tor off",
    "iface wlp3s0 state idle profile - address - trusted no override - "
    "alert - ssid - bssid - radio on tor off",
    "OK", NULL};

static const char *const profs[] = {
    "profile 100-casa interface enp8s0 autoconnect yes trusted yes ssid - "
    "security - mac - tor -",
    "profile 500-casa interface wlp3s0 autoconnect yes trusted no ssid casa "
    "security wpa2 mac random tor -",
    "OK", NULL};

static const char *const rules[] = {
    "onion sshd port 22 target 127.0.0.1:22 closed no closable yes",
    "onion %2Dweb port 80 target unix:/run/web.sock closed no closable no",
    "fixed in accept local",
    "fixed in drop ipv6",
    "root 400-sshd.rules:3 allow direction in interface - protocol tcp port "
    "22 from 192.168.1.0/24 to - profile - active yes",
    "added 7 allow direction in interface - protocol tcp port 8080 from - to "
    "- profile 500-casa active no",
    "added 9 deny direction in interface enp8s0 protocol udp port 53 from - "
    "to - profile 100-casa active yes",
    "fixed in drop rest",
    "fixed out accept local",
    "added 8 deny direction out interface - protocol - port - from - to "
    "10.0.0.5 profile - active yes",
    "default out deny origin added",
    "OK",
    NULL};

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

static void reply(enum req r, const char *s) {
	const char *const lines[] = {s, NULL};
	answer(r, lines);
}

static int sent(const char *want) {
	for (int i = 0; i < out.n; i++)
		if (out.a[i].kind == ACT_SEND && !strcmp(out.a[i].line, want))
			return 1;
	return 0;
}

static int quits(void) {
	for (int i = 0; i < out.n; i++)
		if (out.a[i].kind == ACT_QUIT)
			return 1;
	return 0;
}

static const struct act *sudo(void) {
	for (int i = 0; i < out.n; i++)
		if (out.a[i].kind == ACT_SUDO)
			return &out.a[i];
	return NULL;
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
	app_init(&a, 120, 24);
	a.m.online = 1;
	answer(REQ_STATUS, status);
	keys("4");
	CHECK(sent("RULES") && sent("PROFILES"), "4 opens it and asks the rules");
	answer(REQ_PROFILES, profs);
	answer(REQ_RULES, rules);
	CHECK(a.m.w.n == 11 && a.m.w.r[1].kind == RK_ONION &&
	          !a.m.w.r[1].closable &&
	          !strcmp(a.m.w.r[4].file, "400-sshd.rules:3") &&
	          !strcmp(a.m.w.r[5].profile, "500-casa") && !a.m.w.r[5].active &&
	          !strcmp(a.m.w.r[10].origin, "added"),
	      "the lines of the list");
	char line[PROTO_LINE];
	model_rule_format(&a.m.w.r[4], line, sizeof(line));
	CHECK(!strcmp(line, rules[4]), "a rule goes back as it came");

	int rows[WALL_ROWS];
	CHECK(icewall_rows(&a, WALL_IN, rows, WALL_ROWS) == 8 &&
	          icewall_rows(&a, WALL_OUT, rows, WALL_ROWS) == 3 &&
	          a.m.w.r[rows[2]].kind == RK_DEFAULT,
	      "two columns in the order they apply, the default last");

	build();
	CHECK(strstr(at(4), "In   8 rules") && strstr(at(4), "Out   3 rules"),
	      "the two columns, with how many");
	int r = find_row("sshd  22  \xe2\x86\x92  127.0.0.1:22");
	CHECK(r >= 0 && strstr(at(r), "onion") && strstr(at(r), "open"),
	      "an onion service in the input");
	CHECK(find_row("-web  80") >= 0, "its name decoded");
	r = find_row("allow    tcp 22  from 192.168.1.0/24");
	CHECK(r >= 0 && strstr(at(r), "root"), "a rule of root, with its mark");
	r = find_row("allow    tcp 8080   500 casa");
	int c = r >= 0 ? (int)(strstr(at(r), "tcp 8080") - row) : 0;
	CHECK(r >= 0 && strstr(at(r), "inactive") &&
	          sc.cells[r * sc.w + c].attr & A_DIM,
	      "one tied to a network that is not on, dimmed");
	int ra = find_row("accept   local"), rd = find_row("deny    to 10.0.0.5");
	int rf = find_row("when no rule matches");
	CHECK(ra >= 0 && ra < rd && rd < rf && strstr(at(rf), "from icelink"),
	      "the output, its default last");
	CHECK(find_row("drop    rest") > find_row("udp 53  on enp8s0"),
	      "a row each two lines when they fit");
	CHECK(find_row("tor mode") < 0, "no tor line out of tor mode");
	CHECK(strstr(at(23), "Space close"), "the keys of the cursor");

	keys("j");
	build();
	CHECK(strstr(at(23), "Space") == NULL, "a service icewall cannot close");
	keys(" ");
	CHECK(out.n == 0 && strstr(a.wall.msg, "cannot close"), "it says so");
	keys("k ");
	CHECK(sent("ONION close sshd"), "Space closes a service");
	reply(REQ_ONION, "OK");
	keys("jjjj\r");
	CHECK(!a.wall.d.on && strstr(a.wall.msg, "400-sshd.rules:3"),
	      "a rule of root is changed in its file");
	keys("J");
	CHECK(out.n == 0 && strstr(a.wall.msg, "only the added"),
	      "and does not move");
	keys("j");
	keys("J");
	CHECK(sent("RULE-ORDER 7 down"), "Shift+J moves an added one down");
	keys("K");
	CHECK(sent("RULE-ORDER 7 up"), "and Shift+K up");
	keys("m2\r");
	CHECK(sent("RULE-ORDER 7 2"), "m gives it a place");
	keys("x");
	CHECK(out.n == 0 && strstr(a.wall.msg, "x again deletes rule 7"),
	      "x asks for a second x");
	keys("x");
	CHECK(sent("RULE-DELETE 7"), "and the second deletes it");

	keys("\r");
	CHECK(a.wall.d.on && !strcmp(a.wall.d.id, "7") &&
	          !strcmp(a.wall.d.kv[WK_PROFILE], "500-casa") &&
	          !icewall_dirty(&a.wall.d),
	      "Enter edits an added rule");
	keys("l");
	CHECK(!strcmp(a.wall.d.kv[WK_VERDICT], "deny") && icewall_dirty(&a.wall.d),
	      "l takes the next verdict");
	keys("l");
	CHECK(!strcmp(a.wall.d.kv[WK_VERDICT], "deny"), "and stops at the last");
	keys("\r");
	CHECK(!strcmp(a.wall.d.kv[WK_VERDICT], "allow"), "Enter goes round");
	keys("\r");
	keys("jjj\r");
	keys("q");
	CHECK(!quits() && a.wall.d.mode == WM_TEXT &&
	          a.wall.d.text[strlen(a.wall.d.text) - 1] == 'q',
	      "in a field, q is a letter");
	keys("\x7f\x7f\x7f\x7f\x7f"
	     "443,8443\r");
	CHECK(!strcmp(a.wall.d.kv[WK_PORT], "443,8443"), "the port, written");
	keys("\x13");
	CHECK(sent("RULE-SET 7 deny direction in protocol tcp port 443,8443 "
	           "profile 500-casa"),
	      "Ctrl+S sends it whole");
	reply(REQ_RULE_SET, "ERROR key port invalid port: 8443x");
	CHECK(a.wall.d.on && !strcmp(a.wall.d.err_key, "port") &&
	          !strcmp(a.wall.d.err, "invalid port: 8443x"),
	      "a refusal goes to its row");
	build();
	r = find_row("invalid port: 8443x");
	CHECK(r >= 0 && strstr(at(r), "port"), "and is painted there");
	keys("\x13");
	const char *const saved[] = {
	    "added 7 deny direction in interface - protocol tcp port 443,8443 "
	    "from - to - profile 500-casa active no",
	    "OK", "event icewall", NULL};
	answer(REQ_RULE_SET, saved);
	CHECK(!a.wall.d.on && !strcmp(a.wall.msg, "saved") && sent("RULES"),
	      "saved, it asks the rules again");

	keys("l");
	keys("n");
	CHECK(a.wall.d.on && a.wall.d.is_new && !strcmp(a.wall.d.dir, "out") &&
	          !strcmp(a.wall.d.kv[WK_PROFILE], "100-casa"),
	      "n makes one in the column, on the network in use");
	keys("\x1b");
	CHECK(a.wall.d.on && strstr(a.wall.msg, "Esc again"),
	      "Esc with changes warns");
	keys("\x1b");
	CHECK(!a.wall.d.on, "a second Esc drops it");
	keys("n");
	keys("q");
	CHECK(a.wall.d.on && !quits() && strstr(a.wall.msg, "q again"),
	      "q with changes warns");
	keys("q");
	CHECK(quits(), "and a second q quits");
	keys("\x1b");
	CHECK(!a.wall.d.on, "Esc after the warning drops it");

	keys("hn");
	keys("jjjjjj");
	char opts[WALL_OPTIONS][MODEL_VALUE];
	int no = icewall_options(&a, WK_PROFILE, opts, WALL_OPTIONS);
	CHECK(icewall_choice(&a.wall.d, WK_PROFILE, opts, no) == 1,
	      "the profile starts at the network in use");
	keys("h");
	keys("kkkk");
	keys("l");
	keys("j\r22\r");
	CHECK(!strcmp(a.wall.d.kv[WK_PROFILE], "-") &&
	          !strcmp(a.wall.d.kv[WK_PROTOCOL], "tcp"),
	      "any and tcp");
	keys("\x13");
	CHECK(sent("RULE-ADD allow direction in protocol tcp port 22"),
	      "a new rule");
	reply(REQ_RULE_ADD, "ERROR root required");
	CHECK(!sudo() && strstr(a.wall.msg, "run icelink rule add in allow "
	                                    "protocol tcp port 22 in a terminal"),
	      "without a credentials window, what to run");
	a.askpass = 1;
	keys("\x13");
	reply(REQ_RULE_ADD, "ERROR root required");
	const struct act *x = sudo();
	CHECK(x &&
	          !strcmp(x->line, "rule\nadd\nin\nallow\nprotocol\ntcp\nport\n22"),
	      "with one, sudo -A icelink and the subcommand");
	CHECK(a.sudo_busy && a.sudo_for == SEC_ICEWALL, "asking for root");
	keys("\x13");
	CHECK(out.n == 0 && strstr(a.wall.msg, "still asking"), "only once");
	out.n = 0;
	app_sudo_done(&a, 1, "sudo: a password is required\n", &out);
	CHECK(a.wall.d.on && strstr(a.wall.msg, "password is required") &&
	          sent("RULES"),
	      "without the password it is not saved");
	keys("\x13");
	reply(REQ_RULE_ADD, "ERROR root required");
	out.n = 0;
	app_sudo_done(&a, 0,
	              "added 12 allow direction in interface - protocol tcp port "
	              "22 from - to - profile - active yes\n",
	              &out);
	CHECK(!a.wall.d.on && !strcmp(a.wall.cur[WALL_IN], "a:12") &&
	          !strcmp(a.wall.msg, "saved"),
	      "with it, saved, and the cursor goes to it");

	keys("l");
	keys("jjj ");
	CHECK(sent("OUT allow"), "Space opens the output");
	reply(REQ_OUT, "ERROR root required");
	x = sudo();
	CHECK(x && !strcmp(x->line, "out\nallow"), "which asks for root");
	out.n = 0;
	app_sudo_done(&a, 0, "", &out);

	a.h = 16;
	build();
	r = find_row("tcp port 22 from 192.168.1.0/24");
	CHECK(r >= 0 && strstr(at(r + 1), "tcp port 8080"),
	      "short, one line each, as text");
	a.h = 24;

	snprintf(a.m.ifs[0].tor, sizeof(a.m.ifs[0].tor), "on");
	build();
	CHECK(strstr(at(3), "tor mode  the rules of the files"),
	      "tor mode, a line above says it");

	struct m_rule odd;
	char sub[PROTO_LINE];
	mr_parse(&odd, "added 4 allow direction in interface %2Dx%25 protocol - "
	               "port - from - to - profile %2Dp active yes");
	iw_draft_from(&a, &odd);
	CHECK(iw_lines(&a.wall.d, line, sizeof(line), sub, sizeof(sub)) == 0 &&
	          !strcmp(line, "RULE-SET 4 allow direction in interface %2Dx%25 "
	                        "profile %2Dp") &&
	          !strcmp(sub, "rule\nset\n4\nin\nallow\ninterface\n-x%\n"
	                       "profile\n-p"),
	      "a leading dash and a percent go back as they came");

	mr_parse(&odd, "added 4 allow direction in interface - protocol tcp port "
	               "%00 from - to - profile - active yes");
	iw_draft_from(&a, &odd);
	iw_again(&a, REQ_RULE_SET)[0] = '\0';
	out.n = 0;
	iw_save(&a, &out);
	CHECK(out.n == 0 && !iw_again(&a, REQ_RULE_SET)[0] &&
	          !strcmp(a.wall.d.err_key, "port") &&
	          !strcmp(a.wall.msg, "not saved: port has a control character"),
	      "a port that does not decode is not saved without it");
	a.wall.d.on = 0;

	const char *const odd_rules[] = {
	    "added 4 allow direction in interface - protocol tcp port %00 from - "
	    "to - profile - active yes",
	    "added 5 allow direction in interface - protocol tcp port 22 from "
	    "10.0.0.1%0Arule to - profile - active yes",
	    "OK", NULL};
	answer(REQ_RULES, odd_rules);
	a.wall.col = WALL_IN;
	snprintf(a.wall.cur[WALL_IN], WALL_KEY, "a:4");
	iw_again(&a, REQ_RULE_SET)[0] = '\0';
	keys("\r");
	keys("\rj\r");
	CHECK(a.wall.d.on && !strcmp(a.wall.d.id, "4") &&
	          !strcmp(a.wall.d.kv[WK_VERDICT], "deny"),
	      "a rule from the list with such a port, its verdict changed");
	keys("\x13");
	CHECK(out.n == 0 && !iw_again(&a, REQ_RULE_SET)[0] &&
	          !strcmp(a.wall.d.err_key, "port") &&
	          !strcmp(a.wall.msg, "not saved: port has a control character"),
	      "is not saved either: it never goes without its port");
	keys("\x1b\x1b");
	CHECK(!a.wall.d.on, "and it closes");

	snprintf(a.wall.cur[WALL_IN], WALL_KEY, "a:5");
	a.askpass = 1;
	keys("\r");
	keys("\rj\r");
	keys("\x13");
	CHECK(a.wall.d.on && !strcmp(a.wall.d.id, "5") && out.n == 0 &&
	          !iw_again(&a, REQ_RULE_SET)[0] && !a.sudo_busy &&
	          !strcmp(a.wall.d.err_key, "from") &&
	          !strcmp(a.wall.msg, "not saved: from has a control character"),
	      "a new line in a value would split the arguments for root");
	keys("\x1b\x1b");

	scene_free(&sc);
	return test_summary();
}
