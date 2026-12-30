#include "network.h"

#include <stdio.h>
#include <string.h>

#include "profiles.h"

static void nw_msg(struct app *a, int err, const char *s) {
	snprintf(a->net.msg, sizeof(a->net.msg), "%s", s);
	a->net.msg_err = err;
}

static void nw_push(char (*names)[MODEL_NAME], int *n, const char *name) {
	for (int i = 0; i < *n; i++)
		if (!strcmp(names[i], name))
			return;
	if (*n < MODEL_IFACES)
		snprintf(names[(*n)++], MODEL_NAME, "%s", name);
}

static void nw_drop(char (*names)[MODEL_NAME], int *n, const char *name) {
	for (int i = 0; i < *n; i++)
		if (!strcmp(names[i], name)) {
			memmove(names[i], names[i + 1],
			        (size_t)(*n - i - 1) * sizeof(names[0]));
			(*n)--;
			return;
		}
}

void network_map(const struct app *a, struct netmap *map) {
	struct netmap_in in = {&a->m,
	                       a->net.virt,
	                       a->net.nvirt,
	                       a->net.tab,
	                       (char (*)[MODEL_NAME])a->net.more,
	                       a->net.nmore,
	                       (char (*)[MODEL_NAME])a->net.scanning,
	                       a->net.nscanning};
	netmap_build(&in, map);
}

int network_cursor(const struct app *a, const struct netmap *map) {
	int i = netmap_find(map, a->net.cur);
	if (i >= 0 || !map->nn)
		return i;
	int row = a->net.row < map->nrows ? a->net.row : map->nrows - 1;
	while (row > 0 && !map->len[row])
		row--;
	return map->len[row] ? map->first[row] : 0;
}

static void nw_focus(struct app *a, const struct netmap *map, int i) {
	if (i < 0 || i >= map->nn)
		return;
	snprintf(a->net.cur, sizeof(a->net.cur), "%s", map->n[i].key);
	a->net.row = map->n[i].row;
}

static void nw_ask_ip(struct acts *out) {
	static const char *const q[] = {"link show", "addr show", "route show"};
	for (int i = 0; i < 3 && out->n < APP_ACTS; i++) {
		struct act *x = &out->a[out->n++];
		memset(x, 0, sizeof(*x));
		x->kind = ACT_IP;
		x->ip = (enum ip_query)i;
		snprintf(x->line, sizeof(x->line), "%s", q[i]);
	}
}

void network_open(struct app *a, int64_t now, struct acts *out) {
	a->net.msg[0] = '\0';
	a->net.polled_at = now;
	app_send(out, REQ_NETWORKS, "NETWORKS");
	app_send(out, REQ_TOR, "TOR");
	if (a->net.tab)
		nw_ask_ip(out);
}

static void nw_field_close(struct field *f) { explicit_bzero(f, sizeof(*f)); }

static void nw_cmd(struct acts *out, enum req r, const char *verb,
                   const char *a1, const char *a2) {
	char line[PROTO_LINE];
	snprintf(line, sizeof(line), "%s %s%s%s", verb, a1, a2 ? " " : "",
	         a2 ? a2 : "");
	app_send(out, r, line);
}

static void nw_create(struct app *a, const char *iface, const char *ssid,
                      const char *pass, size_t len, struct acts *out) {
	char line[PROTO_LINE], enc[3 * FIELD_MAX + 1];
	int n = snprintf(line, sizeof(line), "PROFILE-NEW interface %s ssid %s",
	                 iface, ssid);
	if (pass && proto_encode(pass, len, enc, sizeof(enc)) >= 0)
		snprintf(line + n, sizeof(line) - (size_t)n, " passphrase %s", enc);
	explicit_bzero(enc, sizeof(enc));
	app_send(out, REQ_NEW, line);
	if (out->n)
		out->a[out->n - 1].secret = pass != NULL;
	explicit_bzero(line, sizeof(line));
	snprintf(a->net.connect_if, sizeof(a->net.connect_if), "%s", iface);
}

static int nw_pass_security(const char *s) {
	return !strcmp(s, "wpa2") || !strcmp(s, "wpa3") || !strcmp(s, "wpa2/wpa3");
}

static void nw_connect_found(struct app *a, const struct node *n,
                             struct acts *out) {
	const struct m_net *x = &a->m.nets[n->ref];
	const char *iface = a->m.ifs[n->ifi].name;
	char text[APP_MSG];
	if (strcmp(x->profile, "-")) {
		nw_cmd(out, REQ_OTHER, "CONNECT", x->profile, iface);
	} else if (!strcmp(x->ssid, "-")) {
		nw_msg(a, 1, "a hidden network needs its name");
	} else if (nw_pass_security(x->security)) {
		struct field *f = &a->net.field;
		nw_field_close(f);
		f->on = 1;
		snprintf(f->iface, sizeof(f->iface), "%s", iface);
		snprintf(f->ssid, sizeof(f->ssid), "%s", x->ssid);
	} else if (!strcmp(x->security, "open")) {
		nw_create(a, iface, x->ssid, NULL, 0, out);
	} else {
		snprintf(text, sizeof(text), "%s networks are not supported",
		         x->security);
		nw_msg(a, 1, text);
	}
}

