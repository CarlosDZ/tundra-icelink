#include "app.c"
#include "icewall.c"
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
#include "width.c"

#include "net-fixture.h"
#include "prof-fixture.h"

static struct app a;
static struct acts out;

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

static void reply(enum req r, const char *line) {
	const char *lines[] = {line, NULL};
	answer(r, lines);
}

static int sent(const char *want) {
	for (int i = 0; i < out.n; i++)
		if (out.a[i].kind == ACT_SEND && !strcmp(out.a[i].line, want))
			return 1;
	return 0;
}

static const struct act *find(const char *prefix) {
	for (int i = 0; i < out.n; i++)
		if (!strncmp(out.a[i].line, prefix, strlen(prefix)))
			return &out.a[i];
	return NULL;
}

static int row_of(const char *key) {
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(&a, rows, MODEL_KEYS + 1);
	for (int i = 0; i < n; i++)
		if ((rows[i].kind == ER_ADD && !strcmp(key, "+")) ||
		    (rows[i].kind == ER_KEY && !strcmp(rows[i].key, key)))
			return i;
	return -1;
}

static void to_row(const char *key) { a.prof.d.row = row_of(key); }

static int nrows(void) {
	struct erow rows[MODEL_KEYS + 1];
	return profiles_erows(&a, rows, MODEL_KEYS + 1);
}

static void cursor(const char *key) {
	snprintf(a.prof.cur, sizeof(a.prof.cur), "%s", key);
}

