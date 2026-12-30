#include "netscene.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "network.h"

#define DOT "\xe2\x97\x8f"
#define DASH "\xe2\x94\x80"
#define TEE "\xe2\x94\x9c"
#define ELBOW "\xe2\x94\x94"
#define PIPE "\xe2\x94\x82"
#define MID " \xc2\xb7 "

int netscene_channel(int freq) {
	if (freq == 2484)
		return 14;
	if (freq >= 2412 && freq <= 2472)
		return (freq - 2407) / 5;
	if (freq >= 5955 && freq <= 7115)
		return (freq - 5950) / 5;
	if (freq >= 5000 && freq < 5955)
		return (freq - 5000) / 5;
	return 0;
}

static void ns_act(struct card *c, const char *key, const char *label,
                   uint32_t code) {
	if (c->nact < CARD_ACTS)
		c->act[c->nact++] =
		    (struct button){key, label, code, 0, BOX_PLAIN, ZONE_NONE, 0};
}

static void ns_add(struct card *c, const char *fmt, ...) {
	if (c->n == CARD_LINES)
		return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(c->line[c->n++], CARD_TEXT, fmt, ap);
	va_end(ap);
}

static const struct m_net *ns_seen(const struct model *m, const char *iface,
                                   const char *bssid) {
	for (int i = 0; i < m->nnet; i++)
		if (!strcmp(m->nets[i].iface, iface) &&
		    !strcmp(m->nets[i].bssid, bssid))
			return &m->nets[i];
	return NULL;
}

static void ns_band(struct card *c, const struct m_net *x) {
	int ch = netscene_channel(x->freq);
	if (ch)
		ns_add(c, "channel %d, %d MHz", ch, x->freq);
}

static int ns_supported(const char *sec) {
	return !strcmp(sec, "open") || !strcmp(sec, "wpa2") ||
	       !strcmp(sec, "wpa3") || !strcmp(sec, "wpa2/wpa3");
}

void netscene_span(long s, char *out, size_t size) {
	if (s < 60)
		snprintf(out, size, "%ld s", s);
	else if (s < 3600)
		snprintf(out, size, "%ld min", s / 60);
	else if (s < 86400)
		snprintf(out, size, "%ld h %02ld min", s / 3600, s / 60 % 60);
	else
		snprintf(out, size, "%ld d %ld h", s / 86400, s / 3600 % 24);
}

static int ns_set(const char *v) { return v[0] && strcmp(v, "-"); }

static void ns_list(const char *in, char *out, size_t size) {
	size_t k = 0;
	for (const char *p = in; *p && k + 3 < size; p++) {
		out[k++] = *p;
		if (*p == ',')
			out[k++] = ' ';
	}
	out[k] = '\0';
}

static void ns_mac(struct card *c, const char *what, const char *mac,
                   const char *kind, const char *device, const char *vendor) {
	char v[CARD_TEXT];
	netmap_mac_as(device, vendor, v, sizeof(v));
	if (!ns_set(mac) && !ns_set(kind))
		return;
	ns_add(c, "%s %s%s%s%s%s%s", what, ns_set(mac) ? mac : "",
	       ns_set(mac) && ns_set(kind) ? " " : "", ns_set(kind) ? kind : "",
	       v[0] ? " (" : "", v, v[0] ? ")" : "");
}

static long ns_since(const struct app *a, int64_t now) {
	return (long)((now - a->net.status_at) / 1000);
}

