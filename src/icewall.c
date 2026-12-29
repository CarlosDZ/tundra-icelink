#include "icewall.h"

#include <stdio.h>
#include <string.h>

const char *const icewall_keys[WALL_KEYS] = {
    "verdict", "interface", "protocol", "port", "from", "to", "profile"};

static void iw_msg(struct app *a, int err, const char *s) {
	snprintf(a->wall.msg, sizeof(a->wall.msg), "%s", s);
	a->wall.msg_err = err;
}

int icewall_col(const struct m_rule *x) {
	if (x->kind == RK_ONION)
		return WALL_IN;
	if (x->kind == RK_DEFAULT)
		return WALL_OUT;
	return strcmp(x->dir, "out") ? WALL_IN : WALL_OUT;
}

static void iw_key_of(const struct m_rule *x, char *out, size_t size) {
	if (x->kind == RK_ONION)
		snprintf(out, size, "o:%s:%s", x->svc, x->oport);
	else if (x->kind == RK_FIXED)
		snprintf(out, size, "f:%s %s %s", x->dir, x->verdict, x->what);
	else if (x->kind == RK_ROOT)
		snprintf(out, size, "r:%s", x->file);
	else if (x->kind == RK_ADDED)
		snprintf(out, size, "a:%s", x->id);
	else
		snprintf(out, size, "d:%s", x->dir);
}

int icewall_rows(const struct app *a, int col, int *rows, int max) {
	int n = 0;
	for (int i = 0; i < a->m.w.n && n < max; i++)
		if (icewall_col(&a->m.w.r[i]) == col)
			rows[n++] = i;
	return n;
}

int icewall_cursor(const struct app *a, int col, const int *rows, int n) {
	char key[WALL_KEY];
	for (int i = 0; i < n; i++) {
		iw_key_of(&a->m.w.r[rows[i]], key, sizeof(key));
		if (!strcmp(key, a->wall.cur[col]))
			return i;
	}
	if (!n)
		return -1;
	int r = a->wall.row[col];
	return r < 0 ? 0 : r < n ? r : n - 1;
}

static void iw_focus(struct app *a, int col, const int *rows, int n, int i) {
	if (i < 0 || i >= n)
		return;
	iw_key_of(&a->m.w.r[rows[i]], a->wall.cur[col], sizeof(a->wall.cur[col]));
	a->wall.row[col] = i;
}

int icewall_tor(const struct model *m) {
	if (m->t.tor.known)
		return strcmp(m->t.tor.state, "off") != 0;
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].tor, "on") || !strcmp(m->ifs[i].tor, "starting"))
			return 1;
	return 0;
}

int icewall_typed(int key) {
	return key == WK_PORT || key == WK_FROM || key == WK_TO;
}

static int iw_opt(char (*opts)[MODEL_VALUE], int n, int max, const char *s) {
	for (int i = 0; i < n; i++)
		if (!strcmp(opts[i], s))
			return n;
	if (n < max)
		snprintf(opts[n++], MODEL_VALUE, "%s", s);
	return n;
}

int icewall_options(const struct app *a, int key, char (*opts)[MODEL_VALUE],
                    int max) {
	static const char *const verdicts[] = {"allow", "deny"};
	static const char *const protos[] = {WALL_ANY, "tcp", "udp", "icmp",
	                                     "tcp,udp"};
	int n = 0;
	if (key == WK_VERDICT)
		for (size_t i = 0; i < sizeof(verdicts) / sizeof(*verdicts); i++)
			n = iw_opt(opts, n, max, verdicts[i]);
	if (key == WK_PROTOCOL)
		for (size_t i = 0; i < sizeof(protos) / sizeof(*protos); i++)
			n = iw_opt(opts, n, max, protos[i]);
	if (key == WK_INTERFACE) {
		n = iw_opt(opts, n, max, WALL_ANY);
		for (int i = 0; i < a->m.nif; i++)
			if (strcmp(a->m.ifs[i].name, "lo"))
				n = iw_opt(opts, n, max, a->m.ifs[i].name);
	}
	if (key == WK_PROFILE) {
		n = iw_opt(opts, n, max, WALL_ANY);
		for (int i = 0; i < a->m.nprof; i++)
			n = iw_opt(opts, n, max, a->m.profs[i].name);
	}
	return n;
}