static void nw_connect_node(struct app *a, const struct node *n,
                            struct acts *out) {
	if (n->kind == NODE_FOUND) {
		nw_connect_found(a, n, out);
		return;
	}
	if (n->ifi < 0)
		return;
	const struct m_iface *f = &a->m.ifs[n->ifi];
	if (strcmp(f->profile, "-"))
		nw_cmd(out, REQ_OTHER, "CONNECT", f->profile, f->name);
}

static void nw_scan(struct app *a, const struct node *n, struct acts *out) {
	const char *iface = n && n->ifi >= 0 ? a->m.ifs[n->ifi].name : NULL;
	if (iface && netmap_is_wifi(&a->m, iface)) {
		nw_cmd(out, REQ_OTHER, "SCAN", iface, NULL);
		nw_push(a->net.scanning, &a->net.nscanning, iface);
		return;
	}
	app_send(out, REQ_OTHER, "SCAN");
	for (int i = 0; i < a->m.nscan; i++)
		nw_push(a->net.scanning, &a->net.nscanning, a->m.scans[i].iface);
}

static void nw_airplane(struct app *a, const struct node *n, struct acts *out) {
	if (!n || n->ifi < 0 || !netmap_is_wifi(&a->m, a->m.ifs[n->ifi].name))
		return;
	int on = 0;
	for (int i = 0; i < a->m.nif; i++)
		on |= !strcmp(a->m.ifs[i].radio, "airplane");
	app_send(out, REQ_AIRPLANE, on ? "AIRPLANE off" : "AIRPLANE on");
}

static void nw_to_profile(struct app *a, const struct node *n,
                          struct acts *out) {
	const char *p = NULL;
	if (n->kind == NODE_NET)
		p = a->m.ifs[n->ifi].profile;
	else if (n->kind == NODE_FOUND)
		p = a->m.nets[n->ref].profile;
	if (!p || !strcmp(p, "-"))
		return;
	snprintf(a->goto_profile, sizeof(a->goto_profile), "%s", p);
	a->sec = SEC_PROFILES;
	a->sel = SEC_PROFILES - SEC_NETWORK;
	profiles_open(a, 0, out);
}

static void nw_move(struct app *a, const struct netmap *map, int cur, int drow,
                    int dcol) {
	if (cur < 0)
		return;
	const struct node *n = &map->n[cur];
	int first = map->first[n->row], last = first + map->len[n->row] - 1;
	int to = -1;
	if (dcol)
		to = cur + dcol >= first && cur + dcol <= last ? cur + dcol : -1;
	else
		to = netmap_near(map, n->row + drow, n->x);
	nw_focus(a, map, to);
}

static void nw_field_key(struct app *a, const struct key *k, struct acts *out) {
	struct field *f = &a->net.field;
	if (k->code == 'r' && k->mods == MOD_CTRL) {
		f->show = k->type != KEY_RELEASE;
		return;
	}
	if (k->type == KEY_RELEASE)
		return;
	if (k->code == KEY_ESC) {
		nw_field_close(f);
	} else if (k->code == KEY_ENTER) {
		nw_create(a, f->iface, f->ssid, f->text, (size_t)f->len, out);
		nw_field_close(f);
	} else if (k->code == KEY_BACKSPACE) {
		if (f->len)
			f->text[--f->len] = '\0';
	} else if (k->code == KEY_PASTE) {
		for (size_t i = 0; i < k->len && f->len < FIELD_MAX; i++)
			if (k->text[i] >= 0x20 && k->text[i] < 0x7f)
				f->text[f->len++] = k->text[i];
	} else if (k->code >= 0x20 && k->code < 0x7f && !(k->mods & ~MOD_SHIFT) &&
	           f->len < FIELD_MAX) {
		f->text[f->len++] = (char)k->code;
	}
}

