#include "wallscene.h"

#include <stdio.h>
#include <string.h>

#include "icewall.h"
#include "profscene.h"
#include "text.h"

#define MID " \xc2\xb7 "
#define ARROW " \xe2\x86\x92 "

static void ws_add(char *out, size_t size, size_t *n, const char *a,
                   const char *b) {
	if (*n >= size || !strcmp(b, "-"))
		return;
	char shown[MODEL_VALUE];
	netmap_name(b, shown, sizeof(shown));
	int w = snprintf(out + *n, size - *n, "%s%s%s%s", *n ? " " : "", a,
	                 a[0] ? " " : "", shown);
	*n = w < 0 ? size : *n + (size_t)w;
}

void wallscene_rule(const struct m_rule *x, char *out, size_t size) {
	size_t n = 0;
	out[0] = '\0';
	ws_add(out, size, &n, "", x->verdict);
	size_t bare = n;
	ws_add(out, size, &n, "", x->proto);
	ws_add(out, size, &n, "port", x->port);
	ws_add(out, size, &n, "from", x->from);
	ws_add(out, size, &n, "to", x->to);
	ws_add(out, size, &n, "on", x->iface);
	if (n == bare)
		ws_add(out, size, &n, "", "all");
}

static int ws_profile(struct scene *sc, int x, int y, const char *enc,
                      int attr, int fg) {
	char shown[MODEL_SSID], num[MODEL_SSID], text[MODEL_SSID];
	netmap_name(enc, shown, sizeof(shown));
	if (!sc) {
		if (!profscene_split(shown, num, sizeof(num), text, sizeof(text)))
			return scene_width(shown);
		return scene_width(num) + 1 + scene_width(text);
	}
	if (profscene_split(shown, num, sizeof(num), text, sizeof(text)))
		x = scene_put(sc, x, y, num, A_DIM, FG_DEFAULT) + 1;
	else
		snprintf(text, sizeof(text), "%s", shown);
	return scene_put(sc, x, y, text, attr, fg);
}

static int ws_verdict_fg(const char *v) {
	if (!strcmp(v, "allow") || !strcmp(v, "accept"))
		return FG_GREEN;
	if (!strcmp(v, "deny") || !strcmp(v, "drop") || !strcmp(v, "reject"))
		return FG_RED;
	return FG_DEFAULT;
}

static const char *ws_tag(const struct m_rule *x, int *fg) {
	*fg = FG_DEFAULT;
	if (x->kind == RK_ROOT) {
		*fg = FG_YELLOW;
		return "root";
	}
	if (x->kind == RK_ONION) {
		*fg = x->closed ? FG_RED : FG_GREEN;
		return x->closed ? "closed" : "open";
	}
	if (x->kind == RK_DEFAULT)
		return !strcmp(x->origin, "added")  ? "from icelink"
		       : !strcmp(x->origin, "file") ? "from the files"
		                                    : "unset";
	if (x->kind == RK_ADDED && !x->active)
		return "inactive";
	return NULL;
}

static void ws_row(struct scene *sc, const struct m_rule *x, int px, int y,
                   int w, int on) {
	char text[RULE_TEXT * 4];
	int dim = (x->kind == RK_ADDED && !x->active) || x->kind == RK_FIXED;
	int attr = on ? A_BOLD : dim ? A_DIM : 0, tfg;
	const char *tag = ws_tag(x, &tfg);
	int right = px + w - (tag ? scene_width(tag) + 1 : 0);
	const char *head = x->kind == RK_ONION ? "onion" : x->verdict;
	int hfg = on                     ? FG_DEFAULT
	          : x->kind == RK_ONION  ? FG_MAGENTA
	          : dim                  ? FG_DEFAULT
	                                 : ws_verdict_fg(x->verdict);
	scene_put(sc, px, y, head, attr, hfg);
	int tx = px + 8, pfx = 0, prof = 0;
	if (x->kind == RK_ONION) {
		char svc[MODEL_SSID];
		netmap_name(x->svc, svc, sizeof(svc));
		snprintf(text, sizeof(text), "%s %s" ARROW "%s", svc, x->oport,
		         x->target);
	} else if (x->kind == RK_FIXED) {
		snprintf(text, sizeof(text), "%s", x->what);
	} else if (x->kind == RK_DEFAULT) {
		snprintf(text, sizeof(text), "when no rule matches");
		attr |= on ? 0 : A_DIM;
	} else {
		struct m_rule bare = *x;
		snprintf(bare.verdict, sizeof(bare.verdict), "-");
		wallscene_rule(&bare, text, sizeof(text));
		if (strcmp(x->profile, "-")) {
			prof = 1;
			pfx = scene_width(MID) + ws_profile(NULL, 0, 0, x->profile, 0, 0);
		}
	}
	int room = right - tx - pfx - 1;
	text[text_fit(text, strlen(text), room < 1 ? 1 : room)] = '\0';
	int e = scene_put(sc, tx, y, text, attr, FG_DEFAULT);
	if (prof) {
		e = scene_put(sc, e, y, MID, A_DIM, FG_DEFAULT);
		ws_profile(sc, e, y, x->profile, dim && !on ? A_DIM : attr,
		           on ? FG_DEFAULT : FG_MAGENTA);
	}
	if (tag)
		scene_put(sc, px + w - scene_width(tag), y, tag,
		          tfg == FG_DEFAULT && !on ? A_DIM : 0, on ? FG_DEFAULT : tfg);
}

