#include "netmap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "text.h"

void netmap_name(const char *enc, char *out, size_t size) {
	char raw[MODEL_SSID];
	size_t n = 0;
	int len = proto_decode(enc, raw, sizeof(raw));
	if (len < 0) {
		snprintf(out, size, "%s", enc);
		return;
	}
	for (int i = 0; i < len && n + 5 < size; i++) {
		unsigned char c = (unsigned char)raw[i];
		if (c < 0x20 || c == 0x7f)
			n += (size_t)snprintf(out + n, size - n, "\\x%02X", c);
		else if (c == '\\')
			n += (size_t)snprintf(out + n, size - n, "\\\\");
		else
			out[n++] = (char)c;
	}
	out[n] = '\0';
}

void netmap_mac_as(const char *device, const char *vendor, char *out,
                   size_t size) {
	char v[MODEL_VALUE] = "";
	int dev = device[0] && strcmp(device, "-");
	if (vendor[0] && strcmp(vendor, "-") && strcmp(vendor, "any"))
		netmap_name(vendor, v, sizeof(v));
	snprintf(out, size, "%s%s%s", dev ? device : "",
	         dev && v[0] ? " \xc2\xb7 " : "", v);
}

int netmap_level(int dbm) {
	return dbm >= -55 ? 4 : dbm >= -67 ? 3 : dbm >= -75 ? 2 : 1;
}

void netmap_marks(const char *marks, char *out, size_t size) {
	size_t k = 0;
	out[0] = '\0';
	if (!size || !strcmp(marks, "-") || !marks[0])
		return;
	out[k++] = '[';
	for (const char *p = marks; *p && k + 3 < size; p++) {
		out[k++] = *p;
		if (*p == ',')
			out[k++] = ' ';
	}
	out[k++] = ']';
	out[k] = '\0';
}

void netmap_ssid(const char *safe, const char *raw, char *out, size_t size) {
	netmap_name(strcmp(safe, "-") && safe[0] ? safe : raw, out, size);
}

int netmap_is_wifi(const struct model *m, const char *iface) {
	const struct m_iface *f = model_iface(m, iface);
	if (f && strcmp(f->radio, "-"))
		return 1;
	for (int i = 0; i < m->nscan; i++)
		if (!strcmp(m->scans[i].iface, iface))
			return 1;
	return 0;
}

static int nm_listed(char (*names)[MODEL_NAME], int n, const char *name) {
	for (int i = 0; i < n; i++)
		if (!strcmp(names[i], name))
			return 1;
	return 0;
}

static const struct model *nm_sort_m;

static int nm_found_cmp(const void *a, const void *b) {
	const struct m_net *x = &nm_sort_m->nets[*(const int *)a];
	const struct m_net *y = &nm_sort_m->nets[*(const int *)b];
	int px = strcmp(x->profile, "-") != 0, py = strcmp(y->profile, "-") != 0;
	if (px != py)
		return py - px;
	if (x->signal != y->signal)
		return y->signal - x->signal;
	return strcmp(x->bssid, y->bssid);
}

int netmap_found(const struct model *m, int ifi, int *idx, int max) {
	const struct m_iface *f = &m->ifs[ifi];
	int active = !strcmp(f->state, "connected") && strcmp(f->ssid, "-");
	int n = 0;
	for (int i = 0; i < m->nnet && n < max; i++) {
		const struct m_net *x = &m->nets[i];
		if (strcmp(x->iface, f->name) || (active && !strcmp(x->ssid, f->ssid)))
			continue;
		int dup = -1;
		for (int k = 0; strcmp(x->ssid, "-") && k < n; k++)
			if (!strcmp(m->nets[idx[k]].ssid, x->ssid))
				dup = k;
		if (dup < 0)
			idx[n++] = i;
		else if (x->signal > m->nets[idx[dup]].signal)
			idx[dup] = i;
	}
	nm_sort_m = m;
	qsort(idx, (size_t)n, sizeof(*idx), nm_found_cmp);
	return n;
}

