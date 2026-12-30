#include "profscene.h"

#include <stdio.h>
#include <string.h>

#include "profiles.h"

#define DOT "\xe2\x97\x8f"
#define MID " \xc2\xb7 "

static const char *ps_net_name(const struct model *m, const char *bssid) {
	for (int i = 0; i < m->nnet; i++)
		if (!strcmp(m->nets[i].bssid, bssid) && strcmp(m->nets[i].ssid, "-"))
			return m->nets[i].ssid;
	return NULL;
}

void profscene_value(const struct app *a, const char *key, const char *value,
                     char *out, size_t size) {
	if (strcmp(key, "fingerprint") || !strcmp(value, "-")) {
		netmap_name(value, out, size);
		return;
	}
	char list[MODEL_VALUE], name[MODEL_SSID];
	size_t n = 0;
	netmap_name(value, list, sizeof(list));
	out[0] = '\0';
	for (char *save = NULL, *b = strtok_r(list, ",", &save); b && n < size;
	     b = strtok_r(NULL, ",", &save)) {
		const char *ssid = ps_net_name(&a->m, b);
		if (ssid)
			netmap_name(ssid, name, sizeof(name));
		n += (size_t)snprintf(out + n, size - n, "%s%s", n ? ", " : "",
		                      ssid ? name : b);
	}
}

int profscene_offset(int cur, int count, int avail) {
	if (count <= avail || cur < 0)
		return 0;
	int y = cur - avail / 2;
	if (y < 0)
		y = 0;
	if (y > count - avail)
		y = count - avail;
	return y;
}

void profscene_cursor(struct scene *sc, int y, int x, int w) {
	struct layer *l = scene_layer(sc, LAYER_PROF_CUR, 0, x, y);
	scene_box(sc, l, (struct box){x + 1, y, w - 1, 1}, BOX_FOCUS);
}

static void ps_cut(struct scene *sc, int x, int y, const char *s, int room,
                   int attr) {
	char t[MODEL_VALUE];
	snprintf(t, sizeof(t), "%s", s);
	if (room < 2)
		return;
	if (scene_width(t) <= room) {
		scene_put(sc, x, y, t, attr, FG_DEFAULT);
		return;
	}
	t[text_fit(t, strlen(t), room - 1)] = '\0';
	x = scene_put(sc, x, y, t, attr, FG_DEFAULT);
	scene_put(sc, x, y, "\xe2\x80\xa6", A_DIM, FG_DEFAULT);
}

int profscene_split(const char *name, char *num, size_t nsize, char *text,
                    size_t tsize) {
	size_t d = strspn(name, "0123456789");
	int numbered = d > 0 && name[d] == '-' && name[d + 1];
	snprintf(num, nsize, "%.*s", numbered ? (int)d : 0, name);
	snprintf(text, tsize, "%s", numbered ? name + d + 1 : name);
	return numbered;
}

void profscene_box(struct scene *sc, struct box b) {
	char blank[256];
	int n = b.w < (int)sizeof(blank) - 1 ? b.w : (int)sizeof(blank) - 1;
	memset(blank, ' ', (size_t)n);
	blank[n] = '\0';
	for (int r = 0; r < b.h; r++)
		scene_put(sc, b.x, b.y + r, blank, 0, FG_DEFAULT);
	struct layer *l = scene_layer(sc, LAYER_PROF_BOX, 0, b.x, b.y);
	scene_rect(sc, l, 25, 25, b.w * 100 - 50, b.h * 100 - 50,
	           2 * SCENE_RADIUS, "surface", "focus", 2);
	scene_zone_add(sc, b, ZONE_NONE, 0);
}

struct box profscene_place(const struct scene *sc, int x, int y, int w, int h,
                           int top, int bottom) {
	if (x + w > sc->w - 1)
		x = sc->w - 1 - w;
	if (y + h > bottom)
		y = bottom - h;
	return (struct box){x < 1 ? 1 : x, y < top ? top : y, w, h};
}

void profscene_list_box(struct scene *sc, char (*opts)[MODEL_VALUE],
                        char (*notes)[MODEL_VALUE], int n, int choice, int x,
                        int y, int top, int bottom, int ref0, int minw) {
	int w = 0, nw = 0;
	char shown[MODEL_VALUE];
	for (int i = 0; i < n; i++) {
		netmap_name(opts[i], shown, sizeof(shown));
		int lw = scene_width(shown);
		if (lw > w)
			w = lw;
		if (notes && scene_width(notes[i]) > nw)
			nw = scene_width(notes[i]);
	}
	int vis = n < bottom - top - 2 ? n : bottom - top - 2;
	if (vis < 1)
		return;
	int bw = w + 8 + (nw ? nw + 2 : 0);
	if (bw < minw)
		bw = minw;
	if (bw > sc->w - 2)
		bw = sc->w - 2;
	int off = profscene_offset(choice, n, vis);
	struct box b = profscene_place(sc, x, y - 1, bw, vis + 2, top, bottom);
	profscene_box(sc, b);
	for (int k = 0; k < vis; k++) {
		int i = off + k, ry = b.y + 1 + k, nx = b.x + 4 + w + 2;
		netmap_name(opts[i], shown, sizeof(shown));
		scene_put(sc, b.x + 2, ry, i == choice ? ">" : " ", A_BOLD,
		          FG_DEFAULT);
		scene_put(sc, b.x + 4, ry, shown, i == choice ? A_BOLD : 0,
		          FG_DEFAULT);
		if (notes && notes[i][0])
			ps_cut(sc, nx, ry, notes[i], b.x + b.w - 3 - nx, A_DIM);
		scene_zone_add(sc, (struct box){b.x + 1, ry, b.w - 2, 1}, ZONE_OPTION,
		               ref0 + i);
	}
	if (off > 0)
		scene_put(sc, b.x + b.w - 3, b.y + 1, "\xe2\x86\x91", A_DIM,
		          FG_DEFAULT);
	if (off + vis < n)
		scene_put(sc, b.x + b.w - 3, b.y + vis, "\xe2\x86\x93", A_DIM,
		          FG_DEFAULT);
}

static int ps_col(int x, int w) { return x + w + 2; }

static void ps_error(struct scene *sc, int x, int y, const char *key,
                     const char *error, int room) {
	char e[MODEL_ERROR + MODEL_NAME + 8];
	int keyed = strcmp(key, "-") && key[0];
	snprintf(e, sizeof(e), "%s%s%s", keyed ? key : "", keyed ? ": " : "",
	         error);
	if (room > 0)
		e[text_fit(e, strlen(e), room)] = '\0';
	scene_put(sc, x, y, e, 0, FG_RED);
}

struct ps_cols {
	int st, num, name, iface, net, tor, mac, numw, namew, right;
};