static void ws_pair(struct pen *p, const char *key, const char *value,
                    int attr) {
	char shown[MODEL_VALUE];
	if (!strcmp(value, "-"))
		return;
	netmap_name(value, shown, sizeof(shown));
	if (!scene_pen_fits(p, scene_width(key) + 1 + scene_width(shown)))
		return;
	p->x = scene_put(p->sc, p->x, p->y, key, A_DIM, FG_DEFAULT) + 1;
	p->x = scene_put(p->sc, p->x, p->y, shown, attr, FG_DEFAULT) + 2;
}

static void ws_service(struct pen *p, const struct m_rule *x, int attr) {
	char s[RULE_WORD * 2 + RULE_TEXT + 2];
	int proto = strcmp(x->proto, "-") != 0, port = strcmp(x->port, "-") != 0;
	if (!proto && !port)
		return;
	snprintf(s, sizeof(s), "%s%s%s", proto ? x->proto : "port",
	         " ", port ? x->port : "");
	s[strlen(s) - (port ? 0 : 1)] = '\0';
	scene_pen_chip(p, "", s, NULL, "border", attr, FG_DEFAULT);
}

static void ws_head(struct scene *sc, struct layer *l, const struct m_rule *x,
                    int px, int y) {
	const char *head = x->kind == RK_ONION ? "onion" : x->verdict;
	int vfg = x->kind == RK_ONION ? FG_MAGENTA : ws_verdict_fg(x->verdict);
	const char *c = vfg == FG_MAGENTA ? "color5"
	                : vfg == FG_GREEN ? "accent"
	                : vfg == FG_RED   ? "alert"
	                                  : "border";
	int fixed = x->kind == RK_FIXED, idle = x->kind == RK_ADDED && !x->active;
	struct box hb = {px, y, WALLSCENE_HEAD, 1};
	int hx = px + (WALLSCENE_HEAD - scene_width(head)) / 2;
	if (fixed || idle) {
		scene_pill(sc, l, hb, NULL, fixed ? "border" : c, 1);
		scene_put(sc, hx, y, head, fixed ? A_DIM : 0,
		          fixed ? FG_DEFAULT : vfg);
		return;
	}
	scene_pill(sc, l, hb, c, NULL, 0);
	scene_put(sc, hx, y, head, A_BOLD, vfg == FG_DEFAULT ? FG_DEFAULT : FG_INK);
}