static int iw_raw(const struct rdraft *d, int key, char *raw, size_t size) {
	const char *v = d->kv[key];
	int len = strcmp(v, "-") ? proto_decode(v, raw, size) : 0;
	if (len < 0)
		len = 0;
	raw[len] = '\0';
	return len;
}

int icewall_choice(const struct rdraft *d, int key,
                   char (*opts)[MODEL_VALUE], int n) {
	char raw[RULE_TEXT];
	const char *want = iw_raw(d, key, raw, sizeof(raw)) ? raw : WALL_ANY;
	for (int i = 0; i < n; i++)
		if (!strcmp(opts[i], want))
			return i;
	return -1;
}

int icewall_port_ok(const struct rdraft *d) {
	char raw[RULE_TEXT];
	iw_raw(d, WK_PROTOCOL, raw, sizeof(raw));
	return !strcmp(raw, "tcp") || !strcmp(raw, "udp") ||
	       !strcmp(raw, "tcp,udp");
}

int icewall_dirty(const struct rdraft *d) {
	if (d->is_new)
		return 1;
	for (int k = 0; k < WALL_KEYS; k++)
		if (strcmp(d->kv[k], d->orig[k]))
			return 1;
	return 0;
}

static void iw_set(char *kv, const char *raw) {
	if (!strcmp(raw, WALL_ANY) || !raw[0] ||
	    proto_encode(raw, strlen(raw), kv, RULE_TEXT) < 0)
		snprintf(kv, RULE_TEXT, "-");
}

static void iw_draft_from(struct app *a, const struct m_rule *x) {
	struct rdraft *d = &a->wall.d;
	const char *v[WALL_KEYS] = {x->verdict, x->iface, x->proto,  x->port,
	                            x->from,    x->to,    x->profile};
	memset(d, 0, sizeof(*d));
	d->on = 1;
	snprintf(d->id, sizeof(d->id), "%s", x->id);
	snprintf(d->dir, sizeof(d->dir), "%s", x->dir);
	for (int k = 0; k < WALL_KEYS; k++) {
		char raw[RULE_TEXT];
		if (k == WK_VERDICT || !strcmp(v[k], "-") ||
		    proto_decode(v[k], raw, sizeof(raw)) < 0)
			snprintf(d->kv[k], RULE_TEXT, "%s", v[k]);
		else
			iw_set(d->kv[k], raw);
	}
	memcpy(d->orig, d->kv, sizeof(d->kv));
	a->wall.msg[0] = '\0';
}

static const char *iw_connected(const struct model *m) {
	const char *p = NULL;
	for (int i = 0; i < m->nif; i++) {
		const struct m_iface *f = &m->ifs[i];
		if (strcmp(f->state, "connected") || !strcmp(f->profile, "-"))
			continue;
		if (p && strcmp(p, f->profile))
			return NULL;
		p = f->profile;
	}
	return p;
}

static void iw_new(struct app *a) {
	struct rdraft *d = &a->wall.d;
	memset(d, 0, sizeof(*d));
	d->on = d->is_new = 1;
	snprintf(d->dir, sizeof(d->dir), "%s",
	         a->wall.col == WALL_OUT ? "out" : "in");
	for (int k = 0; k < WALL_KEYS; k++)
		snprintf(d->kv[k], RULE_TEXT, "-");
	snprintf(d->kv[WK_VERDICT], RULE_TEXT, "allow");
	const char *p = iw_connected(&a->m);
	if (p)
		iw_set(d->kv[WK_PROFILE], p);
	memcpy(d->orig, d->kv, sizeof(d->kv));
	a->wall.msg[0] = '\0';
}