static struct ps_cols ps_columns(const struct app *a, int x, int right) {
	struct ps_cols c = {0};
	char num[MODEL_NAME], text[MODEL_NAME];
	c.numw = 3;
	c.namew = 10;
	for (int i = 0; i < a->m.nprof; i++) {
		profscene_split(a->m.profs[i].name, num, sizeof(num), text,
		                sizeof(text));
		if (scene_width(text) > c.namew)
			c.namew = scene_width(text);
		if (scene_width(num) > c.numw)
			c.numw = scene_width(num);
	}
	c.right = right;
	c.st = x;
	c.num = x + 2;
	c.name = c.num + c.numw + 1;
	c.iface = ps_col(c.name, c.namew);
	c.net = ps_col(c.iface, 9);
	c.tor = ps_col(c.net, 20);
	c.mac = ps_col(c.tor, 4);
	if (c.mac + 7 > right)
		c.mac = 0;
	if (c.tor + 4 > right)
		c.tor = 0;
	if (c.net + 8 > right)
		c.net = 0;
	return c;
}

static void ps_heads(struct scene *sc, const struct ps_cols *c, int y) {
	scene_put(sc, c->name, y, "profile", A_DIM, FG_DEFAULT);
	scene_put(sc, c->iface, y, "interface", A_DIM, FG_DEFAULT);
	if (c->net)
		scene_put(sc, c->net, y, "network", A_DIM, FG_DEFAULT);
	if (c->tor)
		scene_put(sc, c->tor, y, "tor", A_DIM, FG_DEFAULT);
	if (c->mac)
		scene_put(sc, c->mac, y, "mac", A_DIM, FG_DEFAULT);
}

static void ps_fit_put(struct scene *sc, int x, int y, int next,
                       const char *s, int attr, int fg) {
	char t[MODEL_VALUE];
	netmap_name(s, t, sizeof(t));
	if (next > x)
		t[text_fit(t, strlen(t), next - x - 1)] = '\0';
	scene_put(sc, x, y, t, attr, fg);
}

static void ps_mac_text(const char *mac, const char *device, const char *vendor,
                        char *out, size_t size) {
	char as[MODEL_VALUE / 2];
	netmap_mac_as(device, vendor, as, sizeof(as));
	snprintf(out, size, "%.*s%s%s%s", MODEL_NAME, mac, as[0] ? " (" : "", as,
	         as[0] ? ")" : "");
}

static void ps_row(struct scene *sc, const struct app *a, const struct prow *r,
                   const struct ps_cols *c, int y, int on) {
	int bold = on ? A_BOLD : 0;
	int tend = c->net ? c->net : c->right, nend = c->tor ? c->tor : c->right;
	int mend = c->right;
	if (r->kind == PR_BASE) {
		const struct m_detail *b = &a->m.bases[r->ref];
		scene_put(sc, c->name, y, b->name, bold, FG_DEFAULT);
		scene_put(sc, c->right - 4, y, "root", on ? 0 : A_DIM,
		          on ? FG_DEFAULT : FG_YELLOW);
		if (b->invalid) {
			scene_put(sc, c->st, y, "!", A_BOLD, on ? FG_DEFAULT : FG_RED);
			ps_error(sc, c->iface, y, b->errkey, b->error,
			         c->right - 6 - c->iface);
			return;
		}
		if (c->tor)
			scene_put(sc, c->tor, y, model_kv(b, "tor"), bold, FG_DEFAULT);
		if (c->mac) {
			char m[MODEL_VALUE];
			ps_mac_text(model_kv(b, "mac"), model_kv(b, "mac-device"),
			            model_kv(b, "mac-vendor"), m, sizeof(m));
			ps_fit_put(sc, c->mac, y, c->right - 5, m, bold, FG_DEFAULT);
		}
		return;
	}
	const struct m_prof *p = &a->m.profs[r->ref];
	char num[MODEL_NAME], text[MODEL_NAME];
	if (p->invalid)
		scene_put(sc, c->st, y, "!", A_BOLD, on ? FG_DEFAULT : FG_RED);
	else if (profiles_active(&a->m, p->name) >= 0)
		scene_put(sc, c->st, y, DOT, 0, on ? FG_DEFAULT : FG_GREEN);
	profscene_split(p->name, num, sizeof(num), text, sizeof(text));
	scene_put(sc, c->num + c->numw - scene_width(num), y, num, on ? 0 : A_DIM,
	          FG_DEFAULT);
	scene_put(sc, c->name, y, text, bold, FG_DEFAULT);
	if (p->invalid) {
		ps_error(sc, c->iface, y, p->errkey, p->error, c->right - c->iface);
		return;
	}
	ps_fit_put(sc, c->iface, y, tend, p->iface, bold, FG_DEFAULT);
	if (c->net)
		ps_fit_put(sc, c->net, y, nend, p->ssid, bold, FG_DEFAULT);
	if (c->tor)
		scene_put(sc, c->tor, y, p->tor, bold,
		          !on && !strcmp(p->tor, "on") ? FG_MAGENTA : FG_DEFAULT);
	if (c->mac) {
		char m[MODEL_VALUE];
		ps_mac_text(p->mac, p->mac_device, p->mac_vendor, m, sizeof(m));
		ps_fit_put(sc, c->mac, y, mend, m, bold, FG_DEFAULT);
	}
}

struct ps_g {
	int st, num, name, iface, net, tags, numw, right;
};

static int ps_iface_text(const char *enc, char *out, size_t size) {
	netmap_name(enc, out, size);
	if (!strcmp(out, "*"))
		snprintf(out, size, "any");
	return scene_width(out);
}

static struct ps_g ps_gcols(const struct app *a, int x, int right) {
	struct ps_g c = {0};
	char num[MODEL_NAME], text[MODEL_NAME], v[MODEL_VALUE];
	int namew = 8, ifw = 4, netw = 8;
	c.numw = 3;
	for (int i = 0; i < a->m.nprof; i++) {
		const struct m_prof *p = &a->m.profs[i];
		profscene_split(p->name, num, sizeof(num), text, sizeof(text));
		if (scene_width(text) > namew)
			namew = scene_width(text);
		if (scene_width(num) > c.numw)
			c.numw = scene_width(num);
		if (ps_iface_text(p->iface, v, sizeof(v)) > ifw)
			ifw = scene_width(v);
		netmap_name(p->ssid, v, sizeof(v));
		if (scene_width(v) > netw)
			netw = scene_width(v);
	}
	for (int i = 0; i < a->m.nbase; i++)
		if (scene_width(a->m.bases[i].name) > namew)
			namew = scene_width(a->m.bases[i].name);
	if (netw > 24)
		netw = 24;
	c.right = right;
	c.st = x;
	c.num = x + PROFSCENE_STATE + 3;
	c.name = c.num + c.numw + 1;
	c.iface = c.name + namew + 3;
	c.net = c.iface + ifw + 3;
	c.tags = c.net + netw + 2;
	if (c.tags + 12 > right) {
		c.tags = c.net;
		c.net = 0;
	}
	return c;
}