static void ns_card_iface(const struct app *a, const struct m_iface *f,
                          int64_t now, struct card *c) {
	int wifi = ns_set(f->kind) ? !strcmp(f->kind, "wifi")
	                           : netmap_is_wifi(&a->m, f->name);
	ns_add(c, "%s, %s", wifi ? "wifi" : "cable", f->state);
	if (wifi && strcmp(f->radio, "on"))
		ns_add(c, "radio %s", f->radio);
	ns_mac(c, "mac", f->mac, f->mac_kind, f->mac_device, f->mac_vendor);
	if (ns_set(f->base_tor) || ns_set(f->base_mac)) {
		char v[CARD_TEXT];
		netmap_mac_as(f->base_mac_device, f->base_mac_vendor, v, sizeof(v));
		ns_add(c, "base: tor %s, mac %s%s%s%s",
		       ns_set(f->base_tor) ? f->base_tor : "-",
		       ns_set(f->base_mac) ? f->base_mac : "-", v[0] ? " (" : "", v,
		       v[0] ? ")" : "");
	}
	if (wifi) {
		long age = model_scan_age(&a->m, f->name);
		int busy = f->scanning;
		for (int i = 0; i < a->net.nscanning; i++)
			busy |= !strcmp(a->net.scanning[i], f->name);
		if (busy)
			ns_add(c, "searching");
		else if (age < 0)
			ns_add(c, "no search yet");
		else
			ns_add(c, "last search %ld s ago",
			       age + (long)((now - a->net.nets_at) / 1000));
	}
	int has = strcmp(f->profile, "-") != 0;
	int up = strcmp(f->state, "off") && strcmp(f->state, "idle") &&
	         strcmp(f->state, "unmanaged");
	if (has && !up)
		ns_act(c, "c", "connect", 'c');
	if (up) {
		ns_act(c, "d", "disconnect", 'd');
		ns_act(c, "t", "tor", 't');
	}
	if (wifi) {
		ns_act(c, "s", "search", 's');
		ns_act(c, "w", "airplane", 'w');
	}
}

static void ns_card_net(const struct app *a, const struct m_iface *f,
                        int64_t now, struct card *c) {
	const struct m_net *x = ns_seen(&a->m, f->name, f->bssid);
	char text[CARD_TEXT];
	netmap_marks(f->ssid_marks, text, sizeof(text));
	if (text[0]) {
		c->warn |= 1u << c->n;
		ns_add(c, "suspicious name %s", text);
	}
	if (strcmp(f->bssid, "-"))
		ns_add(c, "bssid %s", f->bssid);
	if (ns_set(f->security))
		ns_add(c, "security %s", f->security);
	else if (x)
		ns_add(c, "security %s", x->security);
	int ch = f->channel ? f->channel : x ? netscene_channel(x->freq) : 0;
	int dbm = f->signal ? f->signal : x ? x->signal : 0;
	if (ch && dbm)
		ns_add(c, "channel %d, %d dBm", ch, dbm);
	else if (ch)
		ns_add(c, "channel %d", ch);
	ns_add(c, "address %s", f->address);
	if (ns_set(f->gateway))
		ns_add(c, "gateway %s", f->gateway);
	if (ns_set(f->dns)) {
		ns_list(f->dns, text, sizeof(text));
		ns_add(c, "dns %s", text);
	}
	ns_add(c, "profile %s, trusted %s", f->profile, f->trusted);
	if (strcmp(f->state, "connected"))
		ns_add(c, "state %s", f->state);
	if (f->up >= 0) {
		netscene_span(f->up + ns_since(a, now), text, sizeof(text));
		ns_add(c, "connected %s", text);
	}
	if (f->lease >= 0) {
		long left = f->lease - ns_since(a, now);
		netscene_span(left > 0 ? left : 0, text, sizeof(text));
		ns_add(c, "lease %s left", text);
	}
	ns_act(c, "d", "disconnect", 'd');
	ns_act(c, "t", "tor", 't');
	ns_act(c, "p", "profile", 'p');
}

static void ns_card_tor(const struct m_tor *t, struct card *c) {
	if (!strcmp(t->state, "on"))
		ns_add(c, "on");
	else
		ns_add(c, "%s, %d%%", t->state, t->progress);
	ns_add(c, "bridge %s", strcmp(t->bridge, "-") ? t->bridge : "none");
	if (!strcmp(t->from, "switch"))
		ns_add(c, "from the switch, until it disconnects");
	else if (strcmp(t->from, "-"))
		ns_add(c, "from the %s", t->from);
	ns_act(c, "t", "off", 't');
}