static void iw_word(char *out, size_t size, size_t *n, char sep,
                    const char *w) {
	if (*n >= size)
		return;
	int k = *n ? snprintf(out + *n, size - *n, "%c%s", sep, w)
	           : snprintf(out, size, "%s", w);
	*n = k < 0 ? size : *n + (size_t)k;
}

static int iw_bad_key(const struct rdraft *d) {
	for (int k = 1; k < WALL_KEYS; k++) {
		char raw[RULE_TEXT];
		if (!strcmp(d->kv[k], "-"))
			continue;
		if (proto_decode(d->kv[k], raw, sizeof(raw)) < 0)
			return k;
		for (const char *c = raw; *c; c++)
			if ((unsigned char)*c < 0x20 || *c == 0x7f)
				return k;
	}
	return -1;
}

static int iw_lines(const struct rdraft *d, char *line, size_t lsize, char *sub,
                    size_t ssize) {
	size_t n = 0, s = 0;
	const char *verdict = d->kv[WK_VERDICT];
	iw_word(line, lsize, &n, ' ', d->is_new ? "RULE-ADD" : "RULE-SET");
	iw_word(sub, ssize, &s, '\n', "rule");
	iw_word(sub, ssize, &s, '\n', d->is_new ? "add" : "set");
	if (!d->is_new) {
		iw_word(line, lsize, &n, ' ', d->id);
		iw_word(sub, ssize, &s, '\n', d->id);
	}
	iw_word(line, lsize, &n, ' ', verdict);
	iw_word(line, lsize, &n, ' ', "direction");
	iw_word(line, lsize, &n, ' ', d->dir);
	iw_word(sub, ssize, &s, '\n', d->dir);
	iw_word(sub, ssize, &s, '\n', verdict);
	for (int k = 1; k < WALL_KEYS; k++) {
		char raw[RULE_TEXT];
		if (!strcmp(d->kv[k], "-"))
			continue;
		if (proto_decode(d->kv[k], raw, sizeof(raw)) < 0)
			return -1;
		iw_word(line, lsize, &n, ' ', icewall_keys[k]);
		iw_word(line, lsize, &n, ' ', d->kv[k]);
		iw_word(sub, ssize, &s, '\n', icewall_keys[k]);
		iw_word(sub, ssize, &s, '\n', raw);
	}
	return n >= lsize || s >= ssize ? -1 : 0;
}

static char *iw_again(struct app *a, enum req r) {
	return a->wall.again[r - REQ_RULE_ADD];
}

static void iw_send(struct app *a, struct acts *out, enum req r,
                    const char *line, const char *sub) {
	snprintf(iw_again(a, r), PROTO_LINE, "%s", sub);
	app_send(out, r, line);
}

static void iw_save(struct app *a, struct acts *out) {
	struct rdraft *d = &a->wall.d;
	char line[PROTO_LINE], sub[PROTO_LINE], text[WALL_MSG];
	int bad = iw_bad_key(d);
	d->err_key[0] = d->err[0] = '\0';
	if (bad >= 0) {
		snprintf(d->err_key, sizeof(d->err_key), "%s", icewall_keys[bad]);
		snprintf(d->err, sizeof(d->err), "a control character");
		snprintf(text, sizeof(text), "not saved: %s has a control character",
		         icewall_keys[bad]);
		iw_msg(a, 1, text);
		return;
	}
	if (iw_lines(d, line, sizeof(line), sub, sizeof(sub)) < 0) {
		iw_msg(a, 1, "the rule does not fit in a line");
		return;
	}
	iw_send(a, out, d->is_new ? REQ_RULE_ADD : REQ_RULE_SET, line, sub);
	iw_msg(a, 0, "saving");
}