static void ps_state(struct scene *sc, struct layer *l, int x, int y,
                     const char *s, const char *fill, const char *line,
                     int fg) {
	struct box b = {x, y, PROFSCENE_STATE, 1};
	scene_pill(sc, l, b, fill, line, line ? 1 : 0);
	scene_put(sc, x + (PROFSCENE_STATE - scene_width(s)) / 2, y, s,
	          fill ? A_BOLD : 0, fg);
}

static void ps_tags(struct pen *pn, const char *tor, const char *mac,
                    const char *device, const char *vendor, const char *autoc) {
	if (!strcmp(tor, "on"))
		scene_pen_chip(pn, "", "tor", "color5", NULL, A_BOLD, FG_INK);
	if (!strcmp(mac, "random") || !strcmp(mac, "stable")) {
		char as[MODEL_VALUE];
		scene_pen_chip(pn, "", mac, NULL, "border", 0, FG_SKY);
		netmap_mac_as(device, vendor, as, sizeof(as));
		int x0 = pn->x;
		if (as[0])
			scene_pen_text(pn, as, 0, FG_SKY);
		if (pn->x > x0)
			pn->x++;
	}
	if (!strcmp(autoc, "no"))
		scene_pen_text(pn, "manual", A_DIM, FG_DEFAULT);
}

static void ps_grow(struct scene *sc, struct layer *l, const struct app *a,
                    const struct prow *r, const struct ps_g *c, int y,
                    int on) {
	int bold = on ? A_BOLD : 0;
	char v[MODEL_VALUE];
	if (r->kind == PR_BASE) {
		const struct m_detail *b = &a->m.bases[r->ref];
		ps_state(sc, l, c->st, y, "root", NULL, "warn", FG_YELLOW);
		scene_put(sc, c->name, y, b->name, bold, FG_DEFAULT);
		if (b->invalid) {
			ps_error(sc, c->iface, y, b->errkey, b->error,
			         c->right - c->iface);
			return;
		}
		struct pen pn = {sc, l, c->tags, y, c->right, 0};
		ps_tags(&pn, model_kv(b, "tor"), model_kv(b, "mac"),
		        model_kv(b, "mac-device"), model_kv(b, "mac-vendor"), "-");
		if (!strcmp(model_kv(b, "wifi"), "no"))
			scene_pen_text(&pn, "no wifi", A_DIM, FG_DEFAULT);
		return;
	}
	const struct m_prof *p = &a->m.profs[r->ref];
	char num[MODEL_NAME], text[MODEL_NAME];
	if (p->invalid)
		ps_state(sc, l, c->st, y, "broken", "alert", NULL, FG_INK);
	else if (profiles_active(&a->m, p->name) >= 0)
		ps_state(sc, l, c->st, y, "connected", "accent", NULL, FG_INK);
	profscene_split(p->name, num, sizeof(num), text, sizeof(text));
	scene_put(sc, c->num + c->numw - scene_width(num), y, num, A_DIM,
	          FG_DEFAULT);
	scene_put(sc, c->name, y, text, bold, FG_DEFAULT);
	if (p->invalid) {
		ps_error(sc, c->iface, y, p->errkey, p->error, c->right - c->iface);
		return;
	}
	struct pen pn = {sc, l, c->iface, y, c->net ? c->net - 1 : c->right, 0};
	ps_iface_text(p->iface, v, sizeof(v));
	scene_pen_chip(&pn, "", v, NULL, "border", 0, FG_DEFAULT);
	if (c->net && strcmp(p->ssid, "-")) {
		netmap_name(p->ssid, v, sizeof(v));
		v[text_fit(v, strlen(v), c->tags - c->net - 2)] = '\0';
		scene_put(sc, c->net, y, v, bold, FG_DEFAULT);
	}
	struct pen tp = {sc, l, c->tags, y, c->right, 0};
	ps_tags(&tp, p->tor, p->mac, p->mac_device, p->mac_vendor, p->autoconnect);
}

static int ps_spaced(int n, int room) { return n > 0 && 2 * n - 1 <= room; }

static int ps_actions(const struct prow *r, struct button *bt) {
	int n = 0;
	if (r) {
		bt[n++] = (struct button){"Enter", "edit", KEY_ENTER, 0, BOX_PLAIN,
		                          ZONE_NONE, 0};
	}
	if (r && r->kind == PR_PROFILE) {
		bt[n++] = (struct button){"r", "rename", 'r', 0, BOX_PLAIN,
		                          ZONE_NONE, 0};
		bt[n++] = (struct button){"m", "number", 'm', 0, BOX_PLAIN,
		                          ZONE_NONE, 0};
		bt[n++] = (struct button){"x", "delete", 'x', 0, BOX_PLAIN,
		                          ZONE_NONE, 0};
	}
	bt[n++] = (struct button){"n", "new", 'n', 0, BOX_PLAIN, ZONE_NONE, 0};
	return n;
}

static void ps_detail(struct scene *sc, const struct app *a,
                      const struct prow *r, struct box b) {
	char title[MODEL_NAME + 16], line[MODEL_VALUE * 3], num[MODEL_NAME];
	int fg = FG_DEFAULT;
	const char *state = NULL;
	snprintf(title, sizeof(title), "Profile");
	line[0] = '\0';
	if (r && r->kind == PR_BASE) {
		const struct m_detail *x = &a->m.bases[r->ref];
		snprintf(title, sizeof(title), "Interface %s", x->name);
		state = "root";
		fg = FG_YELLOW;
		if (x->invalid)
			snprintf(line, sizeof(line), "%s", x->error);
		else
			snprintf(line, sizeof(line),
			         "what every profile of %s takes, written by root",
			         x->name);
	} else if (r) {
		const struct m_prof *p = &a->m.profs[r->ref];
		char text[MODEL_NAME], ssid[MODEL_SSID];
		profscene_split(p->name, num, sizeof(num), text, sizeof(text));
		snprintf(title, sizeof(title), "%s", text);
		netmap_name(p->ssid, ssid, sizeof(ssid));
		if (p->invalid) {
			state = "broken";
			fg = FG_RED;
			snprintf(line, sizeof(line), "%s", p->error);
		} else {
			int on = profiles_active(&a->m, p->name) >= 0;
			char mac[MODEL_VALUE];
			state = on ? "connected" : NULL;
			fg = on ? FG_GREEN : FG_DEFAULT;
			ps_mac_text(p->mac, p->mac_device, p->mac_vendor, mac, sizeof(mac));
			snprintf(line, sizeof(line),
			         "%s%s%s" MID "autoconnect %s" MID "tor %s" MID "mac %s",
			         p->iface, strcmp(p->ssid, "-") ? MID : "",
			         strcmp(p->ssid, "-") ? ssid : "", p->autoconnect, p->tor,
			         mac);
		}
	}
	struct layer *l = scene_panel(sc, LAYER_PROF_DETAIL, b, 0);
	const char *t = title;
	int x = scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
	if (state)
		x = scene_put(sc, x + 2, b.y + 1, state, 0, fg);
	line[text_fit(line, strlen(line), b.w - 6)] = '\0';
	scene_put(sc, b.x + 3, b.y + 3, line, 0,
	          r && fg == FG_RED ? FG_RED : FG_DEFAULT);
	if (a->prof.field != PF_NONE)
		return;
	struct button bt[6];
	int nb = ps_actions(r, bt), bw = 0;
	for (int i = 0; i < nb; i++)
		bw += scene_button_width(&bt[i]) + (i ? 2 : 0);
	int bx = b.x + b.w - 3 - bw;
	if (bx < x + 2)
		return;
	struct layer *bl = scene_layer(sc, LAYER_PROF_ACTS, 0, 0, b.y + 1);
	scene_buttons(sc, bl, bx, b.y + 1, b.x + b.w - 3, bt, nb);
}

