#include "profiles.h"

#include <stdio.h>
#include <string.h>

#include "network.h"

static void pf_msg(struct app *a, int err, const char *s) {
	snprintf(a->prof.msg, sizeof(a->prof.msg), "%s", s);
	a->prof.msg_err = err;
}

const char *profiles_file(const struct draft *d) {
	return d->is_base ? "interfaces" : "profile";
}

int profiles_active(const struct model *m, const char *name) {
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].profile, name) &&
		    strcmp(m->ifs[i].state, "idle") && strcmp(m->ifs[i].state, "off"))
			return i;
	return -1;
}

int profiles_list(const struct app *a, struct prow *rows, int max) {
	int n = 0;
	for (int i = 0; i < a->m.nprof && n < max; i++, n++) {
		rows[n] = (struct prow){PR_PROFILE, i, ""};
		snprintf(rows[n].key, sizeof(rows[n].key), "p:%s", a->m.profs[i].name);
	}
	for (int i = 0; i < a->m.nbase && n < max; i++, n++) {
		rows[n] = (struct prow){PR_BASE, i, ""};
		snprintf(rows[n].key, sizeof(rows[n].key), "b:%s", a->m.bases[i].name);
	}
	return n;
}

int profiles_cursor(const struct app *a, const struct prow *rows, int n) {
	for (int i = 0; i < n; i++)
		if (!strcmp(rows[i].key, a->prof.cur))
			return i;
	if (!n)
		return -1;
	return a->prof.row < n ? a->prof.row : n - 1;
}

const char *profiles_value(const struct draft *d, const char *key) {
	for (int i = 0; i < d->n; i++)
		if (!strcmp(d->kv[i].key, key))
			return d->kv[i].value;
	return "-";
}

static void pf_set(struct draft *d, const char *key, const char *value) {
	for (int i = 0; i < d->n; i++)
		if (!strcmp(d->kv[i].key, key)) {
			snprintf(d->kv[i].value, sizeof(d->kv[i].value), "%s", value);
			return;
		}
	if (d->n == MODEL_KV)
		return;
	snprintf(d->kv[d->n].key, sizeof(d->kv[d->n].key), "%s", key);
	snprintf(d->kv[d->n].value, sizeof(d->kv[d->n].value), "%s", value);
	d->n++;
}

static const char *pf_orig(const struct draft *d, const char *key) {
	for (int i = 0; i < d->norig; i++)
		if (!strcmp(d->orig[i].key, key))
			return d->orig[i].value;
	return "-";
}

int profiles_dirty(const struct draft *d) {
	if (d->pass_set || d->pass_drop || d->is_new)
		return 1;
	for (int i = 0; i < d->n; i++)
		if (strcmp(d->kv[i].value, pf_orig(d, d->kv[i].key)))
			return 1;
	for (int i = 0; i < d->norig; i++)
		if (strcmp(d->orig[i].value, profiles_value(d, d->orig[i].key)))
			return 1;
	return 0;
}

static int pf_extra(const struct draft *d, const char *key) {
	for (int i = 0; i < d->nextra; i++)
		if (!strcmp(d->extra[i], key))
			return 1;
	return 0;
}

static void pf_add_extra(struct draft *d, const char *key) {
	if (!pf_extra(d, key) && d->nextra < MODEL_KV)
		snprintf(d->extra[d->nextra++], MODEL_NAME, "%s", key);
}

static int pf_secret(const struct m_key *k) {
	return !strcmp(k->free, "secret");
}

static int pf_mac_only(const char *key) {
	return !strcmp(key, "mac-device") || !strcmp(key, "mac-vendor");
}

static int pf_mac_free(const struct draft *d) {
	const char *v = profiles_value(d, "mac");
	return !strcmp(v, "random") || !strcmp(v, "stable");
}

static int pf_dropped(const struct draft *d, const char *key) {
	return pf_mac_only(key) && !pf_mac_free(d);
}

static void pf_raw(const char *v, char *out, size_t size) {
	if (!strcmp(v, "-") || proto_decode(v, out, size) < 0)
		snprintf(out, size, "-");
}

static int pf_shown(const struct draft *d, const struct m_key *k) {
	if (pf_mac_only(k->name))
		return pf_mac_free(d);
	if (pf_secret(k))
		return d->pass_set ||
		       (strcmp(profiles_value(d, k->name), "-") && !d->pass_drop) ||
		       pf_extra(d, k->name) || k->required;
	return k->required || strcmp(profiles_value(d, k->name), "-") ||
	       strcmp(pf_orig(d, k->name), "-") || pf_extra(d, k->name);
}

static int pf_erow(struct erow *rows, int n, int max, const struct m_key *k) {
	if (!k || n >= max)
		return n;
	rows[n] = (struct erow){ER_KEY, k, ""};
	snprintf(rows[n].key, sizeof(rows[n].key), "%s", k->name);
	return n + 1;
}