static void iw_delete(struct app *a, const struct m_rule *x, struct acts *out) {
	struct wallview *v = &a->wall;
	char key[WALL_KEY], line[PROTO_LINE], text[WALL_MSG];
	iw_key_of(x, key, sizeof(key));
	if (strcmp(v->armed, key)) {
		snprintf(v->armed, sizeof(v->armed), "%s", key);
		snprintf(text, sizeof(text), "x again deletes rule %s", x->id);
		iw_msg(a, 1, text);
		return;
	}
	v->armed[0] = '\0';
	snprintf(line, sizeof(line), "RULE-DELETE %s", x->id);
	iw_send(a, out, REQ_RULE_DELETE, line, "");
	v->msg[0] = '\0';
}

static void iw_order(struct app *a, const struct m_rule *x, const char *to,
                     struct acts *out) {
	char line[PROTO_LINE];
	snprintf(line, sizeof(line), "RULE-ORDER %s %s", x->id, to);
	iw_send(a, out, REQ_RULE_ORDER, line, "");
}

static void iw_toggle(struct app *a, const struct m_rule *x, struct acts *out) {
	char line[PROTO_LINE], sub[PROTO_LINE];
	if (x->kind == RK_ONION) {
		if (!x->closed && !x->closable) {
			iw_msg(a, 1, "icewall cannot close this service");
			return;
		}
		const char *w = x->closed ? "open" : "close";
		snprintf(line, sizeof(line), "ONION %s %s", w, x->svc);
		snprintf(sub, sizeof(sub), "onion\n%s\n%s", w, x->svc);
		iw_send(a, out, REQ_ONION, line, sub);
		return;
	}
	const char *w = strcmp(x->verdict, "allow") ? "allow" : "deny";
	snprintf(line, sizeof(line), "OUT %s", w);
	snprintf(sub, sizeof(sub), "out\n%s", w);
	iw_send(a, out, REQ_OUT, line, sub);
}

static void iw_root(struct app *a, enum req r, struct acts *out) {
	const char *again = iw_again(a, r);
	if (!a->askpass) {
		char cmd[PROTO_LINE], text[WALL_MSG];
		snprintf(cmd, sizeof(cmd), "%s", again);
		for (char *c = cmd; *c; c++)
			if (*c == '\n')
				*c = ' ';
		snprintf(text, sizeof(text),
		         "no credentials window in this session: run icelink %.180s "
		         "in a terminal",
		         cmd);
		iw_msg(a, 1, text);
		return;
	}
	if (out->n < APP_ACTS) {
		struct act *x = &out->a[out->n++];
		memset(x, 0, sizeof(*x));
		x->kind = ACT_SUDO;
		snprintf(x->line, sizeof(x->line), "%s", again);
	}
	a->sudo_busy = 1;
	a->sudo_for = SEC_ICEWALL;
	iw_msg(a, 0, "asking for root");
}

static void iw_key_error(struct rdraft *d, const char *e) {
	size_t n = strcspn(e, " ");
	snprintf(d->err_key, sizeof(d->err_key), "%.*s", (int)n, e);
	snprintf(d->err, sizeof(d->err), "%s", e + n + (e[n] == ' '));
}

static void iw_failed(struct app *a, struct acts *out) {
	struct rdraft *d = &a->wall.d;
	enum req r = a->m.answered;
	const char *e = a->m.error;
	if (!strcmp(e, "root required") && iw_again(a, r)[0]) {
		iw_root(a, r, out);
		return;
	}
	if (d->on && (r == REQ_RULE_ADD || r == REQ_RULE_SET) &&
	    !strncmp(e, "key ", 4)) {
		iw_key_error(d, e + 4);
		iw_msg(a, 1, "not saved: see the marked row");
		return;
	}
	iw_msg(a, 1, e);
}