static int ps_kv(struct scene *sc, struct box b, int y, const char *key,
                 const char *value, int fg) {
	char v[MODEL_VALUE];
	if (y >= b.y + b.h - 1 || !strcmp(value, "-"))
		return y;
	netmap_name(value, v, sizeof(v));
	int x = b.x + 3 + 14;
	v[text_fit(v, strlen(v), b.x + b.w - 3 - x)] = '\0';
	scene_put(sc, b.x + 3, y, key, A_DIM, FG_DEFAULT);
	scene_put(sc, x, y, v, 0, fg);
	return y + 1;
}

static int ps_mark(const char *key, const char *v) {
	if (!strcmp(key, "tor") && !strcmp(v, "on"))
		return FG_MAGENTA;
	if (!strcmp(key, "mac") && (!strcmp(v, "random") || !strcmp(v, "stable")))
		return FG_SKY;
	return FG_DEFAULT;
}

static void ps_side(struct scene *sc, const struct app *a,
                    const struct prow *r, struct box b) {
	struct layer *l = scene_panel(sc, LAYER_PROF_DETAIL, b, 0);
	char title[MODEL_NAME + 16], num[MODEL_NAME], text[MODEL_NAME];
	const char *t = title;
	int y = b.y + 3;
	if (!r) {
		snprintf(title, sizeof(title), "Profile");
		scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
		scene_put(sc, b.x + 3, y, "no profiles yet", A_DIM, FG_DEFAULT);
	} else if (r->kind == PR_BASE) {
		const struct m_detail *x = &a->m.bases[r->ref];
		snprintf(title, sizeof(title), "Interface %s", x->name);
		int e = scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
		scene_put(sc, e + 2, b.y + 1, "root", 0, FG_YELLOW);
		scene_put(sc, b.x + 3, y, "what every profile on it takes", A_DIM,
		          FG_DEFAULT);
		y += 2;
		if (x->invalid)
			ps_error(sc, b.x + 3, y, x->errkey, x->error, b.w - 6);
		for (int i = 0; !x->invalid && i < x->n; i++)
			y = ps_kv(sc, b, y, x->kv[i].key, x->kv[i].value,
			          ps_mark(x->kv[i].key, x->kv[i].value));
	} else {
		const struct m_prof *p = &a->m.profs[r->ref];
		int on = profiles_active(&a->m, p->name);
		profscene_split(p->name, num, sizeof(num), text, sizeof(text));
		snprintf(title, sizeof(title), "%s", text);
		int e = scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
		if (num[0])
			e = scene_put(sc, e + 2, b.y + 1, num, A_DIM, FG_DEFAULT);
		if (p->invalid || on >= 0)
			scene_put(sc, e + 2, b.y + 1, p->invalid ? "broken" : "connected",
			          0, p->invalid ? FG_RED : FG_GREEN);
		if (p->invalid) {
			ps_error(sc, b.x + 3, y, p->errkey, p->error, b.w - 6);
			scene_put(sc, b.x + 3, y + 1, "it can only be fixed in its file",
			          A_DIM, FG_DEFAULT);
		} else {
			y = ps_kv(sc, b, y, "interface", p->iface, FG_DEFAULT);
			y = ps_kv(sc, b, y, "network", p->ssid, FG_DEFAULT);
			y = ps_kv(sc, b, y, "security", p->security, FG_DEFAULT);
			y = ps_kv(sc, b, y, "autoconnect", p->autoconnect, FG_DEFAULT);
			y = ps_kv(sc, b, y, "trusted", p->trusted, FG_DEFAULT);
			y = ps_kv(sc, b, y, "tor", p->tor, ps_mark("tor", p->tor));
			char mac[MODEL_VALUE];
			ps_mac_text(p->mac, p->mac_device, p->mac_vendor, mac, sizeof(mac));
			y = ps_kv(sc, b, y, "mac", mac, ps_mark("mac", p->mac));
		}
		if (!p->invalid && on >= 0 && y + 3 < b.y + b.h - 3) {
			const struct m_iface *f = &a->m.ifs[on];
			y++;
			scene_put(sc, b.x + 3, y++, "now", A_BOLD, FG_DEFAULT);
			y = ps_kv(sc, b, y, "address", f->address, FG_DEFAULT);
			y = ps_kv(sc, b, y, "gateway", f->gateway, FG_DEFAULT);
			y = ps_kv(sc, b, y, "dns", f->dns, FG_DEFAULT);
			char mac[MODEL_VALUE];
			ps_mac_text(f->mac, f->mac_device, f->mac_vendor, mac, sizeof(mac));
			y = ps_kv(sc, b, y, "mac", mac, FG_DEFAULT);
			y = ps_kv(sc, b, y, "tor", f->tor, ps_mark("tor", f->tor));
		}
	}
	if (a->prof.field != PF_NONE)
		return;
	struct button bt[6];
	int nb = ps_actions(r, bt), rows = 1, cx = 0;
	for (int i = 0; i < nb; i++) {
		int w = scene_button_width(&bt[i]);
		if (cx && cx + w > b.w - 6) {
			rows++;
			cx = 0;
		}
		cx += w + 2;
	}
	int by = b.y + b.h - 2 - 2 * (rows - 1);
	if (by <= y)
		return;
	struct layer *bl = scene_layer(sc, LAYER_PROF_ACTS, 0, 0, by);
	scene_buttons(sc, bl, b.x + 3, by, b.x + b.w - 3, bt, nb);
}