static void ws_grow(struct scene *sc, struct layer *l, const struct m_rule *x,
                    int px, int y, int w, int on) {
	int fixed = x->kind == RK_FIXED, idle = x->kind == RK_ADDED && !x->active;
	int attr = on ? A_BOLD : idle || fixed ? A_DIM : 0, tfg;
	ws_head(sc, l, x, px, y);
	const char *tag = ws_tag(x, &tfg);
	int tw = tag ? scene_width(tag) : 0;
	int pill_tag = tag && tfg != FG_DEFAULT;
	struct pen p = {sc, l, px + WALLSCENE_HEAD + 3, y,
	                   px + w - (tag ? tw + 3 : 0), 0};
	if (x->kind == RK_ONION) {
		char svc[MODEL_SSID];
		netmap_name(x->svc, svc, sizeof(svc));
		scene_pen_text(&p, svc, A_BOLD, FG_DEFAULT);
		p.x++;
		scene_pen_chip(&p, "", x->oport, NULL, "border", attr, FG_DEFAULT);
		scene_pen_text(&p, "\xe2\x86\x92", A_DIM, FG_DEFAULT);
		p.x++;
		scene_pen_text(&p, x->target, attr, FG_DEFAULT);
	} else if (fixed) {
		scene_pen_text(&p, x->what, attr, FG_DEFAULT);
	} else if (x->kind == RK_DEFAULT) {
		scene_pen_text(&p, "when no rule matches", on ? A_BOLD : A_DIM, FG_DEFAULT);
	} else {
		int start = p.x;
		ws_service(&p, x, attr);
		ws_pair(&p, "from", x->from, attr);
		ws_pair(&p, "to", x->to, attr);
		ws_pair(&p, "on", x->iface, attr);
		if (p.x == start)
			scene_pen_text(&p, "everything", attr, FG_DEFAULT);
		if (strcmp(x->profile, "-")) {
			char shown[MODEL_SSID], num[MODEL_SSID], text[MODEL_SSID];
			netmap_name(x->profile, shown, sizeof(shown));
			if (!profscene_split(shown, num, sizeof(num), text, sizeof(text))) {
				num[0] = '\0';
				snprintf(text, sizeof(text), "%s", shown);
			}
			p.x++;
			scene_pen_chip(&p, num, text, NULL, "color5", idle ? A_DIM : attr,
			        FG_MAGENTA);
		}
	}
	if (!tag)
		return;
	int tx = px + w - tw;
	if (pill_tag)
		scene_pill(sc, l, (struct box){tx, y, tw, 1}, NULL,
		           tfg == FG_YELLOW ? "warn"
		           : tfg == FG_GREEN ? "accent"
		                             : "alert",
		           1);
	scene_put(sc, tx, y, tag, pill_tag ? 0 : A_DIM, tfg);
}

static int ws_spaced(int n, int room) { return n > 0 && 2 * n - 1 <= room; }

static void ws_list(struct scene *sc, const struct app *a, int col,
                    struct box b, int tabs) {
	static int rows[WALL_ROWS];
	static const char *const names[] = {"In", "Out"};
	const struct wallview *v = &a->wall;
	int n = icewall_rows(a, col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, col, rows, n), focus = v->col == col;
	struct layer *l = scene_panel(sc, col == WALL_IN ? LAYER_WALL_IN
	                                                 : LAYER_WALL_OUT,
	                              b, focus);
	if (tabs)
		scene_tabs(sc, l, b.x + 2, b.y + 1, names, 2, col, 1);
	else {
		scene_tabs(sc, l, b.x + 2, b.y + 1, &names[col], 1, 0, 0);
		scene_zone_add(sc, (struct box){b.x, b.y, b.w, 2}, ZONE_TAB, col);
	}
	char count[24];
	snprintf(count, sizeof(count), "%d rule%s", n, n == 1 ? "" : "s");
	if (a->m.w.known && !tabs)
		scene_put(sc, b.x + 5 + scene_width(names[col]), b.y + 1, count,
		          A_DIM, FG_DEFAULT);
	int top = b.y + 3, room = b.h - 4, in = b.x + 2, iw = b.w - 4;
	int step = ws_spaced(n, room) ? 2 : 1, vis = step == 2 ? n : room;
	struct layer *rl =
	    step == 2 ? scene_layer(sc, col == WALL_IN ? LAYER_WALL_INROWS
	                                               : LAYER_WALL_OUTROWS,
	                            0, 0, 0)
	              : NULL;
	if (!a->m.w.known)
		scene_put(sc, in + 1, top, "reading the rules", A_DIM, FG_DEFAULT);
	else if (!n)
		scene_put(sc, in + 1, top, "nothing", A_DIM, FG_DEFAULT);
	int off = profscene_offset(cur, n, vis);
	if (rl && cur >= off && cur - off < vis)
		scene_box(sc, rl, (struct box){in, top + step * (cur - off), iw, 1},
		          focus ? BOX_FOCUS : BOX_PLAIN);
	for (int i = off; i < n && i - off < vis; i++) {
		int y = top + step * (i - off), on = i == cur;
		if (on && !rl)
			scene_bar(sc, l, (struct box){in, y, iw, 1}, focus);
		scene_zone_add(sc, (struct box){b.x, y, b.w, 1}, ZONE_NODE,
		               col * WALL_ROWS + i);
		if (rl)
			ws_grow(sc, rl, &a->m.w.r[rows[i]], in + 1, y, iw - 2,
			        on && focus);
		else
			ws_row(sc, &a->m.w.r[rows[i]], in + 1, y, iw - 2, on && focus);
	}
	if (off > 0)
		scene_put(sc, b.x + b.w - 3, top, "\xe2\x86\x91", A_DIM, FG_DEFAULT);
	if (off + vis < n)
		scene_put(sc, b.x + b.w - 3, top + vis - 1, "\xe2\x86\x93", A_DIM,
		          FG_DEFAULT);
}