void network_key(struct app *a, const struct key *k, int64_t now,
                 struct acts *out) {
	(void)now;
	if (a->net.field.on) {
		nw_field_key(a, k, out);
		return;
	}
	if (k->type == KEY_RELEASE)
		return;
	static struct netmap map;
	network_map(a, &map);
	int cur = network_cursor(a, &map);
	const struct node *n = cur >= 0 ? &map.n[cur] : NULL;
	uint32_t c = k->code;
	a->net.msg[0] = '\0';
	if (c == KEY_ESC && !k->mods) {
		a->sec = SEC_MENU;
		return;
	}
	if (c == KEY_TAB && !k->mods) {
		a->net.tab = !a->net.tab;
		a->net.cur[0] = '\0';
		a->net.row = 0;
		if (a->net.tab)
			nw_ask_ip(out);
		return;
	}
	if (k->mods & ~MOD_SHIFT)
		return;
	if (c == 'h' || c == KEY_LEFT)
		nw_move(a, &map, cur, 0, -1);
	else if (c == 'l' || c == KEY_RIGHT)
		nw_move(a, &map, cur, 0, 1);
	else if (c == 'j' || c == KEY_DOWN)
		nw_move(a, &map, cur, 1, 0);
	else if (c == 'k' || c == KEY_UP)
		nw_move(a, &map, cur, -1, 0);
	else if (c == 's' && !a->net.tab)
		nw_scan(a, n, out);
	else if (c == 'w' && !a->net.tab)
		nw_airplane(a, n, out);
	else if (!n || a->net.tab)
		return;
	else if (c == 'c' || (c == KEY_ENTER && n->kind == NODE_FOUND))
		nw_connect_node(a, n, out);
	else if (c == KEY_ENTER && n->kind == NODE_MORE)
		nw_push(a->net.more, &a->net.nmore, a->m.ifs[n->ifi].name);
	else if (c == 'd' && n->ifi >= 0 && n->kind != NODE_FOUND &&
	         n->kind != NODE_MORE)
		nw_cmd(out, REQ_OTHER, "DISCONNECT", a->m.ifs[n->ifi].name, NULL);
	else if (c == 'p')
		nw_to_profile(a, n, out);
	else if (c == 't' && n->ifi >= 0 && n->kind != NODE_FOUND &&
	         n->kind != NODE_MORE)
		nw_cmd(out, REQ_TOR_SET, "TOR", a->m.ifs[n->ifi].name,
		       netmap_tor(&a->m, a->m.ifs[n->ifi].name) ? "off" : "on");
}

void network_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
                   struct acts *out) {
	if (kind == ZONE_REVEAL && a->net.field.on) {
		a->net.field.show = !a->net.field.show;
		return;
	}
	if (a->net.field.on)
		return;
	if (kind == ZONE_TAB) {
		if (a->net.tab != ref) {
			a->net.tab = ref;
			a->net.cur[0] = '\0';
			a->net.row = 0;
			if (ref)
				nw_ask_ip(out);
		}
		return;
	}
	if (kind != ZONE_NODE)
		return;
	static struct netmap map;
	network_map(a, &map);
	if (ref < 0 || ref >= map.nn)
		return;
	if (!strcmp(a->net.cur, map.n[ref].key) &&
	    (map.n[ref].kind == NODE_FOUND || map.n[ref].kind == NODE_MORE)) {
		struct key enter = {.code = KEY_ENTER, .type = KEY_PRESS};
		network_key(a, &enter, now, out);
		return;
	}
	nw_focus(a, &map, ref);
}

void network_changed(struct app *a, int changed, int64_t now,
                     struct acts *out) {
	struct model *m = &a->m;
	if (changed & MODEL_NETWORKS_STALE) {
		nw_drop(a->net.scanning, &a->net.nscanning, m->scanned);
		app_send(out, REQ_NETWORKS, "NETWORKS");
	}
	if (changed & MODEL_NETWORKS_CHANGED)
		a->net.nets_at = now;
	if (changed & MODEL_IFACES_CHANGED)
		a->net.status_at = now;
	if ((changed & MODEL_CREATED) && a->net.connect_if[0]) {
		nw_cmd(out, REQ_OTHER, "CONNECT", m->created, a->net.connect_if);
		a->net.connect_if[0] = '\0';
	}
	if ((changed & MODEL_FAILED) && m->answered != REQ_TOR &&
	    m->answered != REQ_VENDORS) {
		if (m->answered == REQ_NEW)
			a->net.connect_if[0] = '\0';
		if (a->sec == SEC_NETWORK)
			nw_msg(a, 1, m->error);
		a->net.nscanning = 0;
	}
}

void network_ip(struct app *a, enum ip_query q, const char *text) {
	if (q == IP_LINKS)
		a->net.nvirt = ipout_links(text, a->net.virt, VIRT_MAX);
	else if (q == IP_ADDRS)
		ipout_addrs(text, a->net.virt, a->net.nvirt);
	else
		ipout_routes(text, a->net.virt, a->net.nvirt);
}

static int nw_moving(const struct model *m) {
	static const char *const states[] = {"connecting", "stopping", "retrying",
	                                     "waiting"};
	for (int i = 0; i < m->nif; i++)
		for (size_t k = 0; k < sizeof(states) / sizeof(states[0]); k++)
			if (!strcmp(m->ifs[i].state, states[k]))
				return 1;
	return 0;
}

void network_tick(struct app *a, int64_t now, struct acts *out) {
	if (!a->m.online || !nw_moving(&a->m) ||
	    now - a->net.polled_at < APP_POLL_MS)
		return;
	a->net.polled_at = now;
	app_send(out, REQ_STATUS, "STATUS");
}

int network_next_ms(const struct app *a, int64_t now) {
	if (!a->m.online || !nw_moving(&a->m))
		return -1;
	int64_t left = a->net.polled_at + APP_POLL_MS - now;
	return left > 0 ? (int)left : 0;
}