static void ps_list(struct scene *sc, const struct app *a) {
	static const char *const tp = "Profiles", *const tb = "Interfaces";
	const struct profview *v = &a->prof;
	struct prow rows[PROF_ROWS];
	int n = profiles_list(a, rows, PROF_ROWS);
	int cur = profiles_cursor(a, rows, n);
	int np = a->m.nprof, nb = n - np, y0 = SCENE_SUB, end = sc->h - 2;
	int H = end - y0, gp = 2 * (np ? np : 1) + 3, gb = nb ? 2 * nb + 3 : 0;
	int side = sc->w >= SCENE_WIDE ? sc->w * 2 / 5 : 0;
	if (side > 60)
		side = 60;
	int graphic = 1, detail = side ? 0 : 5, bh = gb;
	if (gp + gb + detail > H)
		detail = 0;
	if (gp + gb > H) {
		int need = (np > 3 ? np : 3) + 5;
		graphic = 0;
		detail = side ? 0 : 5;
		bh = nb ? nb + 4 : 0;
		if (need + bh + detail > H)
			detail = 0;
		if (need + bh + detail > H)
			bh = 0;
	}
	int avail = end - y0 - detail;
	struct box pb = {1, y0, sc->w - 2 - side, avail - bh};
	struct box bb = {1, y0 + pb.h, sc->w - 2 - side, bh};
	int on_base = cur >= np;
	struct layer *pl = scene_panel(sc, LAYER_PROF_LIST, pb, !bh || !on_base);
	scene_tabs(sc, pl, pb.x + 2, pb.y + 1, &tp, 1, 0, 0);
	if (bh) {
		struct layer *bl = scene_panel(sc, LAYER_PROF_BASES, bb, on_base);
		scene_tabs(sc, bl, bb.x + 2, bb.y + 1, &tb, 1, 0, 0);
		scene_put(sc, bb.x + 5 + scene_width(tb), bb.y + 1,
		          "the base of each interface", A_DIM, FG_DEFAULT);
	}
	struct ps_cols c = ps_columns(a, pb.x + 3, pb.x + pb.w - 3);
	struct ps_g g = ps_gcols(a, pb.x + 3, pb.x + pb.w - 3);
	if (!graphic)
		ps_heads(sc, &c, pb.y + 3);
	int top = pb.y + (graphic ? 3 : 4), vis = pb.h - (graphic ? 4 : 5);
	int cy = -1, step = graphic ? 2 : 1;
	if (graphic && !ps_spaced(np, vis))
		vis = (vis + 1) / 2;
	struct layer *cl = scene_layer(sc, LAYER_PROF_CUR, 0, 0, 0);
	if (graphic && cur >= 0) {
		int inb = cur >= np, ry = inb ? bb.y + 3 + 2 * (cur - np) : -1;
		if (!inb) {
			int o = profscene_offset(cur, np, vis);
			ry = top + 2 * (cur - o);
		}
		struct box rb = inb ? bb : pb;
		scene_box(sc, cl, (struct box){rb.x + 2, ry, rb.w - 4, 1},
		          BOX_FOCUS);
	}
	if (!n)
		scene_put(sc, c.name, top, "no profiles", A_DIM, FG_DEFAULT);
	int shown = bh ? np : n, gap = !bh && np && nb;
	int ccur = bh && on_base ? -1 : cur + (cur >= np ? gap : 0);
	int off = profscene_offset(ccur, shown + gap, vis);
	for (int i = 0; i < shown; i++) {
		int y = top + step * (i + (i >= np ? gap : 0) - off);
		if (y < top || y >= top + step * vis)
			continue;
		int on = i == cur;
		if (on) {
			cy = y;
			if (!graphic)
				scene_bar(sc, cl, (struct box){pb.x + 2, y, pb.w - 4, 1}, 1);
		}
		scene_zone_add(sc, (struct box){pb.x, y, pb.w, 1}, ZONE_NODE, i);
		if (graphic)
			ps_grow(sc, cl, a, &rows[i], &g, y, on);
		else
			ps_row(sc, a, &rows[i], &c, y, on);
	}
	for (int i = np; bh && i < n; i++) {
		int y = bb.y + 3 + step * (i - np);
		if (y >= bb.y + bb.h - 1)
			break;
		int on = i == cur;
		if (on) {
			cy = y;
			if (!graphic)
				scene_bar(sc, cl, (struct box){bb.x + 2, y, bb.w - 4, 1}, 1);
		}
		scene_zone_add(sc, (struct box){bb.x, y, bb.w, 1}, ZONE_NODE, i);
		if (graphic)
			ps_grow(sc, cl, a, &rows[i], &g, y, on);
		else
			ps_row(sc, a, &rows[i], &c, y, on);
	}
	if (detail)
		ps_detail(sc, a, cur >= 0 && cur < n ? &rows[cur] : NULL,
		          (struct box){1, end - detail, sc->w - 2, detail});
	if (side)
		ps_side(sc, a, cur >= 0 && cur < n ? &rows[cur] : NULL,
		        (struct box){1 + pb.w, y0, side, end - y0});
	if (v->field == PF_NEW) {
		char opts[MODEL_IFACES][MODEL_VALUE];
		int no = 0;
		for (int i = 0; i < a->m.nif && no < MODEL_IFACES; i++)
			if (strcmp(a->m.ifs[i].name, "lo"))
				snprintf(opts[no++], MODEL_VALUE, "%s", a->m.ifs[i].name);
		scene_put(sc, 1, sc->h - 2, "a new profile on", 0, FG_DEFAULT);
		profscene_list_box(sc, opts, NULL, no, v->choice, 18, sc->h - 3 - no,
		                   y0, end, 0, 0);
	} else if (v->field != PF_NONE && cy >= 0) {
		const char *what = v->field == PF_RENAME ? "name " : "number ";
		struct box b = profscene_place(sc, c.iface - 1, cy - 1,
		                               4 + 7 + PROF_TEXT / 2, 3, y0, end);
		profscene_box(sc, b);
		int x = scene_put(sc, b.x + 2, b.y + 1, what, A_DIM, FG_DEFAULT);
		scene_put(sc, x, b.y + 1, v->text, 0, FG_DEFAULT);
	}
}

static const char *const ps_help[][2] = {
    {"interface", "the interface this profile uses; any: every one"},
    {"ssid", "the name of the wifi network"},
    {"security", "how the network is protected; wpa3 when it has it"},
    {"passphrase", "the key of the network; it never leaves tundra-networkd"},
    {"address", "dhcp, or a fixed address with its prefix"},
    {"gateway", "the router of a fixed address"},
    {"dns", "lease takes them from dhcp; or up to three, comma separated"},
    {"autoconnect", "connects by itself when the network is around"},
    {"trusted", "an alert of level 6 or more makes it untrusted until it ends"},
    {"hidden", "looked for by its name, which says it to everyone around"},
    {"fingerprint", "the bssid that must be around; Enter takes the three "
                    "strongest of the last scan"},
    {"mac", "keep the real one, random each time, or stable per network"},
    {"mac-device", "the kind of device a random or stable address passes for"},
    {"mac-vendor", "the maker whose prefix a random or stable address takes"},
    {"tor", "everything of this connection goes through tor"},
    {"bridge", "the bridge tor uses on this connection"},
    {"metric", "the route with the lowest metric wins"},
    {"wifi", "whether this interface may use wifi"}};

static const char *ps_help_of(const char *key) {
	for (size_t i = 0; i < sizeof(ps_help) / sizeof(*ps_help); i++)
		if (!strcmp(ps_help[i][0], key))
			return ps_help[i][1];
	return NULL;
}

