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

static int feed(const char *bytes, struct acts *out) {
	size_t n = strlen(bytes), used = 0;
	out->n = 0;
	while (used < n) {
		struct key k;
		size_t u = key_decode(bytes + used, n - used, 1, &k);
		if (!u)
			break;
		app_key(&a, &k, 0, out);
		used += u;
	}
	for (int i = 0; i < out->n; i++)
		if (out->a[i].kind == ACT_QUIT)
			return 1;
	return 0;
}

static const struct {
	enum section sec;
	int sel;
	const char *keys;
	enum section want_sec;
	int want_sel, quit;
	const char *desc;
} table[] = {
    {SEC_MENU, 0, "1", SEC_NETWORK, 0, 0, "1 opens Network"},
    {SEC_MENU, 0, "2", SEC_PROFILES, 1, 0, "2 opens Profiles"},
    {SEC_MENU, 0, "3", SEC_TOR, 2, 0, "3 opens Tor"},
    {SEC_MENU, 0, "4", SEC_ICEWALL, 3, 0, "4 opens Icewall"},
    {SEC_MENU, 0, "5", SEC_MENU, 0, 0, "5 is nothing"},
    {SEC_MENU, 0, "l", SEC_MENU, 1, 0, "l goes right"},
    {SEC_MENU, 0, "j", SEC_MENU, 2, 0, "j goes down"},
    {SEC_MENU, 0, "jl", SEC_MENU, 3, 0, "j and l reach Icewall"},
    {SEC_MENU, 3, "h", SEC_MENU, 2, 0, "h goes left"},
    {SEC_MENU, 3, "k", SEC_MENU, 1, 0, "k goes up"},
    {SEC_MENU, 0, "hk", SEC_MENU, 0, 0, "the edges hold"},
    {SEC_MENU, 0, "\x1b[C\x1b[B", SEC_MENU, 3, 0, "the arrows move too"},
    {SEC_MENU, 0, "l\r", SEC_PROFILES, 1, 0, "Enter opens the selected"},
    {SEC_MENU, 0, "jl\x1b[13u", SEC_ICEWALL, 3, 0, "kitty Enter opens too"},
    {SEC_MENU, 0, "\x1b[27u", SEC_MENU, 0, 0, "Esc in the menu stays"},
    {SEC_MENU, 0, "\x1b", SEC_MENU, 0, 0, "a plain Esc too"},
    {SEC_MENU, 0, "q", SEC_MENU, 0, 1, "q quits"},
    {SEC_ICEWALL, 3, "q", SEC_ICEWALL, 3, 1, "q quits a section"},
    {SEC_TOR, 2, "/q", SEC_TOR, 2, 0, "q in a search is a letter"},
    {SEC_MENU, 0, "\x1b[113;5u", SEC_MENU, 0, 0, "Ctrl+Q is not q"},
    {SEC_MENU, 0, "\x03", SEC_MENU, 0, 1, "Ctrl+C quits"},
    {SEC_NETWORK, 0, "\x03", SEC_NETWORK, 0, 1, "Ctrl+C quits a section"},
    {SEC_TOR, 2, "\x1b[27u", SEC_MENU, 2, 0, "Esc goes back to the menu"},
    {SEC_TOR, 2, "\x1b[27u\r", SEC_TOR, 2, 0, "and Enter goes back in"},
    {SEC_ICEWALL, 3, "1", SEC_ICEWALL, 3, 0, "digits do not jump sections"},
    {SEC_MENU, 0, "\x1b[108;5u", SEC_MENU, 0, 0, "Ctrl+L is not l"},
    {SEC_MENU, 0, "\x1b[49;1:3u", SEC_MENU, 0, 0, "a release does nothing"},
};

int main(void) {
	for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
		struct acts out;
		app_init(&a, 80, 24);
		a.sec = table[i].sec;
		a.sel = table[i].sel;
		int quit = feed(table[i].keys, &out);
		CHECK(a.sec == table[i].want_sec && a.sel == table[i].want_sel &&
		          quit == table[i].quit,
		      table[i].desc);
	}

	struct acts out = {.n = 0};
	app_init(&a, 80, 24);
	app_online(&a, &out);
	CHECK(out.n == 7 && !strcmp(out.a[0].line, "SUBSCRIBE") &&
	          !strcmp(out.a[1].line, "ALERTS") && out.a[1].req == REQ_ALERTS &&
	          !strcmp(out.a[2].line, "STATUS") && out.a[2].req == REQ_STATUS,
	      "online, it subscribes and asks for alerts and status");
	CHECK(!strcmp(out.a[3].line, "PROFILES") && out.a[3].req == REQ_PROFILES &&
	          !strcmp(out.a[4].line, "TOR") && out.a[4].req == REQ_TOR &&
	          !strcmp(out.a[5].line, "RULES") && out.a[5].req == REQ_RULES,
	      "and what the menu sums up");
	CHECK(!strcmp(out.a[6].line, "VENDORS") && out.a[6].req == REQ_VENDORS,
	      "and the vendors of the mac catalogue");
	out.n = 0;
	app_line(&a, "event connected enp8s0 casa address 10.0.0.2/24", 0, &out);
	CHECK(out.n == 1 && !strcmp(out.a[0].line, "STATUS"),
	      "a connection asks for the status again");

	struct box b[BUTTONS];
	scene_menu_layout(80, 24, b);
	out.n = 0;
	app_click(&a, ZONE_BUTTON, 2, 0, &out);
	CHECK(a.sec == SEC_TOR && a.sel == 2, "a click opens its button");
	app_click(&a, ZONE_BUTTON, 0, 0, &out);
	CHECK(a.sec == SEC_TOR, "a click on the menu does nothing in a section");
	return test_summary();
}