static int ws_count(const struct app *a, int col) {
	static int rows[WALL_ROWS];
	return icewall_rows(a, col, rows, WALL_ROWS);
}

static int ws_actions(const struct m_rule *x, struct button *bt) {
	int n = 0;
	if (x && x->kind == RK_ADDED) {
		bt[n++] = (struct button){"Enter", "edit", KEY_ENTER, 0,
		                          BOX_PLAIN, ZONE_NONE, 0};
		bt[n++] = (struct button){"x", "delete", 'x', 0, BOX_PLAIN,
		                          ZONE_NONE, 0};
		bt[n++] = (struct button){"m", "place", 'm', 0, BOX_PLAIN,
		                          ZONE_NONE, 0};
	} else if (x && x->kind == RK_ONION && (x->closed || x->closable)) {
		bt[n++] = (struct button){"Space", x->closed ? "open" : "close", ' ',
		                          0, BOX_PLAIN, ZONE_NONE, 0};
	} else if (x && x->kind == RK_DEFAULT) {
		bt[n++] = (struct button){"Space",
		                          strcmp(x->verdict, "allow") ? "allow"
		                                                      : "deny",
		                          ' ',
		                          0,
		                          BOX_PLAIN,
		                          ZONE_NONE,
		                          0};
	}
	bt[n++] = (struct button){"n", "new", 'n', 0, BOX_PLAIN, ZONE_NONE, 0};
	return n;
}

static void ws_detail(struct scene *sc, const struct app *a, struct box b) {
	static int rows[WALL_ROWS];
	const struct wallview *v = &a->wall;
	int n = icewall_rows(a, v->col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, v->col, rows, n);
	const struct m_rule *x = cur >= 0 ? &a->m.w.r[rows[cur]] : NULL;
	char title[RULE_WORD + 16], text[RULE_TEXT * 2];
	text[0] = '\0';
	snprintf(title, sizeof(title), "Rule");
	if (x && x->kind == RK_ROOT) {
		snprintf(title, sizeof(title), "Root rule");
		snprintf(text, sizeof(text), "from %s", x->file);
	} else if (x && x->kind == RK_ADDED) {
		snprintf(title, sizeof(title), "Rule %s", x->id);
		snprintf(text, sizeof(text), "added from icelink%s",
		         x->active ? "" : "; its profile is not active");
	} else if (x && x->kind == RK_ONION) {
		snprintf(title, sizeof(title), "Onion service");
		snprintf(text, sizeof(text), "tor brings port %s to %s%s", x->oport,
		         x->target, x->closable ? "" : "; icewall cannot close it");
	} else if (x && x->kind == RK_FIXED) {
		snprintf(title, sizeof(title), "Fixed rule");
		snprintf(text, sizeof(text), "always, before the files");
	} else if (x) {
		snprintf(title, sizeof(title), "Default");
		snprintf(text, sizeof(text), "what goes out when no rule matches");
	}
	struct layer *l = scene_panel(sc, LAYER_WALL_RULE, b, 0);
	const char *t = title;
	scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
	text[text_fit(text, strlen(text), b.w - 6)] = '\0';
	scene_put(sc, b.x + 3, b.y + 3, text, A_DIM, FG_DEFAULT);
	if (v->order)
		return;
	struct button bt[5];
	int nb = ws_actions(x, bt), bw = 0;
	for (int i = 0; i < nb; i++)
		bw += scene_button_width(&bt[i]) + (i ? 2 : 0);
	int bx = b.x + b.w - 3 - bw;
	if (bx < b.x + 4 + scene_width(title))
		return;
	struct layer *bl = scene_layer(sc, LAYER_WALL_ACTS, 0, 0, b.y + 1);
	scene_buttons(sc, bl, bx, b.y + 1, b.x + b.w - 3, bt, nb);
}