static struct node *nm_add(struct netmap *map, enum node_kind kind, int ifi,
                           int ref, int x, const char *key) {
	if (map->nn == NETMAP_NODES || map->nrows == NETMAP_ROWS)
		return NULL;
	struct node *n = &map->n[map->nn];
	memset(n, 0, sizeof(*n));
	n->kind = kind;
	n->ifi = ifi;
	n->ref = ref;
	n->x = x;
	n->row = map->nrows;
	n->y = map->height;
	n->bars = -1;
	snprintf(n->key, sizeof(n->key), "%s", key);
	if (!map->len[map->nrows]++)
		map->first[map->nrows] = map->nn;
	map->nn++;
	return n;
}

static void nm_end_row(struct netmap *map, int gap) {
	if (map->nrows < NETMAP_ROWS && map->len[map->nrows]) {
		map->nrows++;
		map->height += 2 + gap;
	}
}

static int nm_width(const struct node *n) {
	int w = text_width(n->label, strlen(n->label)) + n->pad;
	if (n->num[0])
		w += text_width(n->num, strlen(n->num)) + 1;
	if (n->bars >= 0)
		w += 1 + NETMAP_BARS;
	if (n->info[0])
		w += 1 + text_width(n->info, strlen(n->info));
	if (n->marks[0])
		w += 1 + text_width(n->marks, strlen(n->marks));
	return w + (n->alert ? 2 : 0);
}

static void nm_align(struct netmap *map, int start) {
	for (int k = start; k < map->nn;) {
		int ifi = map->n[k].ifi, end = k, w = 0;
		if (map->n[k].kind != NODE_FOUND) {
			k++;
			continue;
		}
		for (; end < map->nn && map->n[end].kind == NODE_FOUND &&
		       map->n[end].ifi == ifi;
		     end++) {
			int lw = text_width(map->n[end].label, strlen(map->n[end].label));
			if (lw > w)
				w = lw;
		}
		for (; k < end; k++)
			map->n[k].pad =
			    w - text_width(map->n[k].label, strlen(map->n[k].label)) + 1;
	}
}

static void nm_iface_info(const struct netmap_in *in, const struct m_iface *f,
                          char *out, size_t size) {
	int wifi = netmap_is_wifi(in->m, f->name);
	if (!strcmp(f->state, "off") || !strcmp(f->state, "unmanaged"))
		snprintf(out, size, "%s %s", wifi ? "wifi" : "cable", f->state);
	else if (wifi && !strcmp(f->radio, "airplane"))
		snprintf(out, size, "wifi, airplane");
	else if (wifi && !strcmp(f->radio, "off"))
		snprintf(out, size, "wifi off");
	else if (wifi &&
	         (f->scanning || nm_listed(in->scanning, in->nscanning, f->name)))
		snprintf(out, size, "wifi, searching");
	else
		snprintf(out, size, "%s", wifi ? "wifi" : "cable");
}

int netmap_tor(const struct model *m, const char *iface) {
	if (m->t.tor.known)
		return strcmp(m->t.tor.state, "off") && !strcmp(m->t.tor.iface, iface);
	const struct m_iface *f = model_iface(m, iface);
	return f && (!strcmp(f->tor, "on") || !strcmp(f->tor, "starting"));
}

static int nm_net_signal(const struct model *m, const struct m_iface *f) {
	for (int i = 0; i < m->nnet; i++)
		if (!strcmp(m->nets[i].bssid, f->bssid) &&
		    !strcmp(m->nets[i].iface, f->name))
			return m->nets[i].signal;
	return 0;
}

