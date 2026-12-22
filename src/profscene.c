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
	scene_rect(sc, l, 50, 10, w * 100, 80, 30, "surface", "focus", 2);
}

void profscene_box(struct scene *sc, struct box b) {
	char blank[256];
	int n = b.w < (int)sizeof(blank) - 1 ? b.w : (int)sizeof(blank) - 1;
	memset(blank, ' ', (size_t)n);
	blank[n] = '\0';
	for (int r = 0; r < b.h; r++)
		scene_put(sc, b.x, b.y + r, blank, 0, FG_DEFAULT);
	struct layer *l = scene_layer(sc, LAYER_PROF_BOX, 0, b.x, b.y);
	scene_rect(sc, l, 25, 25, b.w * 100 - 50, b.h * 100 - 50, 40, "surface",
	           "focus", 2);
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

void profscene_list_box(struct scene *sc, char (*opts)[MODEL_VALUE], int n,
                        int choice, int x, int y, int top, int bottom) {
	int w = 0;
	char shown[MODEL_VALUE];
	for (int i = 0; i < n; i++) {
		netmap_name(opts[i], shown, sizeof(shown));
		int lw = scene_width(shown);
		if (lw > w)
			w = lw;
	}
	struct box b = profscene_place(sc, x, y - 1, w + 6, n + 2, top, bottom);
	if (b.h > bottom - top)
		return;
	profscene_box(sc, b);
	for (int i = 0; i < n; i++) {
		netmap_name(opts[i], shown, sizeof(shown));
		scene_put(sc, b.x + 2, b.y + 1 + i, i == choice ? ">" : " ", A_BOLD,
		          FG_DEFAULT);
		scene_put(sc, b.x + 4, b.y + 1 + i, shown, i == choice ? A_BOLD : 0,
		          FG_DEFAULT);
	}
}

static int ps_col(int x, int w) { return x + w + 2; }

static void ps_error(struct scene *sc, int x, int y, const char *key,
                     const char *error) {
	char e[MODEL_ERROR + MODEL_NAME + 8];
	int keyed = strcmp(key, "-") && key[0];
	snprintf(e, sizeof(e), "%s%s%s", keyed ? key : "", keyed ? ": " : "",
	         error);
	scene_put(sc, x, y, e, 0, FG_RED);
}

static void ps_list(struct scene *sc, const struct app *a, int top,
                    int bottom) {
	const struct profview *v = &a->prof;
	struct prow rows[PROF_ROWS];
	int n = profiles_list(a, rows, PROF_ROWS);
	int cur = profiles_cursor(a, rows, n);
	int namew = 15, avail = bottom - top;
	for (int i = 0; i < a->m.nprof; i++) {
		int w = scene_width(a->m.profs[i].name);
		if (w > namew)
			namew = w;
	}
	int xi = ps_col(3, namew), xn = ps_col(xi, 10), xt = ps_col(xn, 20),
	    xm = ps_col(xt, 4);
	scene_put(sc, 3, 1, "profile", A_DIM, FG_DEFAULT);
	scene_put(sc, xi, 1, "interface", A_DIM, FG_DEFAULT);
	scene_put(sc, xn, 1, "network", A_DIM, FG_DEFAULT);
	scene_put(sc, xt, 1, "tor", A_DIM, FG_DEFAULT);
	scene_put(sc, xm, 1, "mac", A_DIM, FG_DEFAULT);
	if (!n)
		scene_put(sc, 3, top, "no profiles", A_DIM, FG_DEFAULT);
	int gap = a->m.nprof && a->m.nbase;
	int off =
	    profscene_offset(cur + (cur >= a->m.nprof ? gap : 0), n + gap, avail);
	int cy = -1;
	for (int i = 0; i < n; i++) {
		int y = top + i + (i >= a->m.nprof ? gap : 0) - off;
		if (y < top || y >= bottom)
			continue;
		int on = i == cur;
		if (on)
			cy = y;
		scene_zone_add(sc, (struct box){0, y, sc->w, 1}, ZONE_NODE, i);
		char name[MODEL_SSID];
		if (rows[i].kind == PR_BASE) {
			const struct m_detail *b = &a->m.bases[rows[i].ref];
			int x =
			    scene_put(sc, 3, y, "interfaces", on ? A_BOLD : 0, FG_DEFAULT);
			scene_put(sc, x + 1, y, "root", A_DIM, FG_YELLOW);
			scene_put(sc, xi, y, b->name, 0, FG_DEFAULT);
			if (b->invalid) {
				scene_put(sc, 1, y, "!", A_BOLD, FG_RED);
				ps_error(sc, xn, y, b->errkey, b->error);
				continue;
			}
			scene_put(sc, xt, y, model_kv(b, "tor"), 0, FG_DEFAULT);
			scene_put(sc, xm, y, model_kv(b, "mac"), 0, FG_DEFAULT);
			continue;
		}
		const struct m_prof *p = &a->m.profs[rows[i].ref];
		if (p->invalid)
			scene_put(sc, 1, y, "!", A_BOLD, FG_RED);
		else if (profiles_active(&a->m, p->name) >= 0)
			scene_put(sc, 1, y, DOT, 0, FG_GREEN);
		scene_put(sc, 3, y, p->name, on ? A_BOLD : 0, FG_DEFAULT);
		if (p->invalid) {
			ps_error(sc, xi, y, p->errkey, p->error);
			continue;
		}
		scene_put(sc, xi, y, p->iface, 0, FG_DEFAULT);
		netmap_name(p->ssid, name, sizeof(name));
		scene_put(sc, xn, y, name, 0, FG_DEFAULT);
		scene_put(sc, xt, y, p->tor, 0, FG_DEFAULT);
		scene_put(sc, xm, y, p->mac, 0, FG_DEFAULT);
	}
	if (cy >= 0)
		profscene_cursor(sc, cy, 0, sc->w - 2);
	if (v->field == PF_NEW) {
		char opts[MODEL_IFACES][MODEL_VALUE];
		int no = 0;
		for (int i = 0; i < a->m.nif && no < MODEL_IFACES; i++)
			if (strcmp(a->m.ifs[i].name, "lo"))
				snprintf(opts[no++], MODEL_VALUE, "%s", a->m.ifs[i].name);
		scene_put(sc, 1, sc->h - 2, "a new profile on", 0, FG_DEFAULT);
		profscene_list_box(sc, opts, no, v->choice, 18, sc->h - 3 - no, top,
		                   bottom);
	} else if (v->field != PF_NONE && cy >= 0) {
		const char *what = v->field == PF_RENAME ? "name " : "number ";
		struct box b = profscene_place(sc, ps_col(3, namew) - 1, cy - 1,
		                               4 + 7 + PROF_TEXT / 2, 3, top, bottom);
		profscene_box(sc, b);
		int x = scene_put(sc, b.x + 2, b.y + 1, what, A_DIM, FG_DEFAULT);
		scene_put(sc, x, b.y + 1, v->text, 0, FG_DEFAULT);
	}
}

static void ps_value(const struct app *a, const struct erow *r, char *out,
                     size_t size) {
	const struct draft *d = &a->prof.d;
	const char *v = profiles_value(d, r->key);
	if (!strcmp(r->k->free, "secret")) {
		if (d->pass_set) {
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

static void ps_title(struct scene *sc, const struct app *a) {
	const struct draft *d = &a->prof.d;
	char t[MODEL_NAME + 32];
	if (d->is_base)
		snprintf(t, sizeof(t), "base of %s", d->target);
	else if (d->is_new)
		snprintf(t, sizeof(t), "new profile 500-\xe2\x80\xa6");
	else
		snprintf(t, sizeof(t), "%s", d->target);
	int x = scene_put(sc, 3, 1, t, A_BOLD, FG_DEFAULT);
	if (d->is_base)
		x = scene_put(sc, x + 1, 1, "root", A_DIM, FG_YELLOW);
	if (profiles_dirty(d))
		scene_put(sc, x + 1, 1, "changed", A_DIM, FG_YELLOW);
}

static void ps_editor(struct scene *sc, const struct app *a, int top,
                      int bottom) {
	const struct draft *d = &a->prof.d;
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(a, rows, MODEL_KEYS + 1);
	int cur = n ? (d->row < n ? d->row : n - 1) : -1;
	int off = profscene_offset(cur, n, bottom - top), keyw = 12, cy = -1,
	    valw = 0;
	ps_title(sc, a);
	for (int i = 0; i < n; i++)
		if (rows[i].kind == ER_KEY && scene_width(rows[i].key) > keyw)
			keyw = scene_width(rows[i].key);
	int xv = ps_col(3, keyw);
	if (d->broken) {
		ps_error(sc, 3, top, d->err_key, d->err);
		scene_put(sc, 3, top + 1, "it can only be fixed in its file", A_DIM,
		          FG_DEFAULT);
		return;
	}
	if (!d->loaded || !a->m.nkey) {
		scene_put(sc, 3, top, "reading it", A_DIM, FG_DEFAULT);
		return;
	}
	for (int i = 0; i < n; i++) {
		int y = top + i - off;
		if (y < top || y >= bottom)
			continue;
		int on = i == cur;
		if (on)
			cy = y;
		scene_zone_add(sc, (struct box){0, y, sc->w, 1}, ZONE_NODE, i);
		if (rows[i].kind == ER_ADD) {
			scene_put(sc, 3, y, "+ add a key", on ? A_BOLD : A_DIM, FG_DEFAULT);
			continue;
		}
		char value[MODEL_VALUE * 2];
		ps_value(a, &rows[i], value, sizeof(value));
		scene_put(sc, 3, y, rows[i].key, on ? A_BOLD : A_DIM, FG_DEFAULT);
		int x = scene_put(sc, xv, y, value, 0, FG_DEFAULT);
		if (x - xv > valw)
			valw = x - xv;
		if (d->err_key[0] && !strcmp(d->err_key, rows[i].key))
			scene_put(sc, x + 2, y, d->err, 0, FG_RED);
	}
	if (d->err[0] && (!d->err_key[0] || !strcmp(d->err_key, "-")))
		scene_put(sc, 3, bottom - 1, d->err, 0, FG_RED);
	if (cy >= 0)
		profscene_cursor(sc, cy, 0, sc->w - 2);
	if (cur < 0 || cy < 0)
		return;
	const struct erow *r = &rows[cur];
	if (d->mode == EM_CHOOSE || d->mode == EM_ADD) {
		char opts[PROF_OPTIONS][MODEL_VALUE];
		int no = profiles_options(a, r, opts, PROF_OPTIONS);
		profscene_list_box(sc, opts, no, d->choice, xv + valw + 2, cy, top,
		                   bottom);
	} else if (d->mode == EM_TEXT) {
		char text[MODEL_VALUE * 3];
		size_t k = 0;
		int secret = !strcmp(r->k->free, "secret");
		for (int i = 0; i < d->len && k + 4 < sizeof(text); i++) {
			if (secret && !d->show) {
				memcpy(text + k, DOT, 3);
				k += 3;
			} else {
				text[k++] = d->text[i];
			}
		}
		text[k] = '\0';
		struct box b =
		    profscene_place(sc, xv - 2, cy - 1, sc->w - xv, 3, top, bottom);
		profscene_box(sc, b);
		const char *shown = text;
		int room = b.w - 4, len = scene_width(text);
		while (len > room && *shown) {
			shown += secret && !d->show ? 3 : 1;
			len--;
		}
		scene_put(sc, b.x + 2, b.y + 1, shown, 0, FG_DEFAULT);
		explicit_bzero(text, sizeof(text));
	}
}

static const char *ps_footer(const struct app *a) {
	const struct profview *v = &a->prof;
	const struct draft *d = &v->d;
	if (d->on && d->mode == EM_TEXT)
		return "Enter set" MID "Esc cancel" MID "hold Ctrl+R show";
	if ((d->on && d->mode != EM_NONE) || v->field == PF_NEW)
		return "j k choose" MID "Enter take" MID "Esc cancel";
	if (d->on && (d->broken || !d->loaded))
		return "Esc back";
	if (d->on)
		return "j k move" MID "Enter change" MID "Ctrl+S save" MID "Esc back";
	if (v->field != PF_NONE)
		return "Enter apply" MID "Esc cancel";
	return "Enter edit" MID "n new" MID "r rename" MID "m number" MID
	       "J K down up" MID "x delete" MID "Esc menu";
}

void profscene_build(struct scene *sc, const struct app *a) {
	int top = PROFSCENE_TOP, bottom = sc->h - 2;
	if (a->prof.d.on)
		ps_editor(sc, a, top, bottom);
	else
		ps_list(sc, a, top, bottom);
	if (a->prof.msg[0] && a->prof.field != PF_NEW)
		scene_put(sc, 1, sc->h - 2, a->prof.msg, 0,
		          a->prof.msg_err ? FG_RED : FG_DEFAULT);
	scene_put(sc, 1, sc->h - 1, ps_footer(a), A_DIM, FG_DEFAULT);
}