static void ws_lists(struct scene *sc, const struct app *a) {
	int y0 = SCENE_SUB, end = sc->h - 2;
	if (icewall_tor(&a->m)) {
		struct layer *wl = scene_layer(sc, LAYER_WALL_WARN, 0, 0, SCENE_SUB);
		static const char *const mode = "tor mode";
		scene_pill(sc, wl, (struct box){3, SCENE_SUB, scene_width(mode), 1},
		           "warn", NULL, 0);
		int x = scene_put(sc, 3, SCENE_SUB, mode, 0, FG_INK);
		scene_put(sc, x + 2, SCENE_SUB,
		          "the rules of the files and the added ones do not apply", 0,
		          FG_YELLOW);
		y0 += 2;
	}
	int two = sc->w >= WALLSCENE_TWO;
	int n = two ? ws_count(a, WALL_IN) : ws_count(a, a->wall.col);
	if (two && ws_count(a, WALL_OUT) > n)
		n = ws_count(a, WALL_OUT);
	int detail = end - y0 >= 14 ? 5 : 0;
	if (detail && !ws_spaced(n, end - y0 - detail - 4) &&
	    ws_spaced(n, end - y0 - 4))
		detail = 0;
	int lh = end - y0 - detail;
	if (lh < 5)
		return;
	if (two) {
		int half = (sc->w - 2) / 2;
		ws_list(sc, a, WALL_IN, (struct box){1, y0, half, lh}, 0);
		ws_list(sc, a, WALL_OUT, (struct box){1 + half, y0, sc->w - 2 - half, lh},
		        0);
	} else {
		ws_list(sc, a, a->wall.col, (struct box){1, y0, sc->w - 2, lh}, 1);
	}
	if (detail)
		ws_detail(sc, a, (struct box){1, y0 + lh, sc->w - 2, detail});
}

static const char *const ws_help[WALL_KEYS][3] = {
    {"allow lets the traffic through; deny drops it"},
    {"only the traffic of this interface", "any: every interface"},
    {"tcp, udp, icmp, or tcp and udp", "any: every protocol"},
    {"destination port: a number, a list, a range or a mix",
     "only with tcp and udp, up to 16", "22 \xc2\xb7 22,443 \xc2\xb7 8000-8100"},
    {"source: an IPv4 address or network",
     "an address with bits outside its prefix is refused",
     "192.168.1.10 \xc2\xb7 10.0.0.0/8"},
    {"destination: an IPv4 address or network",
     "192.168.1.10 \xc2\xb7 10.0.0.0/8"},
    {"the rule applies only while that profile is active", "any: always"}};

static int ws_chips(struct scene *sc, struct layer *l, const struct app *a,
                    int k, int x, int y, int right) {
	static char opts[WALL_OPTIONS + 1][MODEL_VALUE];
	static char num[WALL_OPTIONS + 1][MODEL_VALUE];
	static char text[WALL_OPTIONS + 1][MODEL_VALUE];
	struct chip c[WALL_OPTIONS + 1];
	int n = icewall_options(a, k, opts, WALL_OPTIONS);
	int cur = icewall_choice(&a->wall.d, k, opts, n);
	if (cur < 0 && strcmp(a->wall.d.kv[k], "-")) {
		netmap_name(a->wall.d.kv[k], opts[n], sizeof(opts[n]));
		cur = n++;
	}
	for (int i = 0; i < n; i++) {
		char shown[MODEL_VALUE];
		netmap_name(opts[i], shown, sizeof(shown));
		if (!profscene_split(shown, num[i], sizeof(num[i]), text[i],
		                     sizeof(text[i])))
			num[i][0] = '\0';
		c[i] = (struct chip){num[i], text[i], NULL, FG_DEFAULT, FG_DEFAULT};
		if (k == WK_VERDICT) {
			int deny = !strcmp(opts[i], "deny");
			c[i].fill = deny ? "alert" : "accent";
			c[i].fg = deny ? FG_RED : FG_GREEN;
			c[i].chosen_fg = FG_INK;
		}
	}
	return scene_chips(sc, l, x, y, right, c, n, cur, k * WALL_OPTIONS);
}

