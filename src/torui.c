#include "torui.h"

#include <stdio.h>
#include <string.h>

#include "torfind.h"

const char *const torui_kinds[TORUI_KINDS] = {"obfs4", "webtunnel"};
const char *const torui_bridges[TORUI_BRIDGES] = {"obfs4", "snowflake", "meek",
                                                  "file", "none"};

static void tu_msg(struct app *a, int err, const char *s) {
	snprintf(a->tor.msg, sizeof(a->tor.msg), "%s", s);
	a->tor.msg_err = err;
}

int torui_cursor(const struct app *a) {
	const struct torstate *t = &a->m.t;
	for (int i = 0; i < t->ncirc; i++)
		if (!strcmp(t->circ[i].id, a->tor.cur))
			return i;
	return t->ncirc ? 0 : -1;
}

const struct m_circ *torui_circ(const struct app *a, int i) {
	return i >= 0 && i < a->m.t.ncirc ? &a->m.t.circ[i] : NULL;
}

static void tu_pick(struct app *a, int i) {
	const struct torstate *t = &a->m.t;
	if (i < 0 || i >= t->ncirc)
		return;
	if (strcmp(a->tor.cur, t->circ[i].id))
		a->tor.hop = 0;
	snprintf(a->tor.cur, sizeof(a->tor.cur), "%s", t->circ[i].id);
}

int torui_profiles(const struct app *a, char (*names)[TOR_NAME], int max) {
	const char *act = torfind_profile(&a->m);
	int n = 0;
	if (act && n < max)
		snprintf(names[n++], TOR_NAME, "%s", act);
	for (int i = 0; i < a->m.nprof && n < max; i++)
		if (!a->m.profs[i].invalid && (!act || strcmp(act, a->m.profs[i].name)))
			snprintf(names[n++], TOR_NAME, "%s", a->m.profs[i].name);
	return n;
}

void torui_open(struct app *a, struct acts *out) {
	a->tor.msg[0] = '\0';
	a->tor.searching = 0;
	app_send(out, REQ_TOR, "TOR");
	app_send(out, REQ_CIRCUITS, "TOR-CIRCUITS");
	app_send(out, REQ_PROFILES, "PROFILES");
}

static int tu_moves(const struct key *k) {
	if (k->mods & ~MOD_SHIFT)
		return 0;
	if (k->code == 'j' || k->code == KEY_DOWN)
		return 1;
	if (k->code == 'k' || k->code == KEY_UP)
		return -1;
	return 0;
}

static void tu_clamp(int *v, int n) {
	if (*v >= n)
		*v = n - 1;
	if (*v < 0)
		*v = 0;
}

static void tu_find(struct app *a) {
	const struct torstate *t = &a->m.t;
	for (int i = 0; i < t->ncirc; i++)
		if (torfind_match(&t->circ[i], a->tor.search)) {
			tu_pick(a, i);
			return;
		}
}

static int tu_text(const struct key *k, char *text, int *len, int max) {
	if (k->code == KEY_BACKSPACE) {
		if (*len)
			text[--*len] = '\0';
		return 1;
	}
	if (k->code == KEY_PASTE) {
		for (size_t i = 0; i < k->len && *len < max; i++)
			if (k->text[i] >= 0x20 && k->text[i] < 0x7f)
				text[(*len)++] = k->text[i];
		text[*len] = '\0';
		return 1;
	}
	if (k->code >= 0x20 && k->code < 0x7f && !(k->mods & ~MOD_SHIFT)) {
		if (*len < max) {
			text[(*len)++] = (char)k->code;
			text[*len] = '\0';
		}
		return 1;
	}
	return 0;
}

static void tu_search_key(struct app *a, const struct key *k) {
	struct torview *v = &a->tor;
	if (k->code == KEY_ESC) {
		snprintf(v->cur, sizeof(v->cur), "%s", v->before);
		v->searching = 0;
	} else if (k->code == KEY_ENTER) {
		v->searching = 0;
	} else if (tu_text(k, v->search, &v->slen, TORV_SEARCH)) {
		tu_find(a);
	}
}

static void tu_cancel(struct app *a, struct acts *out) {
	struct torview *v = &a->tor;
	if (v->step >= TV_WAIT)
		app_send(out, REQ_OTHER, "TOR-MOAT-CANCEL");
	v->step = TV_NONE;
	explicit_bzero(v->answer, sizeof(v->answer));
	v->alen = 0;
	a->m.t.moat.state = MOAT_IDLE;
	a->m.t.cap.done = 0;
}