static void ns_card_found(const struct m_net *x, struct card *c) {
	char marks[CARD_TEXT];
	netmap_marks(x->ssid_marks, marks, sizeof(marks));
	if (marks[0]) {
		c->warn |= 1u << c->n;
		ns_add(c, "suspicious name %s", marks);
	}
	if (strcmp(x->ssid, "-") && !x->hidden)
		ns_add(c, "bssid %s", x->bssid);
	else
		ns_add(c, "hidden, bssid %s", x->bssid);
	ns_add(c, "security %s", x->security);
	ns_band(c, x);
	ns_add(c, "signal %d dBm", x->signal);
	int has = strcmp(x->profile, "-") != 0;
	if (has)
		ns_add(c, "profile %s", x->profile);
	if (!has && !ns_supported(x->security))
		ns_add(c, "%s is not supported yet", x->security);
	else if (!has && !strcmp(x->ssid, "-"))
		ns_add(c, "needs its name");
	else {
		ns_act(c, "Enter", "connect", KEY_ENTER);
		if (has)
			ns_act(c, "p", "profile", 'p');
	}
}

static void ns_card_virt(const struct m_virt *v, struct card *c) {
	if (v->kind[0])
		ns_add(c, "kind %s", v->kind);
	ns_add(c, "state %s, mac %s", v->state, v->mac);
	if (v->master[0])
		ns_add(c, "joined to %s", v->master);
	for (int i = 0; i < v->naddr; i++)
		ns_add(c, "address %s", v->addr[i]);
	for (int i = 0; i < v->nroute; i++)
		ns_add(c, "route %s", v->route[i]);
	if (v->by[0])
		ns_add(c, "made by %s (deduced)", v->by);
}

void netscene_card(const struct app *a, const struct netmap *map, int i,
                   int64_t now, struct card *c) {
	memset(c, 0, sizeof(*c));
	if (i < 0 || i >= map->nn)
		return;
	const struct node *n = &map->n[i];
	ns_add(c, "%s", n->label);
	switch (n->kind) {
	case NODE_IFACE:
		ns_card_iface(a, &a->m.ifs[n->ifi], now, c);
		break;
	case NODE_NET:
		ns_card_net(a, &a->m.ifs[n->ifi], now, c);
		break;
	case NODE_INTERNET:
		ns_add(c, netmap_tor(&a->m, a->m.ifs[n->ifi].name)
		              ? "by tor; nothing goes out outside it"
		              : "direct, through the gateway");
		break;
	case NODE_TOR:
		ns_card_tor(&a->m.t.tor, c);
		break;
	case NODE_FOUND:
		ns_card_found(&a->m.nets[n->ref], c);
		break;
	case NODE_MORE:
		ns_act(c, "Enter", "show them", KEY_ENTER);
		break;
	case NODE_VIRT:
	case NODE_MEMBER:
		ns_card_virt(&a->net.virt[n->ref], c);
		break;
	}
}

static int ns_tall(const struct netmap *map) {
	int t = 0;
	for (int i = 0; i < map->nn; i++)
		if (map->n[i].y + 1 > t)
			t = map->n[i].y + 1;
	return t;
}

static int ns_offset(const struct netmap *map, int cur, int avail) {
	int tall = ns_tall(map);
	if (tall <= avail || cur < 0)
		return 0;
	int y = map->n[cur].y - avail / 2;
	if (y < 0)
		y = 0;
	if (y > tall - avail)
		y = tall - avail;
	return y;
}

static void ns_links(struct scene *sc, const struct netmap *map, int top,
                     int off, int avail) {
	for (int i = 0; i < map->nn; i++) {
		const struct node *n = &map->n[i];
		int y = top + n->y - off;
		if (y < top || y >= top + avail)
			continue;
		if (n->kind == NODE_FOUND || n->kind == NODE_MORE ||
		    n->kind == NODE_MEMBER) {
			scene_put(sc, n->x - 2, y, n->last ? ELBOW : TEE, A_DIM,
			          FG_DEFAULT);
			if (y - 1 >= top)
				scene_put(sc, n->x - 2, y - 1, PIPE, A_DIM, FG_DEFAULT);
			continue;
		}
		if (i + 1 >= map->nn || map->n[i + 1].row != n->row)
			continue;
		for (int x = n->x + n->w + 1; x < map->n[i + 1].x - 1; x++)
			scene_put(sc, x, y, DASH, A_DIM, FG_DEFAULT);
	}
}