static int ws_field(struct scene *sc, struct layer *l, const struct rdraft *d,
                    int k, int x, int y, int right) {
	int fw = right - x - 2 < 32 ? right - x - 2 : 32;
	if (fw < 8)
		fw = 8;
	int editing = d->row == k && d->mode == WM_TEXT;
	int off = k == WK_PORT && !icewall_port_ok(d);
	int set = strcmp(d->kv[k], "-") != 0;
	scene_pill(sc, l, (struct box){x + 1, y, fw, 1},
	           off ? NULL : "background", editing ? "focus" : "border",
	           editing ? 2 : 1);
	scene_zone_add(sc, (struct box){x, y, fw + 2, 1}, ZONE_NODE, k);
	if (editing) {
		const char *shown = d->text;
		while (scene_width(shown) >= fw - 1 && *shown)
			shown++;
		int e = scene_put(sc, x + 2, y, shown, 0, FG_DEFAULT);
		scene_put(sc, e, y, "\xe2\x96\x8f", 0, FG_SKY);
	} else if (set) {
		char v[MODEL_VALUE];
		netmap_name(d->kv[k], v, sizeof(v));
		size_t fit = text_fit(v, strlen(v), fw - 2);
		v[fit] = '\0';
		scene_put(sc, x + 2, y, v, off ? A_DIM : 0, FG_DEFAULT);
	} else {
		scene_put(sc, x + 2, y, WALL_ANY, A_DIM, FG_DEFAULT);
	}
	int hx = x + fw + 3;
	const char *hint = off            ? "only with tcp or udp"
	                   : k == WK_PORT ? "22, 8000-8100"
	                                  : "10.0.0.0/8";
	if (hx + scene_width(hint) > right)
		return x + fw + 2;
	int warn = off && set;
	return scene_put(sc, hx, y, hint, warn ? 0 : A_DIM,
	                 warn ? FG_YELLOW : FG_DEFAULT);
}

static int ws_draft(struct scene *sc, const struct rdraft *d, int x, int y,
                    int room, int on) {
	struct m_rule r = {.kind = RK_ADDED, .active = 1};
	const char *src[WALL_KEYS] = {"-", d->kv[WK_INTERFACE], d->kv[WK_PROTOCOL],
	                              d->kv[WK_PORT], d->kv[WK_FROM], d->kv[WK_TO],
	                              d->kv[WK_PROFILE]};
	char *dst[WALL_KEYS] = {r.verdict, r.iface, r.proto,  r.port,
	                        r.from,    r.to,    r.profile};
	size_t len[WALL_KEYS] = {sizeof(r.verdict), sizeof(r.iface),
	                         sizeof(r.proto),   sizeof(r.port),
	                         sizeof(r.from),    sizeof(r.to),
	                         sizeof(r.profile)};
	for (int k = 0; k < WALL_KEYS; k++)
		snprintf(dst[k], len[k], "%s", src[k]);
	char rule[RULE_TEXT * 2];
	wallscene_rule(&r, rule, sizeof(rule));
	int deny = !strcmp(d->kv[WK_VERDICT], "deny");
	int has_p = strcmp(d->kv[WK_PROFILE], "-") != 0;
	int e = scene_put(sc, x, y, deny ? "deny" : "allow", A_BOLD,
	                  on ? FG_DEFAULT : deny ? FG_RED : FG_GREEN);
	int pw = has_p ? scene_width(MID) +
	                     ws_profile(NULL, 0, 0, d->kv[WK_PROFILE], 0, 0)
	               : 0;
	int left = x + room - (x + 8) - pw;
	size_t fit = text_fit(rule, strlen(rule), left < 1 ? 1 : left);
	rule[fit] = '\0';
	e = scene_put(sc, x + 8, y, rule, on ? A_BOLD : 0, FG_DEFAULT);
	if (has_p) {
		e = scene_put(sc, e, y, MID, A_DIM, FG_DEFAULT);
		e = ws_profile(sc, e, y, d->kv[WK_PROFILE], on ? A_BOLD : 0,
		               on ? FG_DEFAULT : FG_MAGENTA);
	}
	return e;
}

static struct layer *ws_panel(struct scene *sc, int id, struct box b,
                              const char *title, int focus) {
	struct layer *l = scene_panel(sc, id, b, focus);
	scene_tabs(sc, l, b.x + 2, b.y + 1, &title, 1, 0, 0);
	return l;
}