int main(void) {
	app_init(&a, 100, 30);
	a.m.online = 1;
	model_sent(&a.m, REQ_STATUS);
	for (int i = 0; fx_status[i]; i++)
		model_line(&a.m, fx_status[i]);
	keys("2");
	CHECK(a.sec == SEC_PROFILES && sent("PROFILES") && sent("BASE"),
	      "opening asks for the profiles and the bases");
	answer(REQ_PROFILES, pf_profiles);
	answer(REQ_BASE, pf_bases);
	answer(REQ_KEYS, pf_keys);

	struct prow rows[PROF_ROWS];
	int n = profiles_list(&a, rows, PROF_ROWS);
	CHECK(n == 7 && rows[0].kind == PR_PROFILE && rows[4].kind == PR_BASE &&
	          !strcmp(rows[4].key, "b:enp8s0"),
	      "the profiles in their order, then the bases");
	CHECK(profiles_cursor(&a, rows, n) == 0, "the cursor starts on the first");
	keys("jj");
	CHECK(!strcmp(a.prof.cur, "p:510-ana"), "j goes down");
	keys("k");
	CHECK(!strcmp(a.prof.cur, "p:500-cafe"), "k goes up");

	out.n = 0;
	app_click(&a, ZONE_NODE, 2, 0, &out);
	CHECK(!strcmp(a.prof.cur, "p:510-ana") && !a.prof.d.on,
	      "a click marks a row");
	app_click(&a, ZONE_NODE, 2, 0, &out);
	CHECK(a.prof.d.on && sent("PROFILE 510-ana"), "a second one edits it");
	keys("\x1b");
	cursor("p:500-cafe");
	keys("\r");
	CHECK(a.prof.d.on && sent("PROFILE 500-cafe") && sent("PROFILE-KEYS") &&
	          sent("NETWORKS"),
	      "Enter edits, asking for its keys and the networks around");
	answer(REQ_KEYS, pf_keys);
	to_row("security");
	keys("\r");
	CHECK(a.prof.d.mode == EM_NONE, "nothing changes before it is read");
	answer(REQ_PROFILE, pf_cafe);
	CHECK(!strcmp(profiles_value(&a.prof.d, "ssid"), "cafe") &&
	          !profiles_dirty(&a.prof.d),
	      "the draft is the profile");
	CHECK(row_of("interface") == 0 && row_of("gateway") < 0 &&
	          row_of("passphrase") == 3 && row_of("+") == nrows() - 1,
	      "a row per key it has, the required ones and one to add");

	to_row("security");
	keys("l");
	CHECK(!strcmp(profiles_value(&a.prof.d, "security"), "open") &&
	          profiles_dirty(&a.prof.d),
	      "l takes the next value");
	keys("h");
	CHECK(!strcmp(profiles_value(&a.prof.d, "security"), "wpa2") &&
	          !profiles_dirty(&a.prof.d),
	      "the same value is no change");
	keys("hh");
	CHECK(!strcmp(profiles_value(&a.prof.d, "security"), "wpa3") &&
	          profiles_dirty(&a.prof.d),
	      "another one is, and h stops at the first");
	keys("\r\r\r");
	CHECK(!strcmp(profiles_value(&a.prof.d, "security"), "-") &&
	          a.prof.d.mode == EM_NONE,
	      "Enter steps a key without free text");
	keys("\r");
	CHECK(!strcmp(profiles_value(&a.prof.d, "security"), "wpa3"),
	      "and goes round");
	keys("\x1b");
	CHECK(a.prof.d.on && a.prof.d.warned && a.prof.msg_err,
	      "Esc with changes warns");
	keys("\x1b");
	CHECK(!a.prof.d.on, "a second Esc drops them");

	keys("\r");
	answer(REQ_PROFILE, pf_cafe);
	to_row("dns");
	keys("\r");
	CHECK(a.prof.d.mode == EM_TEXT && a.prof.d.len == 0,
	      "Enter writes a key with free text");
	keys("9.9.9.9,1.1.1.1\r");
	CHECK(!strcmp(profiles_value(&a.prof.d, "dns"), "9.9.9.9,1.1.1.1"),
	      "and sets it");
	to_row("passphrase");
	keys("\r");
	CHECK(a.prof.d.mode == EM_TEXT, "the passphrase is written in its row");
	keys("nueva clave");
	keys("\x1b[114;5u");
	CHECK(a.prof.d.show, "Ctrl+R held shows it");
	keys("\x1b[114;5:3u\r");
	CHECK(a.prof.d.pass_set && !a.prof.d.show && a.prof.d.passlen == 11,
	      "Enter keeps it");
	to_row("+");
	keys("ll");
	CHECK(a.prof.d.choice == 2 && row_of("tor") < 0,
	      "a missing key is chosen in its row");
	keys("\r");
	CHECK(row_of("tor") >= 0 && a.prof.d.mode == EM_NONE, "and gets its row");
	to_row("tor");
	keys("\r");
	CHECK(!strcmp(profiles_value(&a.prof.d, "tor"), "on"), "then its value");

	keys("\x13");
	const struct act *x = find("PROFILE-SET");
	CHECK(x && x->req == REQ_SAVE && x->secret &&
	          !strcmp(x->line,
	                  "PROFILE-SET 500-cafe interface wlp3s0 ssid cafe "
	                  "security wpa2 address dhcp dns "
	                  "9.9.9.9,1.1.1.1 autoconnect yes trusted no "
	                  "tor on passphrase nueva%20clave"),
	      "Ctrl+S sends the whole profile, with the new passphrase");
	reply(REQ_SAVE, "ERROR key dns invalid dns: x");
	CHECK(!strcmp(a.prof.d.err_key, "dns") &&
	          !strcmp(a.prof.d.err, "invalid dns: x") && a.prof.d.on &&
	          profiles_dirty(&a.prof.d),
	      "an error goes by its row, and the draft stays");
	keys("\x13");
	reply(REQ_SAVE, "OK");
	CHECK(sent("PROFILE 500-cafe") && !a.prof.d.pass_set && !a.prof.d.pass[0] &&
	          !strcmp(a.prof.msg, "saved"),
	      "saved, it reads it again and forgets the passphrase");
	answer(REQ_PROFILE, pf_cafe);
	keys("\x13");
	CHECK(!find("PROFILE-SET") && !strcmp(a.prof.msg, "nothing to save"),
	      "without changes nothing is sent");

	to_row("+");
	char opts[PROF_OPTIONS][MODEL_VALUE];
	struct erow er[MODEL_KEYS + 1];
	int ne = profiles_erows(&a, er, MODEL_KEYS + 1);
	int no = profiles_options(&a, &er[ne - 1], opts, PROF_OPTIONS);
	CHECK(no == 5 && !strcmp(opts[4], "fingerprint"),
	      "the missing keys are offered");
	keys("llll\r");
	to_row("fingerprint");
	keys("\r");
	CHECK(sent("FINGERPRINT wlp3s0") && out.a[0].req == REQ_FINGERPRINT,
	      "Enter on the fingerprint asks for the strongest around");
	answer(REQ_FINGERPRINT,
	       (const char *const[]){
	           "fingerprint 02:00:00:00:01:00,02:00:00:00:02:00", "OK", NULL});
	CHECK(!strcmp(profiles_value(&a.prof.d, "fingerprint"),
	              "02:00:00:00:01:00,02:00:00:00:02:00"),
	      "and takes them");
	keys("\x1b");
	keys("\x1b");
	CHECK(!a.prof.d.on && a.sec == SEC_PROFILES, "out of the editor");

	cursor("p:roto");
	keys("\r");
	answer(REQ_PROFILE,
	       (const char *const[]){"profile roto invalid key dns -- line 6: bad",
	                             "OK", NULL});
	keys("\r");
	keys("\x13");
	CHECK(a.prof.d.broken && a.prof.d.mode == EM_NONE && !find("PROFILE-SET") &&
	          !strcmp(a.prof.d.err_key, "dns"),
	      "a broken one only shows its error");
	keys("\x1b");
	CHECK(!a.prof.d.on, "and Esc leaves it");
	keys("\r");
	answer(REQ_PROFILE, (const char *const[]){
	                        "profile roto invalid key dns interface enp8s0 "
	                        "address dhcp dns x -- line 6: invalid dns: x",
	                        "OK", NULL});
	CHECK(!a.prof.d.broken && !strcmp(a.prof.d.err_key, "dns") &&
	          !strcmp(a.prof.d.err, "line 6: invalid dns: x") &&
	          !strcmp(profiles_value(&a.prof.d, "dns"), "x"),
	      "with what it read, a broken one is edited, the error on its row");
	to_row("dns");
	keys("\r");
	keys("9.9.9.9\r\x13");
	x = find("PROFILE-SET");
	CHECK(x &&
	          !strcmp(x->line, "PROFILE-SET roto interface enp8s0 address dhcp "
	                           "dns 9.9.9.9"),
	      "and saved");
	keys("\x1b");
	keys("\x1b");

	cursor("p:500-cafe");
	keys("r");
	CHECK(a.prof.field == PF_RENAME && !strcmp(a.prof.text, "cafe"),
	      "r renames, starting from its text");
	keys("\x7f\x7f\x7f\x7f"
	     "bar\r");
	CHECK(sent("PROFILE-RENAME 500-cafe bar") && out.a[0].req == REQ_RENAME,
	      "Enter sends the new text");
	answer(REQ_RENAME,
	       (const char *const[]){"renamed 500-cafe 500-bar", "OK", NULL});
	CHECK(!strcmp(a.prof.cur, "p:500-bar"), "the cursor follows the name");
	answer(REQ_PROFILES,
	       (const char *const[]){
	           "profile 100-casa interface enp8s0 autoconnect yes trusted yes "
	           "ssid - security - mac - tor -",
	           "profile 500-bar interface wlp3s0 autoconnect yes trusted no "
	           "ssid cafe security wpa2 mac random tor on",
	           "OK", NULL});
	keys("m\r");
	CHECK(out.n == 0 && a.prof.field == PF_ORDER && a.prof.msg_err,
	      "an empty number is not sent");
	keys("3a\r");
	CHECK(sent("PROFILE-ORDER 500-bar 3"), "m gives it a number, digits only");
	keys("J");
	CHECK(sent("PROFILE-ORDER 500-bar down"), "Shift+J moves it down");
	keys("\x1b[107;2u");
	CHECK(sent("PROFILE-ORDER 500-bar up"),
	      "Shift+K up, also as kitty sends it");
	out.n = 0;
	app_line(&a, "event renamed 500-bar 300-bar", 0, &out);
	app_line(&a, "event profiles", 0, &out);
	CHECK(!strcmp(a.prof.cur, "p:300-bar") && sent("PROFILES") && sent("BASE"),
	      "a rename from elsewhere is followed, and the list asked again");

	cursor("p:100-casa");
	keys("x");
	CHECK(out.n == 0 && a.prof.msg_err &&
	          !strcmp(a.prof.msg, "x again deletes 100-casa"),
	      "x asks for a second x");
	keys("j");
	CHECK(!a.prof.armed[0] && !a.prof.msg[0], "another key forgets it");
	cursor("p:100-casa");
	keys("xx");
	CHECK(sent("DISCONNECT enp8s0") && sent("PROFILE-DELETE 100-casa"),
	      "x x on the active one disconnects and deletes it");

	keys("n");
	CHECK(a.prof.field == PF_NEW, "n asks for the interface");
	keys("j\r");
	CHECK(a.prof.d.on && a.prof.d.is_new &&
	          !strcmp(profiles_value(&a.prof.d, "interface"), "wlp3s0") &&
	          row_of("ssid") >= 0 && row_of("passphrase") >= 0,
	      "a wifi one gets its name and passphrase rows");
	to_row("ssid");
	keys("\rcafe nueva\r\x13");
	x = find("PROFILE-NEW");
	CHECK(
	    x && x->req == REQ_NEW &&
	        !strcmp(x->line, "PROFILE-NEW interface wlp3s0 ssid cafe%20nueva"),
	    "Ctrl+S makes it, named by tundra-networkd");
	answer(REQ_NEW, (const char *const[]){
	                    "profile 500-cafe-nueva interface wlp3s0 ssid "
	                    "cafe%20nueva security open passphrase - address dhcp",
	                    "OK", NULL});
	CHECK(!a.prof.d.is_new && !strcmp(a.prof.d.target, "500-cafe-nueva") &&
	          sent("PROFILE 500-cafe-nueva"),
	      "and goes on editing it by its name");
	keys("\x1b");

	char big[MODEL_VALUE];
	memset(big, 'a', 200);
	big[200] = '\0';
	char detail[PROTO_LINE];
	cursor("p:100-casa");
	keys("\r");
	snprintf(detail, sizeof(detail),
	         "profile %s interface enp8s0 address dhcp dns - ssid - security "
	         "- trusted yes",
	         a.prof.d.target);
	answer(REQ_PROFILE, (const char *const[]){detail, "OK", NULL});
	for (int i = 0; i < a.prof.d.n; i++)
		snprintf(a.prof.d.kv[i].value, MODEL_VALUE, "%s", big);
	keys("\x13");
	CHECK(out.n == 0 &&
	          !strcmp(a.prof.msg, "the profile does not fit in a line"),
	      "a profile that does not fit in a line is not sent cut");
	keys("\x1b\x1b");

	cursor("b:wlp3s0");
	keys("\r");
	for (int i = 0; i < a.prof.d.n; i++)
		snprintf(a.prof.d.kv[i].value, MODEL_VALUE, "%s", big);
	a.askpass = 1;
	keys("\x13");
	CHECK(out.n == 0 && !a.sudo_busy &&
	          !strcmp(a.prof.msg, "the base does not fit in a line"),
	      "nor a base");
	for (int i = 0; i < a.prof.d.n; i++)
		snprintf(a.prof.d.kv[i].value, MODEL_VALUE, "-");
	snprintf(a.prof.d.kv[0].value, MODEL_VALUE, "6%%0A00");
	keys("\x13");
	CHECK(out.n == 0 && !a.sudo_busy &&
	          !strcmp(a.prof.d.err_key, a.prof.d.kv[0].key) &&
	          strstr(a.prof.msg, "has a control character"),
	      "a new line in a value of the base would split its arguments");
	snprintf(a.prof.d.kv[0].value, MODEL_VALUE, "6%%00");
	a.askpass = 0;
	keys("\x13");
	CHECK(out.n == 0 && strstr(a.prof.msg, "has a control character") &&
	          !strstr(a.prof.msg, "run icelink"),
	      "and one that does not decode is not dropped");
	keys("\x1b\x1b");

	cursor("b:enp9s0");
	keys("\r");
	keys("\r");
	keys("\x13");
	CHECK(a.prof.d.broken && !find("base") && !a.sudo_busy &&
	          !strcmp(a.prof.d.err_key, "metric"),
	      "a broken base is not saved empty");
	keys("\x1b");

	cursor("b:wlp3s0");
	keys("\r");
	CHECK(a.prof.d.on && a.prof.d.is_base &&
	          !strcmp(profiles_value(&a.prof.d, "metric"), "600") &&
	          row_of("interface") < 0 && row_of("wifi") >= 0,
	      "a base is edited with the keys of interfaces");
	to_row("mac");
	keys("l\x13");
	CHECK(
	    !find("base") && !a.sudo_busy && a.prof.msg_err &&
	        !strcmp(a.prof.msg,
	                "no credentials window in this session: run icelink base "
	                "set wlp3s0 metric 600 wifi yes mac stable in a terminal"),
	    "without a credentials window it says what to run");
	a.askpass = 1;
	keys("\x13");
	x = find("base");
	CHECK(x && x->kind == ACT_SUDO && a.sudo_busy &&
	          !strcmp(x->line,
	                  "base\nset\nwlp3s0\nmetric\n600\nwifi\nyes\nmac\n"
	                  "stable"),
	      "Ctrl+S saves it through sudo");
	keys("\x13");
	CHECK(out.n == 0 && !strcmp(a.prof.msg, "still asking for root"),
	      "one at a time");
	out.n = 0;
	app_sudo_done(&a, 1, "icelink: key mac invalid mac: x\n", &out);
	CHECK(!a.sudo_busy && !strcmp(a.prof.d.err_key, "mac") && sent("BASE"),
	      "a refusal shows on its row");
	out.n = 0;
	app_sudo_done(&a, 1, "sudo: a password is required\n", &out);
	CHECK(!strcmp(a.prof.msg, "sudo: a password is required") &&
	          profiles_dirty(&a.prof.d),
	      "without the password nothing is saved");
	out.n = 0;
	app_sudo_done(&a, 0, "", &out);
	CHECK(!profiles_dirty(&a.prof.d) && !strcmp(a.prof.msg, "saved"),
	      "with it, saved");
	keys("\x1b");

	answer(REQ_BASE,
	       (const char *const[]){"base enp9s0 invalid key metric metric x "
	                             "colour set -- line 2: invalid metric: x",
	                             "OK", NULL});
	cursor("b:enp9s0");
	keys("\r");
	CHECK(a.prof.d.on && !a.prof.d.broken &&
	          !strcmp(a.prof.d.err_key, "metric") &&
	          !strcmp(profiles_value(&a.prof.d, "metric"), "x") &&
	          !strcmp(profiles_value(&a.prof.d, "colour"), "set"),
	      "a broken base with what it read is edited");
	to_row("metric");
	keys("\r\x7f"
	     "100\r\x13");
	x = find("base");
	CHECK(x && x->kind == ACT_SUDO &&
	          !strcmp(x->line, "base\nset\nenp9s0\nmetric\n100\ncolour\nset"),
	      "and saved through sudo, with the key it does not know");

	return test_summary();
}