static void ns_node(struct scene *sc, const struct node *n, int y, int on,
                    int ref) {
	int x = n->x;
	if (n->num[0])
		x = scene_put(sc, x, y, n->num, A_DIM, FG_DEFAULT) + 1;
	x = scene_put(sc, x, y, n->label, on ? A_BOLD : 0, FG_DEFAULT);
	x += n->pad;
	if (n->bars >= 0) {
		static const char *const bar[NETMAP_BARS] = {
		    "\xe2\x96\x82", "\xe2\x96\x84", "\xe2\x96\x86", "\xe2\x96\x88"};
		x++;
		for (int i = 0; i < NETMAP_BARS; i++)
			x = scene_put(sc, x, y, bar[i], i < n->bars ? 0 : A_DIM,
			              i < n->bars ? FG_BLUE : FG_DEFAULT);
	}
	if (n->info[0])
		x = scene_put(sc, x + 1, y, n->info, A_DIM, FG_DEFAULT);
	if (n->marks[0])
		x = scene_put(sc, x + 1, y, n->marks, 0, FG_RED);
	if (n->alert)
		scene_put(sc, x + 1, y, "!", A_BOLD, FG_RED);
	scene_zone_add(sc, (struct box){n->x, y, n->w, 1}, ZONE_NODE, ref);
}

static int ns_right_of(const struct netmap *map) {
	int r = 0;
	for (int i = 0; i < map->nn; i++) {
		int e = map->n[i].x + map->n[i].w + (map->n[i].alert ? 2 : 0);
		if (e > r)
			r = e;
	}
	return r;
}

static void ns_place(struct scene *sc, const struct netmap *map,
                     const struct node *n, int ny, int w, int h, int top,
                     int bottom, struct box *b) {
	int x = ns_right_of(map) + 4;
	int y = ny;
	if (x + w > sc->w - 1) {
		x = n->kind == NODE_FOUND || n->kind == NODE_MORE ||
		            n->kind == NODE_MEMBER
		        ? n->x - 2
		        : n->x;
		y = ny + 1;
		if (y + h > bottom)
			y = ny - h;
	}
	if (x + w > sc->w - 1)
		x = sc->w - 1 - w;
	if (y + h > bottom)
		y = bottom - h;
	*b = (struct box){x < 1 ? 1 : x, y < top ? top : y, w, h};
}

static int ns_act_rows(const struct card *c, int room) {
	int rows = 1, x = 0;
	for (int i = 0; i < c->nact; i++) {
		int w = scene_button_width(&c->act[i]);
		if (x && x + w > room) {
			rows++;
			x = 0;
		}
		x += w + 2;
	}
	return rows;
}

struct overlay {
	int on, field;
	struct box b;
	struct card c;
};

static void ns_card_box(struct scene *sc, const struct app *a,
                        const struct netmap *map, int cur, int ny, int top,
                        int bottom, int64_t now, struct overlay *o) {
	netscene_card(a, map, cur, now, &o->c);
	int w = 0, bw = 0;
	for (int i = 0; i < o->c.n; i++) {
		int lw = scene_width(o->c.line[i]);
		if (lw > w)
			w = lw;
	}
	for (int i = 0; i < o->c.nact; i++)
		bw += scene_button_width(&o->c.act[i]) + (i ? 2 : 0);
	if (bw > w)
		w = bw < sc->w - 8 ? bw : sc->w - 8;
	w += 4;
	int h = o->c.n + 2 + (o->c.nact ? 2 * ns_act_rows(&o->c, w - 4) : 0);
	if (h > bottom - top || w > sc->w - 2)
		return;
	ns_place(sc, map, &map->n[cur], ny, w, h, top, bottom, &o->b);
	o->on = 1;
}