static void ws_form(struct scene *sc, const struct app *a, struct box b,
                    const char *title) {
	const struct rdraft *d = &a->wall.d;
	ws_panel(sc, LAYER_WALL_PANEL, b, title, 1);
	int tx = b.x + 3 + scene_width(title);
	tx = scene_put(sc, tx, b.y + 1, d->dir, A_DIM, FG_DEFAULT);
	if (icewall_dirty(d) && !d->is_new)
		scene_put(sc, tx + 1, b.y + 1, "changed", 0, FG_YELLOW);
	struct layer *l = scene_layer(sc, LAYER_WALL_EDIT, 0, 0, 0);
	int in = b.x + 2, iw = b.w - 4, bottom = b.y + b.h - 1;
	scene_pill(sc, l, (struct box){in, b.y + 3, iw, 1}, "background",
	           "border", 1);
	ws_draft(sc, d, in + 2, b.y + 3, iw - 4, 0);
	int top = b.y + 6, xv = in + 1 + 9 + 3, right = b.x + b.w - 3;
	int last = top, found = 0;
	for (int k = 0; k < WALL_KEYS; k++) {
		int y = top + 2 * k;
		if (y >= bottom)
			break;
		last = y;
		int on = k == d->row;
		scene_zone_add(sc, (struct box){b.x, y, b.w, 1}, ZONE_NODE, k);
		if (on)
			scene_box(sc, l, (struct box){in, y, iw, 1}, BOX_FOCUS);
		scene_put(sc, in + 1, y, icewall_keys[k], on ? A_BOLD : A_DIM,
		          FG_DEFAULT);
		int end = icewall_typed(k) ? ws_field(sc, l, d, k, xv, y, right)
		                           : ws_chips(sc, l, a, k, xv, y, right);
		if (d->err_key[0] && !strcmp(d->err_key, icewall_keys[k])) {
			scene_put(sc, end + 2, y, d->err, 0, FG_RED);
			found = 1;
		}
	}
	if (d->err[0] && !found)
		scene_put(sc, 1, sc->h - 2, d->err, 0, FG_RED);
	int by = bottom - 1;
	if (by < last + 2)
		return;
	const struct button bt[] = {
	    {"Esc", "cancel", KEY_ESC, 0, BOX_PLAIN, ZONE_NONE, 0},
	    {"Ctrl+S", "save", 's', MOD_CTRL, BOX_ON, ZONE_NONE, 0}};
	int bw = scene_button_width(&bt[0]) + 2 + scene_button_width(&bt[1]);
	struct layer *bl = scene_layer(sc, LAYER_WALL_BUTTONS, 0, 0, by);
	scene_buttons(sc, bl, right - bw, by, right, bt, 2);
}

static void ws_about(struct scene *sc, const struct rdraft *d, struct box b) {
	int k = d->row < 0 || d->row >= WALL_KEYS ? 0 : d->row;
	ws_panel(sc, LAYER_WALL_HELP, b, icewall_keys[k], 0);
	for (int i = 0; i < 3 && ws_help[k][i]; i++) {
		int y = b.y + 3 + i;
		if (y >= b.y + b.h - 1)
			break;
		char t[128];
		snprintf(t, sizeof(t), "%s", ws_help[k][i]);
		t[text_fit(t, strlen(t), b.w - 6)] = '\0';
		scene_put(sc, b.x + 3, y, t, i ? A_DIM : 0, FG_DEFAULT);
	}
}

static void ws_where(struct scene *sc, const struct app *a, struct box b) {
	static int rows[WALL_ROWS];
	const struct rdraft *d = &a->wall.d;
	int col = strcmp(d->dir, "out") ? WALL_IN : WALL_OUT;
	struct layer *l =
	    ws_panel(sc, LAYER_WALL_SIDE, b, col == WALL_IN ? "In" : "Out", 0);
	scene_put(sc, b.x + 5 + (col == WALL_IN ? 2 : 3), b.y + 1,
	          "where it goes", A_DIM, FG_DEFAULT);
	int n = icewall_rows(a, col, rows, WALL_ROWS), at = -1;
	for (int i = 0; i < n; i++) {
		const struct m_rule *r = &a->m.w.r[rows[i]];
		if (r->kind == RK_ADDED && (d->is_new || !strcmp(r->id, d->id)))
			at = d->is_new ? i + 1 : i;
	}
	if (at < 0 && d->is_new) {
		at = n;
		for (int i = 0; i < n; i++)
			if (a->m.w.r[rows[i]].kind == RK_DEFAULT) {
				at = i;
				break;
			}
	}
	int total = n + (d->is_new ? 1 : 0), top = b.y + 3, vis = b.h - 4;
	int off = profscene_offset(at, total, vis);
	int in = b.x + 2, iw = b.w - 4;
	for (int j = off; j < total && j - off < vis; j++) {
		int y = top + j - off;
		if (j == at) {
			scene_bar(sc, l, (struct box){in, y, iw, 1}, 1);
			const char *tag = d->is_new ? "new" : "editing";
			ws_draft(sc, d, in + 1, y, iw - 3 - scene_width(tag), 1);
			scene_put(sc, in + iw - 1 - scene_width(tag), y, tag, 0,
			          FG_DEFAULT);
			continue;
		}
		ws_row(sc, &a->m.w.r[rows[d->is_new && j > at ? j - 1 : j]], in + 1,
		       y, iw - 2, 0);
	}
}