static void nm_build_ifaces(const struct netmap_in *in, struct netmap *map) {
	const struct model *m = in->m;
	int col[4] = {0, 0, 0, 0};
	int start = map->nn;
	char key[NETMAP_KEY];
	for (int i = 0; i < m->nif; i++) {
		const struct m_iface *f = &m->ifs[i];
		if (!strcmp(f->name, "lo"))
			continue;
		snprintf(key, sizeof(key), "i:%s", f->name);
		struct node *n = nm_add(map, NODE_IFACE, i, i, 0, key);
		if (!n)
			break;
		snprintf(n->label, sizeof(n->label), "%s", f->name);
		nm_iface_info(in, f, n->info, sizeof(n->info));
		int up = !strcmp(f->state, "connected");
		if (strcmp(f->profile, "-")) {
			snprintf(key, sizeof(key), "n:%s", f->name);
			n = nm_add(map, NODE_NET, i, i, 1, key);
			if (!n)
				break;
			if (strcmp(f->ssid, "-")) {
				netmap_ssid(f->ssid_safe, f->ssid, n->label, sizeof(n->label));
				netmap_marks(f->ssid_marks, n->marks, sizeof(n->marks));
				int dbm = f->signal ? f->signal : nm_net_signal(m, f);
				if (f->bars >= 0)
					n->bars = f->bars;
				else if (dbm)
					n->bars = netmap_level(dbm);
			} else {
				size_t d = strspn(f->profile, "0123456789");
				int numbered = d > 0 && d < sizeof(n->num) &&
				               f->profile[d] == '-' && f->profile[d + 1];
				snprintf(n->num, sizeof(n->num), "%.*s", numbered ? (int)d : 0,
				         f->profile);
				snprintf(n->label, sizeof(n->label), "%s",
				         numbered ? f->profile + d + 1 : f->profile);
			}
			if (!up) {
				n->bars = -1;
				snprintf(n->info, sizeof(n->info), "%s", f->state);
			}
			n->alert = model_alerted(m, f->name, NULL);
		}
		int tor = up && netmap_tor(m, f->name);
		if (tor) {
			snprintf(key, sizeof(key), "t:%s", f->name);
			n = nm_add(map, NODE_TOR, i, i, 2, key);
			if (!n)
				break;
			snprintf(n->label, sizeof(n->label), "Tor");
			int pct = m->t.tor.known ? m->t.tor.progress : f->tor_progress;
			const char *st = m->t.tor.known ? m->t.tor.state : f->tor;
			if (strcmp(st, "on"))
				snprintf(n->info, sizeof(n->info), "%d%%", pct < 0 ? 0 : pct);
		}
		if (up) {
			snprintf(key, sizeof(key), "w:%s", f->name);
			n = nm_add(map, NODE_INTERNET, i, i, 3, key);
			if (!n)
				break;
			snprintf(n->label, sizeof(n->label), "internet");
			snprintf(n->info, sizeof(n->info), "%s", tor ? "by tor" : "direct");
		}
		int idx[MODEL_NETS];
		int nf = netmap_found(m, i, idx, MODEL_NETS);
		int open = nm_listed(in->more, in->nmore, f->name);
		int shown = open || nf <= NETMAP_SHOWN ? nf : NETMAP_SHOWN;
		nm_end_row(map, !nf);
		for (int k = 0; k < shown; k++) {
			const struct m_net *x = &m->nets[idx[k]];
			snprintf(key, sizeof(key), "f:%s:%s", f->name,
			         strcmp(x->ssid, "-") ? x->ssid : x->bssid);
			n = nm_add(map, NODE_FOUND, i, idx[k], 1, key);
			if (!n)
				break;
			if (strcmp(x->ssid, "-"))
				netmap_ssid(x->ssid_safe, x->ssid, n->label, sizeof(n->label));
			else
				snprintf(n->label, sizeof(n->label), "hidden");
			netmap_marks(x->ssid_marks, n->marks, sizeof(n->marks));
			n->bars = netmap_level(x->signal);
			if (!strcmp(x->security, "open"))
				snprintf(n->info, sizeof(n->info), "open");
			n->last = k == shown - 1 && shown == nf;
			nm_end_row(map, n->last);
		}
		if (shown < nf) {
			snprintf(key, sizeof(key), "m:%s", f->name);
			n = nm_add(map, NODE_MORE, i, nf - shown, 1, key);
			if (!n)
				break;
			snprintf(n->label, sizeof(n->label), "+%d more", nf - shown);
			n->last = 1;
			nm_end_row(map, 1);
		}
	}
	nm_align(map, start);
	for (int k = start; k < map->nn; k++) {
		struct node *n = &map->n[k];
		n->w = nm_width(n);
		if (n->kind != NODE_FOUND && n->kind != NODE_MORE && n->w > col[n->x])
			col[n->x] = n->w;
	}
	int x[4] = {1, 1 + col[0] + 4, 1 + col[0] + 4 + col[1] + 4, 0};
	x[3] = x[2] + (col[2] ? col[2] + 4 : 0);
	for (int k = start; k < map->nn; k++) {
		struct node *n = &map->n[k];
		int tree = n->kind == NODE_FOUND || n->kind == NODE_MORE;
		n->x = x[n->x] + (tree ? 2 : 0);
	}
}