void icewall_changed(struct app *a, int changed, struct acts *out) {
	struct wallview *v = &a->wall;
	struct model *m = &a->m;
	if ((changed & MODEL_RULES_STALE) && v->opened)
		app_send(out, REQ_RULES, "RULES");
	if ((changed & MODEL_RULE_SAVED) && v->d.on) {
		snprintf(v->cur[icewall_col(&m->w.last)], WALL_KEY, "a:%s",
		         m->w.last.id);
		memset(&v->d, 0, sizeof(v->d));
		iw_msg(a, 0, "saved");
	}
	if ((changed & MODEL_RULE_DONE) && !strcmp(v->msg, "saving"))
		v->msg[0] = '\0';
	if ((changed & MODEL_FAILED) && model_rule_req(m->answered))
		iw_failed(a, out);
}

void icewall_sudo_done(struct app *a, int status, const char *text,
                       struct acts *out) {
	struct wallview *v = &a->wall;
	char first[WALL_MSG], id[RULE_WORD];
	size_t n = strcspn(text, "\n");
	snprintf(first, sizeof(first), "%.*s", (int)n, text);
	a->sudo_busy = 0;
	if (status == 0) {
		if (v->d.on && proto_is(first, "added") &&
		    proto_word(first, 1, id, sizeof(id)) == 0)
			snprintf(v->cur[strcmp(v->d.dir, "out") ? WALL_IN : WALL_OUT],
			         WALL_KEY, "a:%s", id);
		memset(&v->d, 0, sizeof(v->d));
		iw_msg(a, 0, "saved");
	} else if (v->d.on && !strncmp(first, "icelink: key ", 13)) {
		iw_key_error(&v->d, first + 13);
		iw_msg(a, 1, "not saved: see the marked row");
	} else {
		iw_msg(a, 1, first[0] ? first : "not saved");
	}
	app_send(out, REQ_RULES, "RULES");
}

void icewall_open(struct app *a, struct acts *out) {
	a->wall.opened = 1;
	a->wall.order = 0;
	a->wall.msg[0] = '\0';
	app_send(out, REQ_RULES, "RULES");
	app_send(out, REQ_PROFILES, "PROFILES");
}

static int iw_moves(const struct key *k) {
	uint32_t c = k->code;
	if (k->mods & ~MOD_SHIFT)
		return 0;
	if (c == 'J' || (c == 'j' && k->mods == MOD_SHIFT))
		return 2;
	if (c == 'K' || (c == 'k' && k->mods == MOD_SHIFT))
		return -2;
	if (c == 'j' || c == KEY_DOWN)
		return 1;
	if (c == 'k' || c == KEY_UP)
		return -1;
	return 0;
}

static void iw_clamp(int *v, int n) {
	if (*v >= n)
		*v = n - 1;
	if (*v < 0)
		*v = 0;
}