static void ns_field_box(struct scene *sc, const struct netmap *map,
                         const struct node *n, int y, struct overlay *o) {
	int w = 4 + 9 + 32 + 6;
	int x = n->x + n->w + 3;
	for (int i = 0; i < map->nn; i++) {
		const struct node *m = &map->n[i];
		int e = m->x + m->w + 3;
		if (m->ifi == n->ifi &&
		    (m->kind == NODE_FOUND || m->kind == NODE_MORE) && e > x)
			x = e;
	}
	if (x + w > sc->w - 1)
		x = sc->w - 1 - w;
	o->b = (struct box){x < 1 ? 1 : x, y - 1, w, 3};
	o->on = o->field = 1;
}

static void ns_box_clear(struct scene *sc, struct box b) {
	char blank[256];
	int n = b.w < (int)sizeof(blank) - 1 ? b.w : (int)sizeof(blank) - 1;
	memset(blank, ' ', (size_t)n);
	blank[n] = '\0';
	for (int r = 0; r < b.h; r++)
		scene_put(sc, b.x, b.y + r, blank, 0, FG_DEFAULT);
}

static void ns_card_draw(struct scene *sc, const struct overlay *o) {
	const struct box *b = &o->b;
	for (int i = 0; i < o->c.n; i++)
		scene_put(sc, b->x + 2, b->y + 1 + i, o->c.line[i], i ? 0 : A_BOLD,
		          o->c.warn >> i & 1 ? FG_RED : FG_DEFAULT);
	struct layer *l = scene_layer(sc, LAYER_CARD, 0, b->x, b->y);
	scene_rect(sc, l, 25, 25, b->w * 100 - 50, b->h * 100 - 50,
	           2 * SCENE_RADIUS, "surface", "focus", 1);
	scene_zone_add(sc, *b, ZONE_NONE, 0);
	if (o->c.nact)
		scene_buttons(sc, l, b->x + 2, b->y + o->c.n + 2, b->x + b->w - 2,
		              o->c.act, o->c.nact);
}

static void ns_field_draw(struct scene *sc, const struct app *a,
                          const struct overlay *o) {
	const struct field *f = &a->net.field;
	const struct box *b = &o->b;
	char text[FIELD_MAX * 3 + 1];
	int room = b->w - 4 - 9 - 6, from = f->len > room ? f->len - room : 0;
	size_t k = 0;
	for (int i = from; i < f->len; i++) {
		if (f->show)
			text[k++] = f->text[i];
		else {
			memcpy(text + k, DOT, 3);
			k += 3;
		}
	}
	text[k] = '\0';
	int e = scene_put(sc, b->x + 2, b->y + 1, "password ", A_DIM, FG_DEFAULT);
	scene_put(sc, e, b->y + 1, text, 0, FG_DEFAULT);
	explicit_bzero(text, sizeof(text));
	struct layer *l = scene_layer(sc, LAYER_FIELD, 0, b->x, b->y);
	scene_rect(sc, l, 25, 25, b->w * 100 - 50, b->h * 100 - 50,
	           2 * SCENE_RADIUS, "surface", "focus", 2);
	scene_zone_add(sc, *b, ZONE_NONE, 0);
	struct button show = {"",          f->show ? "hide" : "show", 0, 0,
	                      BOX_PLAIN,   ZONE_REVEAL,               0};
	scene_button(sc, l, b->x + b->w - 2 - scene_button_width(&show), b->y + 1,
	             &show);
}

static const struct node *ns_field_node(const struct app *a,
                                        const struct netmap *map) {
	for (int i = 0; i < map->nn; i++) {
		const struct node *n = &map->n[i];
		if (n->kind == NODE_FOUND &&
		    !strcmp(a->m.ifs[n->ifi].name, a->net.field.iface) &&
		    !strcmp(a->m.nets[n->ref].ssid, a->net.field.ssid))
			return n;
	}
	return NULL;
}

static int ns_hits(const struct overlay *o, int x0, int x1, int y) {
	return o->on && y >= o->b.y && y < o->b.y + o->b.h && x1 > o->b.x &&
	       x0 < o->b.x + o->b.w;
}

static const char *ns_more_text(int above, int below) {
	if (above && below)
		return "more above and below";
	return above ? "more above" : below ? "more below" : NULL;
}