static void ws_editor(struct scene *sc, const struct app *a) {
	const struct rdraft *d = &a->wall.d;
	char t[RULE_WORD + 16];
	if (d->is_new)
		snprintf(t, sizeof(t), "New rule");
	else
		snprintf(t, sizeof(t), "Rule %s", d->id);
	int wide = sc->w >= SCENE_WIDE, y0 = SCENE_SUB, end = sc->h - 2;
	int fw = wide ? (sc->w * 3 / 5 < 100 ? sc->w * 3 / 5 : 100) : sc->w - 2;
	struct box fb = {1, y0, fw, WALLSCENE_FORM};
	if (fb.y + fb.h > end)
		fb.h = end - fb.y;
	struct box hb = {1, fb.y + fb.h, fw, end - fb.y - fb.h};
	if (wide)
		ws_where(sc, a, (struct box){1 + fw, y0, sc->w - 2 - fw, end - y0});
	if (hb.h >= 5)
		ws_about(sc, d, hb);
	ws_form(sc, a, fb, t);
}

static const char *ws_footer(const struct app *a, char *buf, size_t size) {
	const struct wallview *v = &a->wall;
	const struct rdraft *d = &v->d;
	if (d->on && d->mode == WM_TEXT)
		return "Enter set" MID "Ctrl+S save" MID "Esc cancel";
	if (d->on && icewall_typed(d->row))
		return "j k move" MID "Enter write" MID "Delete any" MID
		       "Ctrl+S save" MID "Esc back";
	if (d->on)
		return "j k move" MID "h l choose" MID "Ctrl+S save" MID "Esc back";
	if (v->order)
		return "Enter apply" MID "Esc cancel";
	static int rows[WALL_ROWS];
	int n = icewall_rows(a, v->col, rows, WALL_ROWS);
	int cur = icewall_cursor(a, v->col, rows, n);
	const struct m_rule *x = cur >= 0 ? &a->m.w.r[rows[cur]] : NULL;
	const char *keys = "n new";
	if (x && x->kind == RK_ADDED)
		keys = "Enter edit" MID "n new" MID "x delete" MID "m place" MID
		       "J K down up";
	else if (x && x->kind == RK_ONION && (x->closed || x->closable))
		keys = x->closed ? "Space open" MID "n new" : "Space close" MID "n new";
	else if (x && x->kind == RK_DEFAULT)
		keys = strcmp(x->verdict, "allow") ? "Space allow" MID "n new"
		                                   : "Space deny" MID "n new";
	snprintf(buf, size, "%s" MID "h l column" MID "Esc menu" MID "q quit",
	         keys);
	return buf;
}

void wallscene_build(struct scene *sc, const struct app *a) {
	const struct wallview *v = &a->wall;
	char foot[256];
	if (v->d.on)
		ws_editor(sc, a);
	else
		ws_lists(sc, a);
	if (v->order) {
		int x = scene_put(sc, 1, sc->h - 2, "place among the added ", A_DIM,
		                  FG_DEFAULT);
		scene_put(sc, x, sc->h - 2, v->text, 0, FG_DEFAULT);
	} else if (v->msg[0]) {
		scene_put(sc, 1, sc->h - 2, v->msg, 0,
		          v->msg_err ? FG_RED : FG_DEFAULT);
	}
	scene_put(sc, 1, sc->h - 1, ws_footer(a, foot, sizeof(foot)), A_DIM,
	          FG_DEFAULT);
}