static int iw_text_key(const struct key *k, char *text, int *len, int max) {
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

static void iw_begin(struct app *a, int key) {
	struct rdraft *d = &a->wall.d;
	char raw[RULE_TEXT];
	iw_raw(d, key, raw, sizeof(raw));
	d->mode = WM_TEXT;
	snprintf(d->text, sizeof(d->text), "%s", raw);
	d->len = (int)strlen(d->text);
}

static void iw_pick(struct rdraft *d, int key, const char *opt) {
	if (key == WK_VERDICT)
		snprintf(d->kv[key], RULE_TEXT, "%s",
		         strcmp(opt, "deny") ? "allow" : "deny");
	else
		iw_set(d->kv[key], opt);
}

static void iw_step(struct app *a, int key, int delta, int wrap) {
	struct rdraft *d = &a->wall.d;
	char opts[WALL_OPTIONS][MODEL_VALUE];
	int n = icewall_options(a, key, opts, WALL_OPTIONS);
	if (!n)
		return;
	int c = icewall_choice(d, key, opts, n);
	if (c < 0)
		c = delta > 0 ? -1 : n;
	c += delta;
	if (wrap)
		c = (c % n + n) % n;
	iw_clamp(&c, n);
	iw_pick(d, key, opts[c]);
}

static int iw_side(const struct key *k) {
	if (k->mods)
		return 0;
	if (k->code == 'h' || k->code == KEY_LEFT)
		return -1;
	if (k->code == 'l' || k->code == KEY_RIGHT)
		return 1;
	return 0;
}

static void iw_editor_key(struct app *a, const struct key *k,
                          struct acts *out) {
	struct rdraft *d = &a->wall.d;
	if (k->type == KEY_RELEASE)
		return;
	iw_clamp(&d->row, WALL_KEYS);
	int save = k->code == 's' && k->mods == MOD_CTRL;
	if (d->mode == WM_TEXT) {
		if (k->code == KEY_ESC) {
			d->mode = WM_NONE;
		} else if (k->code == KEY_ENTER || save) {
			iw_set(d->kv[d->row], d->text);
			d->mode = WM_NONE;
		} else {
			iw_text_key(k, d->text, &d->len, WALL_TEXT - 1);
		}
		if (!save)
			return;
	}
	if (save) {
		d->warned = 0;
		if (a->sudo_busy)
			iw_msg(a, 0, "still asking for root");
		else if (!icewall_dirty(d))
			iw_msg(a, 0, "nothing to save");
		else
			iw_save(a, out);
		return;
	}
	if (k->code == KEY_ESC && !k->mods) {
		if (icewall_dirty(d) && !d->warned) {
			d->warned = 1;
			iw_msg(a, 1,
			       "unsaved changes: Esc again drops them, Ctrl+S saves "
			       "them");
			return;
		}
		memset(d, 0, sizeof(*d));
		a->wall.msg[0] = '\0';
		return;
	}
	d->warned = 0;
	int mv = iw_moves(k), typed = icewall_typed(d->row), side = iw_side(k);
	if (mv == 1 || mv == -1) {
		d->row += mv;
		iw_clamp(&d->row, WALL_KEYS);
	} else if (side && !typed) {
		iw_step(a, d->row, side, 0);
	} else if (k->code == KEY_ENTER && !k->mods) {
		if (typed)
			iw_begin(a, d->row);
		else
			iw_step(a, d->row, 1, 1);
	} else if (typed && !k->mods &&
	           (k->code == KEY_DELETE || k->code == KEY_BACKSPACE)) {
		snprintf(d->kv[d->row], RULE_TEXT, "-");
	}
}

static void iw_order_key(struct app *a, const struct m_rule *x,
                         const struct key *k, struct acts *out) {
	struct wallview *v = &a->wall;
	if (k->type == KEY_RELEASE)
		return;
	if (!x || x->kind != RK_ADDED || k->code == KEY_ESC) {
		v->order = 0;
		return;
	}
	if (k->code == KEY_ENTER) {
		if (!v->len) {
			iw_msg(a, 1, "a place from 1");
			return;
		}
		iw_order(a, x, v->text, out);
		v->order = 0;
		return;
	}
	if (k->code == KEY_BACKSPACE || (k->code >= '0' && k->code <= '9'))
		iw_text_key(k, v->text, &v->len, 3);
}

static int iw_root_busy(struct app *a) {
	if (a->sudo_busy)
		iw_msg(a, 0, "still asking for root");
	return a->sudo_busy;
}

void icewall_key(struct app *a, const struct key *k, struct acts *out) {
	struct wallview *v = &a->wall;
	if (v->d.on) {
		iw_editor_key(a, k, out);
		return;
	}
	static int rows[WALL_ROWS];
	int n = icewall_rows(a, v->col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, v->col, rows, n);
	const struct m_rule *x = cur >= 0 ? &a->m.w.r[rows[cur]] : NULL;
	if (v->order) {
		iw_order_key(a, x, k, out);
		return;
	}
	if (k->type == KEY_RELEASE)
		return;
	uint32_t c = k->code;
	int was_armed = v->armed[0] != '\0';
	if (c != 'x')
		v->armed[0] = '\0';
	if (was_armed && c != 'x')
		v->msg[0] = '\0';
	if (c == KEY_ESC && !k->mods) {
		a->sec = SEC_MENU;
		return;
	}
	int mv = iw_moves(k);
	if (mv == 1 || mv == -1) {
		iw_focus(a, v->col, rows, n, cur + mv);
		return;
	}
	if (k->mods & ~MOD_SHIFT)
		return;
	if (c == 'h' || c == KEY_LEFT || c == 'l' || c == KEY_RIGHT) {
		v->col = c == 'l' || c == KEY_RIGHT ? WALL_OUT : WALL_IN;
		return;
	}
	int own = x && x->kind == RK_ADDED;
	if (mv && own) {
		if (!iw_root_busy(a))
			iw_order(a, x, mv > 0 ? "down" : "up", out);
	} else if (mv && x) {
		iw_msg(a, 0, "only the added rules move");
	} else if (c == KEY_ENTER && own) {
		iw_draft_from(a, x);
	} else if (c == KEY_ENTER && x && x->kind == RK_ROOT) {
		char text[WALL_MSG];
		snprintf(text, sizeof(text), "a rule of root: it changes in %s",
		         x->file);
		iw_msg(a, 0, text);
	} else if (c == KEY_ENTER && x && x->kind == RK_FIXED) {
		iw_msg(a, 0, "a rule of icewall itself");
	} else if (c == 'n') {
		iw_new(a);
	} else if (c == 'x' && own) {
		if (!iw_root_busy(a))
			iw_delete(a, x, out);
	} else if (c == 'm' && own) {
		v->order = 1;
		v->text[0] = '\0';
		v->len = 0;
	} else if (c == ' ' && x &&
	           (x->kind == RK_ONION || x->kind == RK_DEFAULT)) {
		if (!iw_root_busy(a))
			iw_toggle(a, x, out);
	}
}

void icewall_click(struct app *a, enum zone_kind kind, int ref,
                   struct acts *out) {
	struct wallview *v = &a->wall;
	struct key enter = {.code = KEY_ENTER, .type = KEY_PRESS};
	if (v->order)
		return;
	if (v->d.on) {
		struct rdraft *d = &v->d;
		if (ref < 0 || (kind != ZONE_NODE && kind != ZONE_OPTION))
			return;
		if (d->mode == WM_TEXT) {
			iw_set(d->kv[d->row], d->text);
			d->mode = WM_NONE;
		}
		int k = kind == ZONE_OPTION ? ref / WALL_OPTIONS : ref;
		if (k >= WALL_KEYS)
			return;
		d->row = k;
		d->warned = 0;
		if (kind == ZONE_OPTION && !icewall_typed(k)) {
			char opts[WALL_OPTIONS][MODEL_VALUE];
			int n = icewall_options(a, k, opts, WALL_OPTIONS);
			if (ref % WALL_OPTIONS < n)
				iw_pick(d, k, opts[ref % WALL_OPTIONS]);
		} else if (kind == ZONE_NODE && icewall_typed(k)) {
			iw_begin(a, k);
		}
		return;
	}
	if (kind == ZONE_TAB && (ref == WALL_IN || ref == WALL_OUT)) {
		v->col = ref;
		return;
	}
	if (kind != ZONE_NODE || ref < 0)
		return;
	static int rows[WALL_ROWS];
	int col = ref / WALL_ROWS, i = ref % WALL_ROWS;
	int n = icewall_rows(a, col, rows, WALL_ROWS);
	if (col > WALL_OUT || i >= n)
		return;
	int same = v->col == col && icewall_cursor(a, col, rows, n) == i;
	v->col = col;
	iw_focus(a, col, rows, n, i);
	if (same)
		icewall_key(a, &enter, out);
}