static int ns_card_width(const struct card *c) {
	int w = 0, bw = 0;
	for (int i = 0; i < c->n; i++) {
		int lw = scene_width(c->line[i]);
		if (lw > w)
			w = lw;
	}
	for (int i = 0; i < c->nact; i++)
		bw += scene_button_width(&c->act[i]) + (i ? 2 : 0);
	return bw > w ? bw : w;
}

static void ns_card_panel(struct scene *sc, const struct card *c,
                          struct box b) {
	struct layer *l = scene_panel(sc, LAYER_CARD, b, 0);
	if (!c->n)
		return;
	const char *t = c->line[0];
	scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
	int y = b.y + 3;
	for (int i = 1; i < c->n && y < b.y + b.h - 1; i++, y++) {
		char line[CARD_TEXT];
		snprintf(line, sizeof(line), "%s", c->line[i]);
		line[text_fit(line, strlen(line), b.w - 6)] = '\0';
		scene_put(sc, b.x + 3, y, line, 0,
		          c->warn >> i & 1 ? FG_RED : FG_DEFAULT);
	}
	if (c->nact && y + 2 < b.y + b.h - 1)
		scene_buttons(sc, l, b.x + 3, y + 1, b.x + b.w - 3, c->act, c->nact);
}

static int ns_strip_lines(const struct card *c, int room) {
	int rows = c->n > 1 ? 1 : 0, x = 0, mid = scene_width(MID);
	for (int i = 1; i < c->n; i++) {
		int w = scene_width(c->line[i]);
		if (x && x + mid + w > room) {
			rows++;
			x = 0;
		}
		x += (x ? mid : 0) + (w < room ? w : room);
	}
	return rows > NETSCENE_STRIP ? NETSCENE_STRIP : rows;
}

static int ns_strip_height(const struct card *c, int w) {
	int bw = 0;
	for (int i = 0; i < c->nact; i++)
		bw += scene_button_width(&c->act[i]) + (i ? 2 : 0);
	int tw = c->n ? scene_width(c->line[0]) : 0;
	int lines = ns_strip_lines(c, w - 6);
	return 4 + (lines ? lines : 1) + (tw + 6 + bw <= w - 4 ? 0 : 2);
}

static void ns_card_strip(struct scene *sc, const struct card *c,
                          struct box b) {
	struct layer *l = scene_panel(sc, LAYER_CARD, b, 0);
	if (!c->n)
		return;
	const char *t = c->line[0];
	scene_tabs(sc, l, b.x + 2, b.y + 1, &t, 1, 0, 0);
	int x0 = b.x + 3, right = b.x + b.w - 3, x = x0, y = b.y + 3;
	int last = y + ns_strip_lines(c, right - x0) - 1;
	for (int i = 1; i < c->n; i++) {
		char line[CARD_TEXT];
		snprintf(line, sizeof(line), "%s", c->line[i]);
		int w = scene_width(line);
		if (x > x0 && x + scene_width(MID) + w > right) {
			if (y == last)
				break;
			y++;
			x = x0;
		}
		if (x > x0)
			x = scene_put(sc, x, y, MID, A_DIM, FG_DEFAULT);
		line[text_fit(line, strlen(line), right - x)] = '\0';
		x = scene_put(sc, x, y, line, 0,
		              c->warn >> i & 1 ? FG_RED : FG_DEFAULT);
	}
	if (!c->nact)
		return;
	int bw = 0;
	for (int i = 0; i < c->nact; i++)
		bw += scene_button_width(&c->act[i]) + (i ? 2 : 0);
	int tw = scene_width(c->line[0]);
	if (tw + 6 + bw <= b.w - 4)
		scene_buttons(sc, l, right - bw, b.y + 1, right, c->act, c->nact);
	else
		scene_buttons(sc, l, x0, last + 2, right, c->act, c->nact);
}