int profiles_erows(const struct app *a, struct erow *rows, int max) {
	const struct draft *d = &a->prof.d;
	const char *file = profiles_file(d);
	int n = 0, missing = 0;
	for (int i = 0; i < a->m.nkey; i++) {
		const struct m_key *k = &a->m.keys[i];
		if (strcmp(k->file, file) || pf_mac_only(k->name))
			continue;
		if (!pf_shown(d, k)) {
			missing++;
			continue;
		}
		n = pf_erow(rows, n, max, k);
		if (!strcmp(k->name, "mac") && pf_mac_free(d)) {
			n = pf_erow(rows, n, max, model_key(&a->m, file, "mac-device"));
			n = pf_erow(rows, n, max, model_key(&a->m, file, "mac-vendor"));
		}
	}
	if (missing && n < max)
		rows[n++] = (struct erow){ER_ADD, NULL, ""};
	return n;
}

static int pf_split(const char *list, char (*opts)[MODEL_VALUE], int n,
                    int max) {
	if (!strcmp(list, "-"))
		return n;
	for (const char *p = list; *p && n < max;) {
		size_t len = strcspn(p, ",");
		snprintf(opts[n++], MODEL_VALUE, "%.*s", (int)len, p);
		p += len;
		p += *p == ',';
	}
	return n;
}

int profiles_listed(const struct erow *r) {
	return r->kind == ER_KEY && !strcmp(r->k->free, "vendor");
}

static int pf_add(char (*opts)[MODEL_VALUE], int n, int max, const char *s) {
	if (n < max)
		snprintf(opts[n++], MODEL_VALUE, "%s", s);
	return n;
}

static int pf_vendors(const struct app *a, const struct m_key *k,
                      char (*opts)[MODEL_VALUE], int max) {
	char dev[MODEL_NAME];
	int n = pf_add(opts, 0, max, OPT_PRIVATE);
	pf_raw(profiles_value(&a->prof.d, "mac-device"), dev, sizeof(dev));
	for (int i = 0; i < a->m.nvendor; i++) {
		const struct m_vendor *v = &a->m.vendors[i];
		if (strcmp(v->name, OPT_PRIVATE) &&
		    (!strcmp(dev, "-") || model_vendor_makes(v, dev)))
			n = pf_add(opts, n, max, v->name);
	}
	if (!a->m.nvendor) {
		int got = pf_split(k->values, opts, n, max);
		for (int i = n; i < got; i++)
			if (strcmp(opts[i], OPT_PRIVATE)) {
				if (i != n)
					memcpy(opts[n], opts[i], MODEL_VALUE);
				n++;
			}
		if (strcmp(k->free, "-"))
			n = pf_add(opts, n, max, OPT_OTHER);
	}
	if (!k->required)
		n = pf_add(opts, n, max, OPT_UNSET);
	return n;
}

int profiles_binary(const struct m_key *k) {
	return k && !strcmp(k->free, "-") &&
	       (!strcmp(k->values, "yes,no") || !strcmp(k->values, "on,off"));
}

int profiles_binary_on(const struct m_key *k, const char *value) {
	size_t n = strcspn(k->values, ",");
	return strlen(value) == n && !strncmp(value, k->values, n);
}

static void pf_flip(struct draft *d, const struct m_key *k) {
	const char *v = profiles_value(d, k->name);
	char first[8], second[8];
	size_t n = strcspn(k->values, ",");
	snprintf(first, sizeof(first), "%.*s", (int)n, k->values);
	snprintf(second, sizeof(second), "%s", k->values + n + 1);
	pf_set(d, k->name, profiles_binary_on(k, v) ? second : first);
}

int profiles_options(const struct app *a, const struct erow *r,
                     char (*opts)[MODEL_VALUE], int max) {
	const struct draft *d = &a->prof.d;
	int n = 0;
	if (r->kind == ER_ADD) {
		for (int i = 0; i < a->m.nkey && n < max; i++) {
			const struct m_key *k = &a->m.keys[i];
			if (!strcmp(k->file, profiles_file(d)) && !pf_shown(d, k) &&
			    !pf_mac_only(k->name))
				snprintf(opts[n++], MODEL_VALUE, "%s", k->name);
		}
		return n;
	}
	if (profiles_listed(r))
		return pf_vendors(a, r->k, opts, max);
	n = pf_split(r->k->values, opts, n, max);
	if (strcmp(r->k->free, "-") && n && n < max)
		snprintf(opts[n++], MODEL_VALUE, "%s", OPT_OTHER);
	if (!r->k->required && n < max)
		snprintf(opts[n++], MODEL_VALUE, "%s", OPT_UNSET);
	return n;
}

static void pf_draft_from(struct draft *d, const struct m_detail *x) {
	d->n = d->norig = 0;
	for (int i = 0; i < x->n; i++) {
		if (!strcmp(x->kv[i].key, "interface") && d->is_base)
			continue;
		d->kv[d->n++] = x->kv[i];
		d->orig[d->norig++] = x->kv[i];
	}
}

static void pf_draft_close(struct draft *d) { memset(d, 0, sizeof(*d)); }