static int nm_has_virt(const struct netmap_in *in, const char *name) {
	for (int i = 0; i < in->nvirt; i++)
		if (!strcmp(in->virt[i].name, name))
			return 1;
	return 0;
}

static void nm_build_virt(const struct netmap_in *in, struct netmap *map) {
	char key[NETMAP_KEY];
	int start = map->nn;
	for (int i = 0; i < in->nvirt; i++) {
		const struct m_virt *v = &in->virt[i];
		if (v->master[0] && nm_has_virt(in, v->master))
			continue;
		snprintf(key, sizeof(key), "v:%s", v->name);
		struct node *n = nm_add(map, NODE_VIRT, -1, i, 0, key);
		if (!n)
			break;
		snprintf(n->label, sizeof(n->label), "%s", v->name);
		snprintf(n->info, sizeof(n->info), "%s%s%s", v->kind,
		         v->kind[0] && v->naddr ? " " : "", v->naddr ? v->addr[0] : "");
		int members = 0;
		for (int k = 0; k < in->nvirt; k++)
			members += !strcmp(in->virt[k].master, v->name);
		nm_end_row(map, !members);
		for (int k = 0, seen = 0; k < in->nvirt; k++) {
			const struct m_virt *u = &in->virt[k];
			if (strcmp(u->master, v->name))
				continue;
			snprintf(key, sizeof(key), "v:%s", u->name);
			n = nm_add(map, NODE_MEMBER, -1, k, 1, key);
			if (!n)
				break;
			snprintf(n->label, sizeof(n->label), "%s", u->name);
			snprintf(n->info, sizeof(n->info), "%s", u->kind);
			n->last = ++seen == members;
			nm_end_row(map, n->last);
		}
	}
	for (int k = start; k < map->nn; k++) {
		struct node *n = &map->n[k];
		n->w = nm_width(n);
		n->x = n->x ? 5 : 1;
	}
}

void netmap_build(const struct netmap_in *in, struct netmap *map) {
	memset(map, 0, sizeof(*map));
	if (in->tab)
		nm_build_virt(in, map);
	else
		nm_build_ifaces(in, map);
	if (map->nrows < NETMAP_ROWS && map->len[map->nrows])
		map->nrows++;
}

int netmap_find(const struct netmap *map, const char *key) {
	for (int i = 0; i < map->nn; i++)
		if (!strcmp(map->n[i].key, key))
			return i;
	return -1;
}

int netmap_near(const struct netmap *map, int row, int x) {
	if (row < 0 || row >= map->nrows || !map->len[row])
		return -1;
	int best = map->first[row], dist = -1;
	for (int i = map->first[row]; i < map->first[row] + map->len[row]; i++) {
		int d = abs(map->n[i].x - x);
		if (dist < 0 || d < dist) {
			best = i;
			dist = d;
		}
	}
	return best;
}