static void ps_value(const struct app *a, const struct erow *r, char *out,
                     size_t size) {
	const struct draft *d = &a->prof.d;
	const char *v = profiles_value(d, r->key);
	if (!strcmp(r->k->free, "secret")) {
		if (d->pass_set && d->show) {
			snprintf(out, size, "%s", d->pass);
		} else if (d->pass_set) {
			size_t k = 0;
			for (int i = 0; i < d->passlen && k + 4 < size; i++, k += 3)
				memcpy(out + k, DOT, 3);
			out[k] = '\0';
		} else {
			snprintf(out, size, "%s",
			         d->pass_drop || !strcmp(v, "-") ? "-" : "set");
		}
		return;
	}
	profscene_value(a, r->key, v, out, size);
}

static int ps_text_row(const struct erow *r) {
	return r->kind == ER_KEY &&
	       (!strcmp(r->k->values, "-") || !strcmp(r->k->free, "secret"));
}

static int ps_field(struct scene *sc, struct layer *l, const struct app *a,
                    const struct erow *r, int row, int x, int y, int right,
                    int *showx) {
	const struct draft *d = &a->prof.d;
	int editing = d->row == row && d->mode == EM_TEXT;
	int secret = !strcmp(r->k->free, "secret");
	int fw = right - x - 2 < 40 ? right - x - 2 : 40;
	if (fw < 8)
		fw = 8;
	scene_pill(sc, l, (struct box){x + 1, y, fw, 1}, "background",
	           editing ? "focus" : "border", editing ? 2 : 1);
	scene_zone_add(sc, (struct box){x, y, fw + 2, 1}, ZONE_NODE, row);
	char text[MODEL_VALUE * 3];
	if (editing) {
		size_t k = 0;
		for (int i = 0; i < d->len && k + 4 < sizeof(text); i++) {
			if (secret && !d->show) {
				memcpy(text + k, DOT, 3);
				k += 3;
			} else {
				text[k++] = d->text[i];
			}
		}
		text[k] = '\0';
	} else {
		ps_value(a, r, text, sizeof(text));
	}
	int room = fw - 2, len = scene_width(text);
	const char *shown = text;
	while (len > room - 1 && *shown) {
		shown += editing && secret && !d->show ? 3 : 1;
		len--;
	}
	int unset = !editing && !strcmp(text, "-");
	int e = scene_put(sc, x + 2, y, unset ? "unset" : shown,
	                  unset ? A_DIM : 0, FG_DEFAULT);
	if (editing)
		scene_put(sc, e, y, "\xe2\x96\x8f", 0, FG_SKY);
	explicit_bzero(text, sizeof(text));
	int end = x + fw + 2;
	if (secret && (d->pass_set || editing)) {
		*showx = end + 1;
		end += 1 + 6;
	}
	return end;
}

static void ps_device(const struct app *a, char *out, size_t size) {
	const char *v = profiles_value(&a->prof.d, "mac-device");
	if (!strcmp(v, "-") || proto_decode(v, out, size) < 0)
		snprintf(out, size, "-");
}

static void ps_vendor_note(const struct app *a, const char *opt,
                           const char *dev, char *out, size_t size) {
	const struct m_vendor *v = model_vendor(&a->m, opt);
	int any = strcmp(dev, "-") != 0;
	size_t k = 0;
	out[0] = '\0';
	if (!strcmp(opt, OPT_PRIVATE))
		snprintf(out, size, "the private address phones use today");
	else if (!strcmp(opt, OPT_UNSET) || !strcmp(opt, "-") ||
	         !strcmp(opt, "any"))
		snprintf(out, size, "a maker %s%s at random", any ? "of " : "",
		         any ? dev : "of the catalogue");
	for (const char *p = v ? v->devices : ""; *p && k + 3 < size; p++) {
		out[k++] = *p;
		if (*p == ',')
			out[k++] = ' ';
		out[k] = '\0';
	}
}

static int ps_select(struct scene *sc, struct layer *l, const struct app *a,
                     const struct erow *r, int row, int x, int y, int right) {
	const struct draft *d = &a->prof.d;
	int open = d->row == row && d->mode == EM_LIST;
	char text[MODEL_VALUE], dev[MODEL_NAME], note[MODEL_VALUE];
	ps_value(a, r, text, sizeof(text));
	int unset = !strcmp(text, "-");
	int fw = scene_width(unset ? OPT_UNSET : text) + 5;
	if (fw < 16)
		fw = 16;
	if (fw > right - x - 2)
		fw = right - x - 2;
	scene_pill(sc, l, (struct box){x + 1, y, fw, 1}, "background",
	           open ? "focus" : "border", open ? 2 : 1);
	scene_zone_add(sc, (struct box){x, y, fw + 2, 1}, ZONE_NODE, row);
	if (scene_width(text) > fw - 4)
		text[text_fit(text, strlen(text), fw - 4)] = '\0';
	scene_put(sc, x + 2, y, unset ? OPT_UNSET : text, unset ? A_DIM : 0,
	          FG_DEFAULT);
	scene_put(sc, x + fw - 1, y, "\xe2\x96\xbe", A_DIM, FG_DEFAULT);
	int end = x + fw + 2;
	if (d->err_key[0] && !strcmp(d->err_key, r->key))
		return end;
	ps_device(a, dev, sizeof(dev));
	ps_vendor_note(a, unset ? "-" : text, dev, note, sizeof(note));
	if (right - end - 2 >= SCENE_CUT)
		ps_cut(sc, end + 2, y, note, right - end - 2, A_DIM);
	return end;
}

static void ps_vendor_list(struct scene *sc, const struct app *a,
                           const struct erow *r, int row, int x, int y,
                           int right) {
	static char opts[PROF_OPTIONS][MODEL_VALUE],
	    notes[PROF_OPTIONS][MODEL_VALUE];
	char dev[MODEL_NAME];
	int n = profiles_options(a, r, opts, PROF_OPTIONS);
	ps_device(a, dev, sizeof(dev));
	for (int i = 0; i < n; i++)
		ps_vendor_note(a, opts[i], dev, notes[i], sizeof(notes[i]));
	int below = sc->h - 2 - (y + 1), above = y - SCENE_SUB, w = right - x + 1;
	if (below >= n + 2 || below >= above)
		profscene_list_box(sc, opts, notes, n, a->prof.d.choice, x, y + 2,
		                   y + 1, sc->h - 2, row * PROF_OPTIONS, w);
	else
		profscene_list_box(sc, opts, notes, n, a->prof.d.choice, x, y,
		                   SCENE_SUB, y, row * PROF_OPTIONS, w);
}