static void pf_load(struct draft *d, const struct m_detail *x) {
	pf_draft_from(d, x);
	d->loaded = 1;
	d->broken = x->invalid && !d->n;
	snprintf(d->err_key, sizeof(d->err_key), "%s", x->invalid ? x->errkey : "");
	snprintf(d->err, sizeof(d->err), "%s", x->invalid ? x->error : "");
}

static void pf_open_editor(struct app *a, const struct prow *r,
                           struct acts *out) {
	struct draft *d = &a->prof.d;
	char line[PROTO_LINE];
	pf_draft_close(d);
	d->on = 1;
	app_send(out, REQ_KEYS, "PROFILE-KEYS");
	if (r->kind == PR_BASE) {
		d->is_base = 1;
		snprintf(d->target, sizeof(d->target), "%s", a->m.bases[r->ref].name);
		pf_load(d, &a->m.bases[r->ref]);
		return;
	}
	snprintf(d->target, sizeof(d->target), "%s", a->m.profs[r->ref].name);
	snprintf(line, sizeof(line), "PROFILE %s", d->target);
	app_send(out, REQ_PROFILE, line);
	app_send(out, REQ_NETWORKS, "NETWORKS");
}

static void pf_new_draft(struct app *a, const char *iface) {
	struct draft *d = &a->prof.d;
	pf_draft_close(d);
	d->on = d->is_new = d->loaded = 1;
	pf_set(d, "interface", iface);
	if (netmap_is_wifi(&a->m, iface)) {
		pf_add_extra(d, "ssid");
		pf_add_extra(d, "passphrase");
	}
}

static void pf_new(struct app *a, struct acts *out) {
	app_send(out, REQ_KEYS, "PROFILE-KEYS");
	a->prof.field = PF_NEW;
	a->prof.choice = 0;
}

static int pf_ifaces(const struct app *a, char (*opts)[MODEL_VALUE], int max) {
	int n = 0;
	for (int i = 0; i < a->m.nif && n < max; i++)
		if (strcmp(a->m.ifs[i].name, "lo"))
			snprintf(opts[n++], MODEL_VALUE, "%s", a->m.ifs[i].name);
	return n;
}

static int pf_pair(char *line, size_t size, size_t *n, char sep,
                   const char *key, const char *value) {
	if (*n >= size)
		return -1;
	int w = snprintf(line + *n, size - *n, "%c%s%c%s", sep, key, sep, value);
	if (w < 0 || (size_t)w >= size - *n) {
		*n = size;
		return -1;
	}
	*n += (size_t)w;
	return 0;
}

static int pf_control(const char *s) {
	for (; *s; s++)
		if ((unsigned char)*s < 0x20 || *s == 0x7f)
			return 1;
	return 0;
}

static int pf_base_line(struct app *a, char *line, size_t size) {
	struct draft *d = &a->prof.d;
	size_t n = (size_t)snprintf(line, size, "base\nset\n%s", d->target);
	for (int i = 0; i < d->n; i++) {
		char raw[MODEL_VALUE], text[PROF_MSG];
		if (!strcmp(d->kv[i].value, "-") || pf_dropped(d, d->kv[i].key))
			continue;
		if (proto_decode(d->kv[i].value, raw, sizeof(raw)) < 0 ||
		    pf_control(raw)) {
			snprintf(d->err_key, sizeof(d->err_key), "%s", d->kv[i].key);
			snprintf(d->err, sizeof(d->err), "a control character");
			snprintf(text, sizeof(text),
			         "not saved: %s has a control character", d->kv[i].key);
			pf_msg(a, 1, text);
			explicit_bzero(raw, sizeof(raw));
			return -1;
		}
		int r = pf_pair(line, size, &n, '\n', d->kv[i].key, raw);
		explicit_bzero(raw, sizeof(raw));
		if (r < 0) {
			pf_msg(a, 1, "the base does not fit in a line");
			return -1;
		}
	}
	return 0;
}

static void pf_save_base(struct app *a, struct acts *out) {
	static char line[PROTO_LINE];
	if (pf_base_line(a, line, sizeof(line)) < 0) {
		explicit_bzero(line, sizeof(line));
		return;
	}
	if (!a->askpass) {
		char text[PROF_MSG];
		for (char *c = line; *c; c++)
			if (*c == '\n')
				*c = ' ';
		snprintf(text, sizeof(text),
		         "no credentials window in this session: run icelink %.180s "
		         "in a terminal",
		         line);
		pf_msg(a, 1, text);
		explicit_bzero(line, sizeof(line));
		return;
	}
	if (out->n < APP_ACTS) {
		struct act *x = &out->a[out->n++];
		memset(x, 0, sizeof(*x));
		x->kind = ACT_SUDO;
		snprintf(x->line, sizeof(x->line), "%s", line);
	}
	explicit_bzero(line, sizeof(line));
	a->sudo_busy = 1;
	a->sudo_for = SEC_PROFILES;
	pf_msg(a, 0, "asking for root to save the base");
}