void netscene_build(struct scene *sc, const struct app *a, int64_t now) {
	static const char *const tabs[2] = {"Interfaces", "Virtual"};
	static struct netmap map;
	static struct overlay o;
	static struct card side;
	memset(&o, 0, sizeof(o));
	network_map(a, &map);
	int y0 = SCENE_SUB, end = sc->h - 2;
	int cur = network_cursor(a, &map), dx = NETSCENE_DX;
	int cardw = 0;
	if (cur >= 0 && sc->w >= SCENE_WIDE) {
		netscene_card(a, &map, cur, now, &side);
		cardw = ns_card_width(&side) + 6;
		if (cardw < 36)
			cardw = 36;
		if (cardw > 52)
			cardw = 52;
		if (ns_right_of(&map) + dx + 3 > sc->w - 2 - cardw)
			cardw = 0;
	}
	int strip = 0;
	if (cur >= 0 && !cardw) {
		netscene_card(a, &map, cur, now, &side);
		strip = ns_strip_height(&side, sc->w - 2);
		if (end - y0 - strip < 8)
			strip = 0;
	}
	struct box tb = {1, y0, sc->w - 2 - cardw, end - y0 - strip};
	for (int i = 0; i < map.nn; i++)
		map.n[i].x += dx;
	struct layer *pl = scene_panel(sc, LAYER_TREE, tb, !a->net.field.on);
	scene_tabs(sc, pl, tb.x + 2, tb.y + 1, tabs, 2, a->net.tab, 1);
	if (cardw)
		ns_card_panel(sc, &side, (struct box){tb.x + tb.w, y0, cardw, end - y0});
	if (strip)
		ns_card_strip(sc, &side, (struct box){1, end - strip, sc->w - 2, strip});
	int top = tb.y + 3, bottom = tb.y + tb.h - 1;
	int avail = bottom - top;
	int off = ns_offset(&map, cur, avail);
	if (!map.nn)
		scene_put(sc, tb.x + 3, top,
		          a->net.tab ? "no virtual interfaces" : "no interfaces", A_DIM,
		          FG_DEFAULT);
	const struct node *fn = a->net.field.on ? ns_field_node(a, &map) : NULL;
	if (fn && fn->y - off >= 0 && fn->y - off < avail)
		ns_field_box(sc, &map, fn, top + fn->y - off, &o);
	else if (!cardw && !strip && cur >= 0 && map.n[cur].y - off >= 0 &&
	         map.n[cur].y - off < avail)
		ns_card_box(sc, a, &map, cur, top + map.n[cur].y - off, top, bottom,
		            now, &o);
	struct layer *cards = scene_layer(sc, LAYER_CARDS, 0, 0, top);
	for (int i = 0; i < map.nn; i++) {
		const struct node *n = &map.n[i];
		int y = n->y - off;
		if (y < 0 || y >= avail)
			continue;
		ns_node(sc, n, top + y, i == cur, i);
		int w = n->w + (n->alert ? 2 : 0);
		if (ns_hits(&o, n->x - 1, n->x + w + 1, top + y))
			continue;
		scene_box(sc, cards, (struct box){n->x, top + y, w, 1},
		          i == cur ? BOX_FOCUS : BOX_PLAIN);
	}
	ns_links(sc, &map, top, off, avail);
	const char *more = ns_more_text(off > 0, ns_tall(&map) - off > avail);
	if (more)
		scene_put(sc, tb.x + tb.w - 3 - scene_width(more), tb.y + 1, more,
		          A_DIM, FG_DEFAULT);
	if (o.on) {
		ns_box_clear(sc, o.b);
		if (o.field)
			ns_field_draw(sc, a, &o);
		else
			ns_card_draw(sc, &o);
	}
	if (a->net.msg[0])
		scene_put(sc, 1, sc->h - 2, a->net.msg, 0,
		          a->net.msg_err ? FG_RED : FG_DEFAULT);
	scene_put(
	    sc, 1, sc->h - 1,
	    a->net.field.on
	        ? "Enter connect \xc2\xb7 hold Ctrl+R show \xc2\xb7 Esc cancel"
	        : "hjkl move \xc2\xb7 Tab tab \xc2\xb7 s search \xc2\xb7 "
	          "Esc menu \xc2\xb7 q quit",
	    A_DIM, FG_DEFAULT);
}