static void tu_moat_key(struct app *a, const struct key *k, struct acts *out) {
	struct torview *v = &a->tor;
	char names[MODEL_PROFILES][TOR_NAME], line[PROTO_LINE];
	if (k->code == KEY_ESC) {
		tu_cancel(a, out);
		tu_msg(a, 0, "no bridges asked");
		return;
	}
	if (v->step == TV_KIND || v->step == TV_PROFILE) {
		int n = v->step == TV_KIND ? TORUI_KINDS
		                           : torui_profiles(a, names, MODEL_PROFILES);
		int mv = tu_moves(k);
		if (mv) {
			v->choice += mv;
			tu_clamp(&v->choice, n);
		} else if (k->code == KEY_ENTER && n && v->step == TV_KIND) {
			snprintf(v->kind, sizeof(v->kind), "%s", torui_kinds[v->choice]);
			v->step = TV_PROFILE;
			v->choice = 0;
		} else if (k->code == KEY_ENTER && n) {
			snprintf(v->profile, sizeof(v->profile), "%s", names[v->choice]);
			snprintf(line, sizeof(line), "TOR-MOAT %s", v->kind);
			app_send(out, REQ_MOAT, line);
			v->step = TV_WAIT;
			tu_msg(a, 0, "asking torproject.org for bridges");
		}
		return;
	}
	if (v->step != TV_ANSWER)
		return;
	if (k->code == KEY_ENTER && v->alen) {
		char enc[3 * TORV_ANSWER + 1];
		if (proto_encode(v->answer, (size_t)v->alen, enc, sizeof(enc)) < 0)
			return;
		snprintf(line, sizeof(line), "TOR-MOAT-SOLVE %s %s", v->profile, enc);
		app_send(out, REQ_SOLVE, line);
		explicit_bzero(v->answer, sizeof(v->answer));
		v->alen = 0;
		v->step = TV_WAIT;
		tu_msg(a, 0, "checking the answer");
		return;
	}
	tu_text(k, v->answer, &v->alen, TORV_ANSWER);
}

int torui_bridge(const struct app *a) {
	const struct m_tor *t = &a->m.t.tor;
	if (!t->known || !strcmp(t->state, "off"))
		return -1;
	const char *b = strcmp(t->bridge, "-") ? t->bridge : "none";
	for (int i = 0; i < TORUI_BRIDGES; i++)
		if (!strcmp(torui_bridges[i], b))
			return i;
	return -1;
}

static const char *tu_iface(const struct app *a) {
	const struct m_tor *t = &a->m.t.tor;
	if (t->known && strcmp(t->iface, "-"))
		return t->iface;
	for (int i = 0; i < a->m.nif; i++)
		if (!strcmp(a->m.ifs[i].state, "connected"))
			return a->m.ifs[i].name;
	return NULL;
}

static void tu_set_bridge(struct app *a, int i, struct acts *out) {
	const char *iface = tu_iface(a);
	char line[PROTO_LINE];
	if (i < 0 || i >= TORUI_BRIDGES)
		return;
	if (!iface) {
		tu_msg(a, 1, "no connection to put through tor");
		return;
	}
	snprintf(line, sizeof(line), "TOR %s on %s", iface, torui_bridges[i]);
	app_send(out, REQ_TOR_SET, line);
}

static void tu_bridge_key(struct app *a, const struct key *k,
                          struct acts *out) {
	struct torview *v = &a->tor;
	int mv = tu_moves(k);
	if (k->code == KEY_TAB || k->code == KEY_ESC) {
		v->bfocus = 0;
	} else if (mv) {
		v->bsel += mv;
		tu_clamp(&v->bsel, TORUI_BRIDGES);
	} else if (k->code == KEY_ENTER) {
		tu_set_bridge(a, v->bsel, out);
	}
}

void torui_click(struct app *a, enum zone_kind kind, int ref,
                 struct acts *out) {
	struct torview *v = &a->tor;
	if (v->step != TV_NONE || v->searching)
		return;
	if (kind == ZONE_OPTION && ref >= 0 && ref < TORUI_BRIDGES) {
		v->bfocus = 1;
		v->bsel = ref;
		tu_set_bridge(a, ref, out);
	} else if (kind == ZONE_NODE && ref >= 0 && ref < a->m.t.ncirc) {
		v->bfocus = 0;
		tu_pick(a, ref);
	}
}