static void pf_save(struct app *a, struct acts *out) {
	struct draft *d = &a->prof.d;
	static char line[PROTO_LINE];
	char enc[3 * PROF_PASS + 1];
	size_t n;
	int r = 0;
	d->err_key[0] = d->err[0] = '\0';
	if (d->is_base) {
		pf_save_base(a, out);
		return;
	}
	if (d->is_new)
		n = (size_t)snprintf(line, sizeof(line), "PROFILE-NEW");
	else
		n = (size_t)snprintf(line, sizeof(line), "PROFILE-SET %s", d->target);
	for (int i = 0; i < d->n && !r; i++) {
		const struct m_key *k = model_key(&a->m, "profile", d->kv[i].key);
		if (!strcmp(d->kv[i].value, "-") || (k && pf_secret(k)) ||
		    pf_dropped(d, d->kv[i].key))
			continue;
		r = pf_pair(line, sizeof(line), &n, ' ', d->kv[i].key, d->kv[i].value);
	}
	if (!r && d->pass_set &&
	    proto_encode(d->pass, (size_t)d->passlen, enc, sizeof(enc)) >= 0)
		r = pf_pair(line, sizeof(line), &n, ' ', "passphrase", enc);
	else if (!r && d->pass_drop)
		r = pf_pair(line, sizeof(line), &n, ' ', "passphrase", "-");
	explicit_bzero(enc, sizeof(enc));
	if (r < 0) {
		pf_msg(a, 1, "the profile does not fit in a line");
		explicit_bzero(line, sizeof(line));
		return;
	}
	app_send(out, d->is_new ? REQ_NEW : REQ_SAVE, line);
	if (out->n)
		out->a[out->n - 1].secret = d->pass_set;
	explicit_bzero(line, sizeof(line));
}