static int ps_chips(struct scene *sc, struct layer *l, const struct app *a,
                    const struct erow *r, int row, int x, int y, int right) {
	static char opts[PROF_OPTIONS][MODEL_VALUE], shown[PROF_OPTIONS][MODEL_VALUE];
	struct chip c[PROF_OPTIONS];
	const struct draft *d = &a->prof.d;
	int n = profiles_options(a, r, opts, PROF_OPTIONS);
	int cur = profiles_choice(a, r, opts, n);
	if (r->kind == ER_ADD && d->row != row)
		cur = -1;
	for (int i = 0; i < n; i++) {
		const char *t = opts[i];
		if (!strcmp(t, "*"))
			t = "any";
		snprintf(shown[i], sizeof(shown[i]), "%.*s", MODEL_VALUE - 1, t);
		c[i] = (struct chip){"", shown[i], NULL,
		                     strcmp(t, OPT_UNSET) ? FG_DEFAULT : FG_DEFAULT,
		                     FG_DEFAULT};
	}
	if (r->kind == ER_KEY && cur < 0) {
		for (int i = 0; i < n; i++)
			if (!strcmp(opts[i], OPT_OTHER)) {
				ps_value(a, r, shown[i], sizeof(shown[i]));
				cur = i;
			}
	}
	return scene_chips(sc, l, x, y, right, c, n, cur, row * PROF_OPTIONS);
}

static void ps_form(struct scene *sc, const struct app *a, struct box b,
                    int *list_y, int *list_x) {
	const struct draft *d = &a->prof.d;
	char t[MODEL_NAME + 32], num[MODEL_NAME], text[MODEL_NAME];
	num[0] = '\0';
	if (d->is_base)
		snprintf(t, sizeof(t), "Interface %s", d->target);
	else if (d->is_new)
		snprintf(t, sizeof(t), "New profile");
	else if (profscene_split(d->target, num, sizeof(num), text, sizeof(text)))
		snprintf(t, sizeof(t), "%s", text);
	else
		snprintf(t, sizeof(t), "%s", d->target);
	struct layer *pl = scene_panel(sc, LAYER_PROF_FORM, b, 1);
	const char *tt = t;
	int x = scene_tabs(sc, pl, b.x + 2, b.y + 1, &tt, 1, 0, 0);
	if (num[0])
		x = scene_put(sc, x + 2, b.y + 1, num, A_DIM, FG_DEFAULT);
	if (d->is_base)
		x = scene_put(sc, x + 2, b.y + 1, "root", 0, FG_YELLOW);
	if (profiles_dirty(d))
		scene_put(sc, x + 2, b.y + 1, "changed", 0, FG_YELLOW);
	int in = b.x + 2, iw = b.w - 4, top = b.y + 3, bottom = b.y + b.h - 4;
	if (d->broken) {
		ps_error(sc, in + 1, top, d->err_key, d->err, iw - 2);
		scene_put(sc, in + 1, top + 1, "it can only be fixed in its file",
		          A_DIM, FG_DEFAULT);
		return;
	}
	if (!d->loaded || !a->m.nkey) {
		scene_put(sc, in + 1, top, "reading it", A_DIM, FG_DEFAULT);
		return;
	}
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(a, rows, MODEL_KEYS + 1), keyw = 11;
	int cur = n ? (d->row < n ? d->row : n - 1) : -1;
	for (int i = 0; i < n; i++)
		if (rows[i].kind == ER_KEY && scene_width(rows[i].key) > keyw)
			keyw = scene_width(rows[i].key);
	int xv = ps_col(in + 1, keyw) + 1, right = b.x + b.w - 3;
	int vis = (bottom - top + 1) / 2;
	int off = profscene_offset(cur, n, vis);
	struct layer *el = scene_layer(sc, LAYER_PROF_EDIT, 0, 0, 0);
	int showx = -1, showy = 0;
	for (int i = off; i < n && i - off < vis; i++) {
		int y = top + 2 * (i - off), on = i == cur;
		const struct erow *r = &rows[i];
		scene_zone_add(sc, (struct box){b.x, y, b.w, 1}, ZONE_NODE, i);
		if (on)
			scene_box(sc, el, (struct box){in, y, iw, 1}, BOX_FOCUS);
		int end;
		if (r->kind == ER_ADD) {
			scene_put(sc, in + 1, y, "+ add", on ? A_BOLD : A_DIM, FG_DEFAULT);
			end = ps_chips(sc, el, a, r, i, xv, y, right);
			continue;
		}
		scene_put(sc, in + 1, y, r->key, on ? A_BOLD : A_DIM, FG_DEFAULT);
		if (profiles_listed(r) && !(on && d->mode == EM_TEXT)) {
			end = ps_select(sc, el, a, r, i, xv, y, right);
			if (on && d->mode == EM_LIST) {
				*list_y = y;
				*list_x = xv;
			}
		} else if (profiles_binary(r->k)) {
			char value[MODEL_VALUE];
			const char *v = profiles_value(d, r->key);
			ps_value(a, r, value, sizeof(value));
			end = scene_toggle(sc, el, xv + 1, y,
			                   profiles_binary_on(r->k, v),
			                   strcmp(v, "-") ? value : "unset", i);
		} else if (ps_text_row(r) || (on && d->mode == EM_TEXT)) {
			int sx = -1;
			end = ps_field(sc, el, a, r, i, xv, y, right, &sx);
			if (sx >= 0) {
				showx = sx;
				showy = y;
			}
		} else {
			end = ps_chips(sc, el, a, r, i, xv, y, right);
		}
		if (d->err_key[0] && !strcmp(d->err_key, r->key))
			ps_error(sc, end + 2, y, "-", d->err, right - end - 2);
	}
	if (off > 0)
		scene_put(sc, b.x + b.w - 3, top, "\xe2\x86\x91", A_DIM, FG_DEFAULT);
	if (off + vis < n)
		scene_put(sc, b.x + b.w - 3, top + 2 * (vis - 1), "\xe2\x86\x93",
		          A_DIM, FG_DEFAULT);
	if (d->err[0] && (!d->err_key[0] || !strcmp(d->err_key, "-")))
		ps_error(sc, in + 1, bottom + 1, "-", d->err, iw - 2);
	if (showx >= 0) {
		struct button show = {"",        d->show ? "hide" : "show", 0, 0,
		                      BOX_PLAIN, ZONE_REVEAL,               0};
		struct layer *sl = scene_layer(sc, LAYER_PROF_FIELD, 0, 0, showy);
		scene_button(sc, sl, showx, showy, &show);
	}
	int by = b.y + b.h - 2;
	const struct button bt[] = {
	    {"Esc", "cancel", KEY_ESC, 0, BOX_PLAIN, ZONE_NONE, 0},
	    {"Ctrl+S", "save", 's', MOD_CTRL, BOX_ON, ZONE_NONE, 0}};
	int bw = scene_button_width(&bt[0]) + 2 + scene_button_width(&bt[1]);
	struct layer *bl = scene_layer(sc, LAYER_PROF_BUTTONS, 0, 0, by);
	scene_buttons(sc, bl, right - bw, by, right, bt, 2);
}