void torui_key(struct app *a, const struct key *k, struct acts *out) {
	struct torview *v = &a->tor;
	if (k->type == KEY_RELEASE)
		return;
	if (v->step != TV_NONE) {
		tu_moat_key(a, k, out);
		return;
	}
	if (v->searching) {
		tu_search_key(a, k);
		return;
	}
	if (v->bfocus) {
		tu_bridge_key(a, k, out);
		return;
	}
	const struct torstate *t = &a->m.t;
	int cur = torui_cursor(a);
	uint32_t c = k->code;
	if (c == KEY_ESC && !k->mods) {
		a->sec = SEC_MENU;
		return;
	}
	if (k->mods & ~MOD_SHIFT)
		return;
	int mv = tu_moves(k);
	if (mv && t->ncirc) {
		int i = cur + mv;
		tu_clamp(&i, t->ncirc);
		tu_pick(a, i);
	} else if ((c == 'h' || c == KEY_LEFT) && cur >= 0) {
		tu_pick(a, cur);
		if (v->hop > 0)
			v->hop--;
	} else if ((c == 'l' || c == KEY_RIGHT) && cur >= 0) {
		tu_pick(a, cur);
		if (v->hop < t->circ[cur].nhop - 1)
			v->hop++;
	} else if (c == '/') {
		snprintf(v->before, sizeof(v->before), "%s", v->cur);
		v->searching = 1;
		v->slen = 0;
		v->search[0] = '\0';
	} else if (c == KEY_TAB) {
		int act = torui_bridge(a);
		v->bfocus = 1;
		v->bsel = act >= 0 ? act : 0;
	} else if (c == 'n') {
		app_send(out, REQ_IDENTITY, "TOR-IDENTITY");
	} else if (c == 'b') {
		v->step = TV_KIND;
		v->choice = 0;
		v->msg[0] = '\0';
	} else if (c == 'p') {
		tu_msg(a, 1, "the portal mode needs tundra-caribou");
	}
}

void torui_changed(struct app *a, int changed, struct acts *out) {
	struct torview *v = &a->tor;
	const struct torstate *t = &a->m.t;
	char text[TORV_MSG];
	if ((changed & MODEL_CIRCUITS) && v->cur[0] &&
	    !model_circuit(&a->m, v->cur))
		v->cur[0] = '\0';
	if (changed & MODEL_MOAT) {
		if (t->moat.state == MOAT_CAPTCHA && v->step == TV_WAIT)
			app_send(out, REQ_CAPTCHA, "TOR-MOAT-CAPTCHA");
		if (t->moat.state == MOAT_SOLVING && t->moat.wrong)
			tu_msg(a, 1, "wrong answer: a new captcha is coming");
		if (t->moat.state == MOAT_DONE && v->step != TV_NONE) {
			snprintf(text, sizeof(text), "%d bridges saved in %s",
			         t->moat.bridges, t->moat.profile);
			v->step = TV_NONE;
			tu_msg(a, 0, text);
		}
		if (t->moat.state == MOAT_FAILED && v->step != TV_NONE) {
			snprintf(text, sizeof(text), "no bridges: %s", t->moat.reason);
			v->step = TV_NONE;
			tu_msg(a, 1, text);
		}
	}
	if ((changed & MODEL_CAPTCHA) && v->step == TV_WAIT) {
		if (t->cap.done) {
			v->step = TV_ANSWER;
			tu_msg(a, 0,
			       t->moat.wrong ? "wrong answer: try this one"
			                     : "write what the picture says");
		} else {
			tu_cancel(a, out);
			tu_msg(a, 1, "the captcha came broken");
		}
	}
	if (changed & MODEL_FAILED) {
		enum req r = a->m.answered;
		if (r == REQ_IDENTITY || r == REQ_MOAT || r == REQ_SOLVE ||
		    r == REQ_CAPTCHA) {
			if (r != REQ_IDENTITY)
				tu_cancel(a, out);
			tu_msg(a, 1, a->m.error);
		}
	}
	if ((changed & MODEL_IDENTITY) && a->sec == SEC_TOR)
		tu_msg(a, 0, "new identity: the next connections take new circuits");
}