static int pf_text_key(const struct key *k, char *text, int *len, int max) {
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

static int pf_moves(const struct key *k) {
	if (k->mods & ~MOD_SHIFT)
		return 0;
	if (k->code == 'j' || k->code == KEY_DOWN)
		return 1;
	if (k->code == 'k' || k->code == KEY_UP)
		return -1;
	return 0;
}

static void pf_clamp(int *v, int n) {
	if (*v >= n)
		*v = n - 1;
	if (*v < 0)
		*v = 0;
}

static void pf_begin_text(struct draft *d, const struct m_key *k) {
	d->mode = EM_TEXT;
	d->show = 0;
	if (pf_secret(k)) {
		d->len = 0;
		d->text[0] = '\0';
		return;
	}
	const char *v = profiles_value(d, k->name);
	int len = strcmp(v, "-") ? proto_decode(v, d->text, sizeof(d->text)) : 0;
	d->len = len < 0 ? 0 : len;
	d->text[d->len] = '\0';
}

static void pf_fingerprint(struct app *a, struct acts *out) {
	char iface[MODEL_NAME], line[PROTO_LINE];
	const char *v = profiles_value(&a->prof.d, "interface");
	if (proto_decode(v, iface, sizeof(iface)) < 0 || !strcmp(iface, "*") ||
	    !strcmp(iface, "-")) {
		pf_msg(a, 1, "the fingerprint needs one interface");
		return;
	}
	snprintf(line, sizeof(line), "FINGERPRINT %s", iface);
	app_send(out, REQ_FINGERPRINT, line);
}

static void pf_pick(struct app *a, const struct erow *r, const char *opt);

int profiles_choice(const struct app *a, const struct erow *r,
                    char (*opts)[MODEL_VALUE], int n) {
	if (r->kind == ER_ADD)
		return a->prof.d.choice < n ? a->prof.d.choice : -1;
	const char *v = profiles_value(&a->prof.d, r->key);
	char raw[MODEL_VALUE];
	const char *want = OPT_UNSET;
	if (pf_secret(r->k) && a->prof.d.pass_set)
		return -1;
	if (!strcmp(v, "*")) {
		want = "*";
	} else if (strcmp(v, "-")) {
		int len = proto_decode(v, raw, sizeof(raw));
		if (len < 0)
			return -1;
		raw[len] = '\0';
		want = raw;
	}
	for (int i = 0; i < n; i++)
		if (!strcmp(opts[i], want))
			return i;
	return -1;
}

static void pf_step(struct app *a, const struct erow *r, int delta, int wrap) {
	struct draft *d = &a->prof.d;
	char opts[PROF_OPTIONS][MODEL_VALUE];
	int n = profiles_options(a, r, opts, PROF_OPTIONS), idx[PROF_OPTIONS];
	int m = 0, pos = -1, cur = profiles_choice(a, r, opts, n);
	for (int i = 0; i < n; i++) {
		if (!strcmp(opts[i], OPT_OTHER))
			continue;
		if (i == cur)
			pos = m;
		idx[m++] = i;
	}
	if (!m)
		return;
	if (pos < 0)
		pos = delta > 0 ? -1 : m;
	pos += delta;
	if (wrap)
		pos = (pos % m + m) % m;
	pf_clamp(&pos, m);
	if (r->kind == ER_ADD)
		d->choice = idx[pos];
	else
		pf_pick(a, r, opts[idx[pos]]);
}

static void pf_enter_row(struct app *a, const struct erow *r,
                         struct acts *out) {
	struct draft *d = &a->prof.d;
	if (r->kind == ER_ADD) {
		char opts[PROF_OPTIONS][MODEL_VALUE];
		int n = profiles_options(a, r, opts, PROF_OPTIONS);
		if (n) {
			pf_clamp(&d->choice, n);
			pf_pick(a, r, opts[d->choice]);
			d->choice = 0;
		}
		return;
	}
	if (!strcmp(r->k->name, "fingerprint")) {
		pf_fingerprint(a, out);
		return;
	}
	if (profiles_listed(r)) {
		char opts[PROF_OPTIONS][MODEL_VALUE];
		int n = profiles_options(a, r, opts, PROF_OPTIONS);
		int cur = profiles_choice(a, r, opts, n);
		d->choice = cur < 0 ? 0 : cur;
		d->mode = n ? EM_LIST : EM_NONE;
		return;
	}
	if (pf_secret(r->k) || !strcmp(r->k->values, "-")) {
		pf_begin_text(d, r->k);
		return;
	}
	if (profiles_binary(r->k)) {
		pf_flip(d, r->k);
		return;
	}
	if (strcmp(r->k->free, "-"))
		pf_pick(a, r, OPT_OTHER);
	else
		pf_step(a, r, 1, 1);
}

static void pf_commit_text(struct draft *d, const struct m_key *k) {
	if (pf_secret(k)) {
		memcpy(d->pass, d->text, (size_t)d->len + 1);
		d->passlen = d->len;
		d->pass_set = d->len > 0;
		d->pass_drop = 0;
	} else if (!d->len) {
		pf_set(d, k->name, "-");
	} else {
		char enc[MODEL_VALUE];
		if (proto_encode(d->text, (size_t)d->len, enc, sizeof(enc)) >= 0)
			pf_set(d, k->name, enc);
	}
	explicit_bzero(d->text, sizeof(d->text));
	d->len = 0;
	d->mode = EM_NONE;
}

static void pf_fit_vendor(struct app *a) {
	struct draft *d = &a->prof.d;
	char dev[MODEL_NAME], ven[MODEL_NAME], text[PROF_MSG];
	pf_raw(profiles_value(d, "mac-device"), dev, sizeof(dev));
	pf_raw(profiles_value(d, "mac-vendor"), ven, sizeof(ven));
	const struct m_vendor *v = model_vendor(&a->m, ven);
	if (!strcmp(dev, "-") || !v || model_vendor_makes(v, dev))
		return;
	pf_set(d, "mac-vendor", "-");
	snprintf(text, sizeof(text), "%s makes no %s: mac-vendor unset", ven, dev);
	pf_msg(a, 0, text);
}

static void pf_pick(struct app *a, const struct erow *r, const char *opt) {
	struct draft *d = &a->prof.d;
	if (r->kind == ER_ADD) {
		pf_add_extra(d, opt);
		d->mode = EM_NONE;
		return;
	}
	if (!strcmp(opt, OPT_OTHER)) {
		pf_begin_text(d, r->k);
		d->len = 0;
		d->text[0] = '\0';
		return;
	}
	if (!strcmp(opt, OPT_UNSET)) {
		if (pf_secret(r->k)) {
			d->pass_drop = strcmp(pf_orig(d, r->k->name), "-") != 0;
			d->pass_set = 0;
			explicit_bzero(d->pass, sizeof(d->pass));
		}
		pf_set(d, r->k->name, "-");
	} else {
		char enc[MODEL_VALUE];
		if (proto_encode(opt, strlen(opt), enc, sizeof(enc)) >= 0)
			pf_set(d, r->k->name, !strcmp(opt, "*") ? "*" : enc);
	}
	d->mode = EM_NONE;
	if (!strcmp(r->k->name, "mac-device"))
		pf_fit_vendor(a);
}

static void pf_close_list(struct draft *d) {
	if (d->mode != EM_LIST)
		return;
	d->mode = EM_NONE;
	d->choice = 0;
}

static void pf_editor_key(struct app *a, const struct key *k,
                          struct acts *out) {
	struct draft *d = &a->prof.d;
	struct erow rows[MODEL_KEYS + 1];
	int n = profiles_erows(a, rows, MODEL_KEYS + 1);
	if (!d->loaded || d->broken) {
		if (k->type != KEY_RELEASE && k->code == KEY_ESC) {
			pf_draft_close(d);
			a->prof.msg[0] = '\0';
		}
		return;
	}
	pf_clamp(&d->row, n);
	const struct erow *r = n ? &rows[d->row] : NULL;
	if (d->mode == EM_TEXT && r && r->kind == ER_KEY) {
		if (k->code == 'r' && k->mods == MOD_CTRL) {
			d->show = k->type != KEY_RELEASE;
			return;
		}
		if (k->type == KEY_RELEASE)
			return;
		if (k->code == KEY_ESC) {
			explicit_bzero(d->text, sizeof(d->text));
			d->len = 0;
			d->mode = EM_NONE;
		} else if (k->code == KEY_ENTER) {
			pf_commit_text(d, r->k);
		} else {
			pf_text_key(k, d->text, &d->len,
			            pf_secret(r->k) ? PROF_PASS : MODEL_VALUE / 3);
		}
		return;
	}
	if (k->type == KEY_RELEASE)
		return;
	if (d->mode == EM_LIST && r && profiles_listed(r)) {
		char opts[PROF_OPTIONS][MODEL_VALUE];
		int no = profiles_options(a, r, opts, PROF_OPTIONS), mv = pf_moves(k);
		if (mv) {
			d->choice += mv;
			pf_clamp(&d->choice, no);
		} else if (k->code == KEY_ESC) {
			pf_close_list(d);
		} else if (k->code == KEY_ENTER && no) {
			pf_clamp(&d->choice, no);
			int c = d->choice;
			pf_close_list(d);
			pf_pick(a, r, opts[c]);
		}
		return;
	}
	pf_close_list(d);
	if (k->code == 's' && k->mods == MOD_CTRL) {
		d->warned = 0;
		if (a->sudo_busy)
			pf_msg(a, 0, "still asking for root");
		else if (!profiles_dirty(d))
			pf_msg(a, 0, "nothing to save");
		else
			pf_save(a, out);
		return;
	}
	if (k->code == KEY_ESC && !k->mods) {
		if (profiles_dirty(d) && !d->warned) {
			d->warned = 1;
			pf_msg(a, 1,
			       "unsaved changes: Esc again drops them, Ctrl+S "
			       "saves them");
			return;
		}
		pf_draft_close(d);
		a->prof.msg[0] = '\0';
		return;
	}
	d->warned = 0;
	int mv = pf_moves(k);
	int side = k->mods ? 0
	           : k->code == 'h' || k->code == KEY_LEFT  ? -1
	           : k->code == 'l' || k->code == KEY_RIGHT ? 1
	                                                    : 0;
	if (mv) {
		d->row += mv;
		pf_clamp(&d->row, n);
	} else if (side && r && r->kind == ER_KEY && profiles_binary(r->k)) {
		pf_flip(d, r->k);
	} else if (side && r &&
	           (r->kind == ER_ADD || profiles_listed(r) ||
	            (strcmp(r->k->values, "-") && !pf_secret(r->k)))) {
		pf_step(a, r, side, 0);
	} else if (k->code == KEY_ENTER && r) {
		pf_enter_row(a, r, out);
	} else if ((k->code == KEY_DELETE || k->code == KEY_BACKSPACE) && r &&
	           r->kind == ER_KEY && !r->k->required) {
		pf_pick(a, r, OPT_UNSET);
	}
}

static void pf_focus(struct app *a, const struct prow *rows, int n, int i) {
	if (i < 0 || i >= n)
		return;
	snprintf(a->prof.cur, sizeof(a->prof.cur), "%s", rows[i].key);
	a->prof.row = i;
}

static const char *pf_text_of(const char *name) {
	if (strlen(name) > 4 && strspn(name, "0123456789") == 3 && name[3] == '-')
		return name + 4;
	return name;
}

static void pf_field_key(struct app *a, const struct prow *r,
                         const struct key *k, struct acts *out) {
	struct profview *v = &a->prof;
	char line[PROTO_LINE], enc[3 * PROF_TEXT + 1];
	if (k->type == KEY_RELEASE)
		return;
	if (v->field == PF_NEW) {
		char opts[MODEL_IFACES][MODEL_VALUE];
		int no = pf_ifaces(a, opts, MODEL_IFACES);
		int mv = pf_moves(k);
		if (mv) {
			v->choice += mv;
			pf_clamp(&v->choice, no);
		} else if (k->code == KEY_ESC) {
			v->field = PF_NONE;
		} else if (k->code == KEY_ENTER && no) {
			pf_clamp(&v->choice, no);
			v->field = PF_NONE;
			pf_new_draft(a, opts[v->choice]);
		}
		return;
	}
	if (k->code == KEY_ESC) {
		v->field = PF_NONE;
		return;
	}
	if (k->code == KEY_ENTER) {
		const char *name = a->m.profs[r->ref].name;
		if (!v->len) {
			pf_msg(a, 1,
			       v->field == PF_RENAME ? "a name needs text"
			                             : "a number from 1 to 999");
			return;
		}
		if (v->field == PF_RENAME &&
		    proto_encode(v->text, (size_t)v->len, enc, sizeof(enc)) >= 0)
			snprintf(line, sizeof(line), "PROFILE-RENAME %s %s", name, enc);
		else
			snprintf(line, sizeof(line), "PROFILE-ORDER %s %s", name, v->text);
		app_send(out, REQ_RENAME, line);
		v->field = PF_NONE;
		return;
	}
	if (v->field == PF_ORDER && k->code < 0x80 &&
	    (k->code < '0' || k->code > '9') && k->code != KEY_BACKSPACE)
		return;
	pf_text_key(k, v->text, &v->len, v->field == PF_ORDER ? 3 : PROF_TEXT - 4);
}

static void pf_delete(struct app *a, const struct prow *r, struct acts *out) {
	struct profview *v = &a->prof;
	char line[PROTO_LINE], text[PROF_MSG];
	const char *name = a->m.profs[r->ref].name;
	if (strcmp(v->armed, r->key)) {
		snprintf(v->armed, sizeof(v->armed), "%s", r->key);
		snprintf(text, sizeof(text), "x again deletes %s", name);
		pf_msg(a, 1, text);
		return;
	}
	v->armed[0] = '\0';
	int act = profiles_active(&a->m, name);
	if (act >= 0) {
		snprintf(line, sizeof(line), "DISCONNECT %s", a->m.ifs[act].name);
		app_send(out, REQ_OTHER, line);
	}
	snprintf(line, sizeof(line), "PROFILE-DELETE %s", name);
	app_send(out, REQ_DELETE, line);
	a->prof.msg[0] = '\0';
}

void profiles_key(struct app *a, const struct key *k, int64_t now,
                  struct acts *out) {
	(void)now;
	struct profview *v = &a->prof;
	if (v->d.on) {
		pf_editor_key(a, k, out);
		return;
	}
	struct prow rows[PROF_ROWS];
	int n = profiles_list(a, rows, PROF_ROWS);
	int cur = profiles_cursor(a, rows, n);
	const struct prow *r = cur >= 0 ? &rows[cur] : NULL;
	if (v->field != PF_NONE) {
		if (v->field == PF_NEW || (r && r->kind == PR_PROFILE))
			pf_field_key(a, r, k, out);
		else
			v->field = PF_NONE;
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
	int profile = r && r->kind == PR_PROFILE;
	int mv = pf_moves(k);
	if ((c == 'J' && !(k->mods & ~MOD_SHIFT)) ||
	    (c == 'j' && k->mods == MOD_SHIFT))
		mv = 2;
	if ((c == 'K' && !(k->mods & ~MOD_SHIFT)) ||
	    (c == 'k' && k->mods == MOD_SHIFT))
		mv = -2;
	if (mv == 1 || mv == -1) {
		pf_focus(a, rows, n, cur + mv);
		return;
	}
	if (k->mods & ~MOD_SHIFT)
		return;
	char line[PROTO_LINE];
	if (mv && profile) {
		snprintf(line, sizeof(line), "PROFILE-ORDER %s %s",
		         a->m.profs[r->ref].name, mv > 0 ? "down" : "up");
		app_send(out, REQ_RENAME, line);
	} else if (c == KEY_ENTER && r) {
		pf_open_editor(a, r, out);
	} else if (c == 'n') {
		pf_new(a, out);
	} else if (c == 'x' && profile) {
		pf_delete(a, r, out);
	} else if (c == 'r' && profile) {
		v->field = PF_RENAME;
		snprintf(v->text, sizeof(v->text), "%s",
		         pf_text_of(a->m.profs[r->ref].name));
		v->len = (int)strlen(v->text);
	} else if (c == 'm' && profile) {
		v->field = PF_ORDER;
		v->text[0] = '\0';
		v->len = 0;
	}
}

void profiles_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
                    struct acts *out) {
	struct profview *v = &a->prof;
	struct key enter = {.code = KEY_ENTER, .type = KEY_PRESS};
	if (kind == ZONE_REVEAL && v->d.on) {
		v->d.show = !v->d.show;
		return;
	}
	if (kind == ZONE_OPTION && ref >= 0 && v->field == PF_NEW) {
		v->choice = ref;
		profiles_key(a, &enter, now, out);
		return;
	}
	if (v->d.on && v->field == PF_NONE && ref >= 0 &&
	    (kind == ZONE_OPTION || kind == ZONE_NODE || kind == ZONE_TOGGLE)) {
		struct draft *d = &v->d;
		struct erow rows[MODEL_KEYS + 1];
		int n = profiles_erows(a, rows, MODEL_KEYS + 1);
		int row = kind == ZONE_OPTION ? ref / PROF_OPTIONS : ref;
		if (!d->loaded || d->broken || row >= n)
			return;
		if (d->mode == EM_TEXT && d->row < n && rows[d->row].kind == ER_KEY)
			pf_commit_text(d, rows[d->row].k);
		pf_close_list(d);
		d->row = row;
		d->warned = 0;
		const struct erow *r = &rows[row];
		if (kind == ZONE_OPTION) {
			char opts[PROF_OPTIONS][MODEL_VALUE];
			int no = profiles_options(a, r, opts, PROF_OPTIONS);
			if (ref % PROF_OPTIONS < no)
				pf_pick(a, r, opts[ref % PROF_OPTIONS]);
		} else if (kind == ZONE_TOGGLE || profiles_listed(r) ||
		           (r->kind == ER_KEY && !strcmp(r->k->values, "-"))) {
			profiles_key(a, &enter, now, out);
		}
		return;
	}
	if ((kind != ZONE_NODE && kind != ZONE_TOGGLE) || v->field != PF_NONE ||
	    v->d.on)
		return;
	struct prow rows[PROF_ROWS];
	int n = profiles_list(a, rows, PROF_ROWS);
	if (ref < 0 || ref >= n)
		return;
	if (!strcmp(v->cur, rows[ref].key)) {
		profiles_key(a, &enter, now, out);
		return;
	}
	pf_focus(a, rows, n, ref);
}

void profiles_open(struct app *a, int64_t now, struct acts *out) {
	(void)now;
	a->prof.msg[0] = '\0';
	a->prof.field = PF_NONE;
	if (a->goto_profile[0]) {
		snprintf(a->prof.cur, sizeof(a->prof.cur), "p:%s", a->goto_profile);
		a->goto_profile[0] = '\0';
	}
	app_send(out, REQ_PROFILES, "PROFILES");
	app_send(out, REQ_BASE, "BASE");
}

static void pf_renamed(struct app *a) {
	struct profview *v = &a->prof;
	for (int i = 0; i < a->m.nren; i++) {
		const struct m_rename *r = &a->m.ren[i];
		if (!strncmp(v->cur, "p:", 2) && !strcmp(v->cur + 2, r->from))
			snprintf(v->cur, sizeof(v->cur), "p:%s", r->to);
		if (v->d.on && !v->d.is_base && !strcmp(v->d.target, r->from))
			snprintf(v->d.target, sizeof(v->d.target), "%s", r->to);
	}
	a->m.nren = 0;
}

static void pf_error(struct app *a) {
	struct draft *d = &a->prof.d;
	const char *e = a->m.error;
	if (d->on && !strncmp(e, "key ", 4)) {
		size_t n = strcspn(e + 4, " ");
		snprintf(d->err_key, sizeof(d->err_key), "%.*s", (int)n, e + 4);
		snprintf(d->err, sizeof(d->err), "%s", e + 4 + n + (e[4 + n] == ' '));
		pf_msg(a, 1, "not saved: see the marked row");
		return;
	}
	pf_msg(a, 1, e);
}

void profiles_changed(struct app *a, int changed, struct acts *out) {
	struct model *m = &a->m;
	struct draft *d = &a->prof.d;
	char line[PROTO_LINE];
	if (changed & MODEL_RENAMED)
		pf_renamed(a);
	if (changed & MODEL_PROFILES_STALE) {
		app_send(out, REQ_PROFILES, "PROFILES");
		app_send(out, REQ_BASE, "BASE");
	}
	if ((changed & MODEL_DETAIL) && d->on && !d->is_base &&
	    !strcmp(m->detail.name, d->target) && !profiles_dirty(d)) {
		struct m_detail x = m->detail;
		pf_load(d, &x);
	}
	if ((changed & MODEL_BASE_CHANGED) && d->on && d->is_base &&
	    !profiles_dirty(d))
		for (int i = 0; i < m->nbase; i++)
			if (!strcmp(m->bases[i].name, d->target))
				pf_load(d, &m->bases[i]);
	if ((changed & MODEL_SAVED) && d->on && !d->is_base) {
		if (d->is_new && m->created[0]) {
			snprintf(d->target, sizeof(d->target), "%s", m->created);
			snprintf(a->prof.cur, sizeof(a->prof.cur), "p:%s", m->created);
		}
		d->is_new = d->pass_set = d->pass_drop = d->nextra = 0;
		explicit_bzero(d->pass, sizeof(d->pass));
		d->n = d->norig = d->loaded = 0;
		d->err_key[0] = d->err[0] = '\0';
		snprintf(line, sizeof(line), "PROFILE %s", d->target);
		app_send(out, REQ_PROFILE, line);
		pf_msg(a, 0, "saved");
	}
	if ((changed & MODEL_FINGERPRINT) && d->on && m->fingerprint[0])
		pf_set(d, "fingerprint", m->fingerprint);
	if (changed & MODEL_FAILED) {
		enum req r = m->answered;
		if (r == REQ_SAVE || r == REQ_NEW || r == REQ_RENAME ||
		    r == REQ_DELETE || r == REQ_FINGERPRINT)
			pf_error(a);
	}
}

void profiles_sudo_done(struct app *a, int status, const char *text,
                        struct acts *out) {
	struct draft *d = &a->prof.d;
	char first[PROF_MSG];
	size_t n = strcspn(text, "\n");
	snprintf(first, sizeof(first), "%.*s", (int)n, text);
	a->sudo_busy = 0;
	if (status == 0) {
		if (d->on && d->is_base) {
			d->norig = d->n;
			memcpy(d->orig, d->kv, (size_t)d->n * sizeof(*d->kv));
		}
		pf_msg(a, 0, "saved");
	} else {
		if (d->on && d->is_base && !strncmp(first, "icelink: key ", 13)) {
			snprintf(a->m.error, sizeof(a->m.error), "%.120s", first + 9);
			pf_error(a);
		} else {
			pf_msg(a, 1, first[0] ? first : "the base was not saved");
		}
	}
	app_send(out, REQ_BASE, "BASE");
}