static void ps_about(struct scene *sc, const struct app *a, struct box b) {
	const struct draft *d = &a->prof.d;
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(a, rows, MODEL_KEYS + 1);
	if (!n || !d->loaded || d->broken)
		return;
	const struct erow *r = &rows[d->row < n ? d->row : n - 1];
	const char *title = r->kind == ER_ADD ? "add a key" : r->key;
	struct layer *l = scene_panel(sc, LAYER_PROF_HELP, b, 0);
	scene_tabs(sc, l, b.x + 2, b.y + 1, &title, 1, 0, 0);
	char t[MODEL_VALUE * 2];
	const char *h = r->kind == ER_ADD ? "keys this profile does not set yet"
	                                  : ps_help_of(r->key);
	int y = b.y + 3;
	if (h) {
		snprintf(t, sizeof(t), "%s", h);
		t[text_fit(t, strlen(t), b.w - 6)] = '\0';
		scene_put(sc, b.x + 3, y++, t, 0, FG_DEFAULT);
	}
	if (profiles_listed(r) && a->m.nvendor && y < b.y + b.h - 1) {
		char opts[PROF_OPTIONS][MODEL_VALUE], dev[MODEL_NAME];
		int no = profiles_options(a, r, opts, PROF_OPTIONS), makers = 0;
		for (int i = 0; i < no; i++)
			makers +=
			    strcmp(opts[i], OPT_PRIVATE) && strcmp(opts[i], OPT_UNSET);
		ps_device(a, dev, sizeof(dev));
		snprintf(t, sizeof(t), "private, or one of %d makers%s%s", makers,
		         strcmp(dev, "-") ? " of " : "", strcmp(dev, "-") ? dev : "");
		t[text_fit(t, strlen(t), b.w - 6)] = '\0';
		scene_put(sc, b.x + 3, y++, t, A_DIM, FG_DEFAULT);
	} else if (r->kind == ER_KEY && y < b.y + b.h - 1) {
		const char *f = r->k->free;
		int vals = strcmp(r->k->values, "-") != 0;
		snprintf(t, sizeof(t), "%s%s%s%s%s", vals ? "one of " : "",
		         vals ? r->k->values : "", vals && strcmp(f, "-") ? ", or " : "",
		         strcmp(f, "-") ? "free: " : "", strcmp(f, "-") ? f : "");
		t[text_fit(t, strlen(t), b.w - 6)] = '\0';
		scene_put(sc, b.x + 3, y++, t, A_DIM, FG_DEFAULT);
		if (y < b.y + b.h - 1)
			scene_put(sc, b.x + 3, y, r->k->required ? "required" : "optional",
			          A_DIM, FG_DEFAULT);
	}
}

static void ps_base(struct scene *sc, const struct app *a, struct box b) {
	const struct draft *d = &a->prof.d;
	char iface[MODEL_NAME], title[MODEL_NAME + 16];
	netmap_name(profiles_value(d, "interface"), iface, sizeof(iface));
	snprintf(title, sizeof(title), "Interface %s", iface);
	const char *t = title;
	struct layer *l = scene_panel(sc, LAYER_PROF_BASE, b, 0);
	int x = scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
	scene_put(sc, x + 2, b.y + 1, "root", 0, FG_YELLOW);
	const struct m_detail *base = NULL;
	for (int i = 0; i < a->m.nbase; i++)
		if (!strcmp(a->m.bases[i].name, iface))
			base = &a->m.bases[i];
	int y = b.y + 3;
	if (!base) {
		scene_put(sc, b.x + 3, y, "no base for this interface", A_DIM,
		          FG_DEFAULT);
		return;
	}
	scene_put(sc, b.x + 3, y, "what the profile takes from the interface",
	          A_DIM, FG_DEFAULT);
	y += 2;
	if (base->invalid) {
		ps_error(sc, b.x + 3, y, base->errkey, base->error, b.w - 6);
		return;
	}
	for (int i = 0; i < base->n && y < b.y + b.h - 1; i++, y++) {
		const struct m_kv *kv = &base->kv[i];
		char v[MODEL_VALUE];
		netmap_name(kv->value, v, sizeof(v));
		int over = strcmp(profiles_value(d, kv->key), "-") != 0;
		int e = scene_put(sc, b.x + 3, y, kv->key, A_DIM, FG_DEFAULT);
		e = scene_put(sc, b.x + 3 + 14 > e ? b.x + 3 + 14 : e + 1, y, v,
		              over ? A_DIM : 0, FG_DEFAULT);
		if (over)
			scene_put(sc, e + 2, y, "the profile sets its own", A_DIM,
			          FG_DEFAULT);
	}
}

static void ps_editor(struct scene *sc, const struct app *a) {
	const struct draft *d = &a->prof.d;
	int y0 = SCENE_SUB, end = sc->h - 2;
	int wide = sc->w >= SCENE_WIDE && !d->is_base;
	int fw = wide ? (sc->w * 3 / 5 < 100 ? sc->w * 3 / 5 : 100) : sc->w - 2;
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(a, rows, MODEL_KEYS + 1);
	int fh = 2 * (n ? n : 1) + 6;
	if (fh > end - y0)
		fh = end - y0;
	struct box fb = {1, y0, fw, fh};
	struct box hb = {1, y0 + fh, fw, end - y0 - fh};
	int ly = -1, lx = 0;
	if (wide)
		ps_base(sc, a, (struct box){1 + fw, y0, sc->w - 2 - fw, end - y0});
	if (hb.h >= 5)
		ps_about(sc, a, hb);
	ps_form(sc, a, fb, &ly, &lx);
	if (ly >= 0 && n && d->row < n)
		ps_vendor_list(sc, a, &rows[d->row], d->row, lx, ly, fb.x + fb.w - 2);
}

static const char *ps_footer(const struct app *a) {
	const struct profview *v = &a->prof;
	const struct draft *d = &v->d;
	if (d->on && d->mode == EM_TEXT)
		return "Enter set" MID "Esc cancel" MID "hold Ctrl+R show";
	if (d->on && d->mode == EM_LIST)
		return "j k choose" MID "Enter take" MID "Esc close";
	if (v->field == PF_NEW)
		return "j k choose" MID "Enter take" MID "Esc cancel";
	if (d->on && (d->broken || !d->loaded))
		return "Esc back";
	if (d->on)
		return "j k move" MID "h l choose" MID "Enter change" MID
		       "Ctrl+S save" MID "Esc back";
	if (v->field != PF_NONE)
		return "Enter apply" MID "Esc cancel";
	return "Enter edit" MID "n new" MID "r rename" MID "m number" MID
	       "J K down up" MID "x delete" MID "Esc menu" MID "q quit";
}

void profscene_build(struct scene *sc, const struct app *a) {
	if (a->prof.d.on)
		ps_editor(sc, a);
	else
		ps_list(sc, a);
	if (a->prof.msg[0] && a->prof.field != PF_NEW)
		scene_put(sc, 1, sc->h - 2, a->prof.msg, 0,
		          a->prof.msg_err ? FG_RED : FG_DEFAULT);
	scene_put(sc, 1, sc->h - 1, ps_footer(a), A_DIM, FG_DEFAULT);
}
