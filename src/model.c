#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/blueice.h>

void model_init(struct model *m) { memset(m, 0, sizeof(*m)); }

void model_sent(struct model *m, enum req r) {
	if (r == REQ_NEW || r == REQ_SAVE)
		m->created[0] = '\0';
	if (m->npending < MODEL_PENDING)
		m->pending[m->npending++] = r;
}

static enum req model_done(struct model *m) {
	if (!m->npending)
		return REQ_OTHER;
	enum req r = m->pending[0];
	memmove(m->pending, m->pending + 1,
	        (size_t)(m->npending - 1) * sizeof(*m->pending));
	m->npending--;
	return r;
}

static enum req model_head(const struct model *m) {
	return m->npending ? m->pending[0] : REQ_OTHER;
}

static void field(const char *line, const char *key, char *out, size_t size) {
	if (proto_field(line, 2, key, out, size) < 0)
		snprintf(out, size, "-");
}

static int model_num(const char *line, const char *key, int none) {
	char v[MODEL_NAME], *end;
	if (proto_field(line, 2, key, v, sizeof(v)) < 0)
		return none;
	long n = strtol(v, &end, 10);
	return end == v || *end || n < -100000 || n > 100000000 ? none : (int)n;
}

static int model_stage_iface(struct model *m, const char *line) {
	if (model_head(m) != REQ_STATUS || m->nstage == MODEL_IFACES)
		return 0;
	struct m_iface *f = &m->stage[m->nstage];
	memset(f, 0, sizeof(*f));
	if (proto_word(line, 1, f->name, sizeof(f->name)) < 0)
		return 0;
	field(line, "state", f->state, sizeof(f->state));
	field(line, "profile", f->profile, sizeof(f->profile));
	field(line, "address", f->address, sizeof(f->address));
	field(line, "ssid", f->ssid, sizeof(f->ssid));
	field(line, "bssid", f->bssid, sizeof(f->bssid));
	field(line, "trusted", f->trusted, sizeof(f->trusted));
	field(line, "radio", f->radio, sizeof(f->radio));
	field(line, "kind", f->kind, sizeof(f->kind));
	field(line, "mac", f->mac, sizeof(f->mac));
	field(line, "mac-kind", f->mac_kind, sizeof(f->mac_kind));
	field(line, "mac-vendor", f->mac_vendor, sizeof(f->mac_vendor));
	field(line, "security", f->security, sizeof(f->security));
	field(line, "gateway", f->gateway, sizeof(f->gateway));
	field(line, "dns", f->dns, sizeof(f->dns));
	field(line, "tor", f->tor, sizeof(f->tor));
	field(line, "tor-bridge", f->tor_bridge, sizeof(f->tor_bridge));
	field(line, "tor-from", f->tor_from, sizeof(f->tor_from));
	field(line, "base-tor", f->base_tor, sizeof(f->base_tor));
	field(line, "base-mac", f->base_mac, sizeof(f->base_mac));
	field(line, "base-mac-vendor", f->base_mac_vendor,
	      sizeof(f->base_mac_vendor));
	field(line, "ssid-safe", f->ssid_safe, sizeof(f->ssid_safe));
	field(line, "ssid-marks", f->ssid_marks, sizeof(f->ssid_marks));
	field(line, "mac-device", f->mac_device, sizeof(f->mac_device));
	field(line, "base-mac-device", f->base_mac_device,
	      sizeof(f->base_mac_device));
	f->signal = model_num(line, "signal", 0);
	f->bars = model_num(line, "bars", -1);
	f->channel = model_num(line, "channel", 0);
	f->up = model_num(line, "up", -1);
	f->lease = model_num(line, "lease", -1);
	f->tor_progress = model_num(line, "tor-progress", -1);
	char scanning[MODEL_NAME];
	field(line, "scanning", scanning, sizeof(scanning));
	f->scanning = !strcmp(scanning, "yes");
	if (f->bars > 4)
		f->bars = 4;
	m->nstage++;
	return 0;
}

static int model_stage_scan(struct model *m, const char *line) {
	if (model_head(m) != REQ_NETWORKS || m->nstage_scans == MODEL_IFACES)
		return 0;
	struct m_scan *sc = &m->stage_scan[m->nstage_scans];
	char age[MODEL_NAME];
	if (proto_word(line, 1, sc->iface, sizeof(sc->iface)) < 0 ||
	    proto_field(line, 2, "age", age, sizeof(age)) < 0)
		return 0;
	char *end;
	sc->age = strtol(age, &end, 10);
	if (*end || sc->age < 0)
		sc->age = -1;
	m->nstage_scans++;
	return 0;
}

static int number(const char *line, const char *key) {
	char v[MODEL_NAME];
	if (proto_field(line, 2, key, v, sizeof(v)) < 0)
		return 0;
	return (int)strtol(v, NULL, 10);
}

static int model_stage_net(struct model *m, const char *line) {
	if (model_head(m) != REQ_NETWORKS || m->nstage_nets == MODEL_NETS)
		return 0;
	struct m_net *n = &m->nstage_net[m->nstage_nets];
	memset(n, 0, sizeof(*n));
	if (proto_word(line, 1, n->iface, sizeof(n->iface)) < 0)
		return 0;
	field(line, "ssid", n->ssid, sizeof(n->ssid));
	field(line, "bssid", n->bssid, sizeof(n->bssid));
	field(line, "security", n->security, sizeof(n->security));
	field(line, "profile", n->profile, sizeof(n->profile));
	field(line, "ssid-safe", n->ssid_safe, sizeof(n->ssid_safe));
	field(line, "ssid-marks", n->ssid_marks, sizeof(n->ssid_marks));
	char hidden[MODEL_NAME];
	field(line, "hidden", hidden, sizeof(hidden));
	n->hidden = !strcmp(hidden, "yes");
	n->freq = number(line, "freq");
	n->signal = number(line, "signal");
	m->nstage_nets++;
	return 0;
}

static void model_prof(struct m_prof *p, const char *line) {
	memset(p, 0, sizeof(*p));
	proto_word(line, 1, p->name, sizeof(p->name));
	char word[MODEL_NAME];
	if (proto_word(line, 2, word, sizeof(word)) == 0 &&
	    !strcmp(word, "invalid")) {
		p->invalid = 1;
		if (proto_field(line, 3, "key", p->errkey, sizeof(p->errkey)) < 0)
			snprintf(p->errkey, sizeof(p->errkey), "-");
		const char *why = proto_after(line, 3);
		snprintf(p->error, sizeof(p->error), "%s", why ? why : "");
		return;
	}
	field(line, "interface", p->iface, sizeof(p->iface));
	field(line, "ssid", p->ssid, sizeof(p->ssid));
	field(line, "security", p->security, sizeof(p->security));
	field(line, "mac", p->mac, sizeof(p->mac));
	field(line, "tor", p->tor, sizeof(p->tor));
	field(line, "autoconnect", p->autoconnect, sizeof(p->autoconnect));
	field(line, "trusted", p->trusted, sizeof(p->trusted));
	field(line, "mac-device", p->mac_device, sizeof(p->mac_device));
	field(line, "mac-vendor", p->mac_vendor, sizeof(p->mac_vendor));
}

void model_detail_line(struct m_detail *d, const char *line) {
	char key[MODEL_NAME];
	memset(d, 0, sizeof(*d));
	proto_word(line, 1, d->name, sizeof(d->name));
	int from = 2;
	if (proto_word(line, 2, key, sizeof(key)) == 0 && !strcmp(key, "invalid")) {
		d->invalid = 1;
		if (proto_field(line, 3, "key", d->errkey, sizeof(d->errkey)) < 0)
			snprintf(d->errkey, sizeof(d->errkey), "-");
		const char *why = proto_after(line, 3);
		snprintf(d->error, sizeof(d->error), "%s", why ? why : "");
		from = 5;
	}
	for (int w = from; d->n < MODEL_KV; w += 2) {
		struct m_kv *kv = &d->kv[d->n];
		if (proto_word(line, w, kv->key, sizeof(kv->key)) < 0 ||
		    !strcmp(kv->key, "--") ||
		    proto_word(line, w + 1, kv->value, sizeof(kv->value)) < 0)
			break;
		d->n++;
	}
}

static int model_profile_line(struct model *m, const char *line) {
	enum req r = model_head(m);
	if (r == REQ_NEW || r == REQ_SAVE)
		proto_word(line, 1, m->created, sizeof(m->created));
	if (r == REQ_PROFILES && m->nstage_profs < MODEL_PROFILES)
		model_prof(&m->stage_prof[m->nstage_profs++], line);
	if (r == REQ_PROFILE || r == REQ_NEW || r == REQ_SAVE) {
		model_detail_line(&m->stage_detail, line);
		m->has_stage_detail = 1;
	}
	return 0;
}

static int model_key_line(struct model *m, const char *line) {
	if (model_head(m) != REQ_KEYS || m->nstage_keys == MODEL_KEYS)
		return 0;
	struct m_key *k = &m->stage_key[m->nstage_keys];
	char req[MODEL_NAME];
	memset(k, 0, sizeof(*k));
	if (proto_word(line, 1, k->name, sizeof(k->name)) < 0)
		return 0;
	field(line, "file", k->file, sizeof(k->file));
	field(line, "required", req, sizeof(req));
	field(line, "values", k->values, sizeof(k->values));
	field(line, "free", k->free, sizeof(k->free));
	k->required = !strcmp(req, "yes");
	m->nstage_keys++;
	return 0;
}

static int model_base_line(struct model *m, const char *line) {
	if (model_head(m) != REQ_BASE || m->nstage_bases == MODEL_BASES)
		return 0;
	model_detail_line(&m->stage_base[m->nstage_bases++], line);
	return 0;
}

static int model_vendor_line(struct model *m, const char *line) {
	if (model_head(m) != REQ_VENDORS || m->nstage_vendors == MODEL_VENDORS)
		return 0;
	struct m_vendor *v = &m->stage_vendor[m->nstage_vendors];
	memset(v, 0, sizeof(*v));
	if (proto_word(line, 1, v->name, sizeof(v->name)) < 0)
		return 0;
	field(line, "devices", v->devices, sizeof(v->devices));
	v->prefixes = model_num(line, "prefixes", 0);
	m->nstage_vendors++;
	return 0;
}

static int model_vendor_cmp(const void *x, const void *y) {
	return strcmp(((const struct m_vendor *)x)->name,
	              ((const struct m_vendor *)y)->name);
}

static int model_renamed(struct model *m, const char *line, int from) {
	if (m->nren == MODEL_RENAMES)
		memmove(m->ren, m->ren + 1, (MODEL_RENAMES - 1) * sizeof(*m->ren));
	else
		m->nren++;
	struct m_rename *r = &m->ren[m->nren - 1];
	if (proto_word(line, from, r->from, sizeof(r->from)) < 0 ||
	    proto_word(line, from + 1, r->to, sizeof(r->to)) < 0) {
		m->nren--;
		return 0;
	}
	return MODEL_RENAMED;
}

static int model_find_alert(const struct model *m, unsigned id) {
	for (int i = 0; i < m->nal; i++)
		if (m->al[i].id == id)
			return i;
	return -1;
}

static int model_alert(struct model *m, const char *line) {
	struct blueice_parsed b;
	struct m_alert a = {0};
	char word[MODEL_NAME];
	if (proto_word(line, 1, word, sizeof(word)) < 0)
		return 0;
	char *end;
	unsigned long id = strtoul(word, &end, 10);
	if (*end || !id || id > 0xffffffffUL ||
	    proto_word(line, 2, a.profile, sizeof(a.profile)) < 0)
		return 0;
	const char *rest = strstr(line, " alert ");
	if (!rest || blueice_alert_parse(rest + 1, &b) < 0)
		return 0;
	a.id = (unsigned)id;
	a.level = b.level;
	snprintf(a.iface, sizeof(a.iface), "%s", b.on);
	int i = model_find_alert(m, a.id);
	if (i < 0 && m->nal == MODEL_ALERTS) {
		memmove(m->al, m->al + 1, (MODEL_ALERTS - 1) * sizeof(*m->al));
		m->nal--;
	}
	m->al[i < 0 ? m->nal++ : i] = a;
	return MODEL_ALERTS_CHANGED;
}

static int model_closed(struct model *m, const char *line) {
	char word[MODEL_NAME];
	if (proto_word(line, 2, word, sizeof(word)) < 0)
		return 0;
	int i = model_find_alert(m, (unsigned)strtoul(word, NULL, 10));
	if (i < 0)
		return 0;
	memmove(m->al + i, m->al + i + 1,
	        (size_t)(m->nal - i - 1) * sizeof(*m->al));
	m->nal--;
	return MODEL_ALERTS_CHANGED;
}

static int model_answer(struct model *m, const char *line) {
	int ok = !strcmp(line, "OK");
	enum req r = model_done(m);
	int changed = 0;
	if (r == REQ_NEW && !ok)
		m->created[0] = '\0';
	if (!ok)
		snprintf(m->error, sizeof(m->error), "%s",
		         strncmp(line, "ERROR ", 6) ? line : line + 6);
	if (r == REQ_STATUS && ok) {
		memcpy(m->ifs, m->stage, (size_t)m->nstage * sizeof(*m->ifs));
		m->nif = m->nstage;
		changed |= MODEL_IFACES_CHANGED;
	}
	if (r == REQ_NETWORKS && ok) {
		memcpy(m->nets, m->nstage_net,
		       (size_t)m->nstage_nets * sizeof(*m->nets));
		m->nnet = m->nstage_nets;
		memcpy(m->scans, m->stage_scan,
		       (size_t)m->nstage_scans * sizeof(*m->scans));
		m->nscan = m->nstage_scans;
		changed |= MODEL_NETWORKS_CHANGED;
	}
	if (r == REQ_NEW && ok && m->created[0])
		changed |= MODEL_CREATED;
	if (r == REQ_PROFILES && ok) {
		memcpy(m->profs, m->stage_prof,
		       (size_t)m->nstage_profs * sizeof(*m->profs));
		m->nprof = m->nstage_profs;
		changed |= MODEL_PROFILES_CHANGED;
	}
	if ((r == REQ_PROFILE || r == REQ_NEW || r == REQ_SAVE) && ok &&
	    m->has_stage_detail) {
		m->detail = m->stage_detail;
		changed |= MODEL_DETAIL;
	}
	if ((r == REQ_NEW || r == REQ_SAVE) && ok)
		changed |= MODEL_SAVED;
	if (r == REQ_KEYS && ok) {
		memcpy(m->keys, m->stage_key,
		       (size_t)m->nstage_keys * sizeof(*m->keys));
		m->nkey = m->nstage_keys;
		changed |= MODEL_KEYS_CHANGED;
	}
	changed |= model_tor_answer(m, r, ok);
	changed |= model_rule_answer(m, r, ok);
	if (r == REQ_BASE && ok) {
		memcpy(m->bases, m->stage_base,
		       (size_t)m->nstage_bases * sizeof(*m->bases));
		m->nbase = m->nstage_bases;
		changed |= MODEL_BASE_CHANGED;
	}
	if (r == REQ_VENDORS && ok) {
		memcpy(m->vendors, m->stage_vendor,
		       (size_t)m->nstage_vendors * sizeof(*m->vendors));
		m->nvendor = m->nstage_vendors;
		qsort(m->vendors, (size_t)m->nvendor, sizeof(*m->vendors),
		      model_vendor_cmp);
		changed |= MODEL_VENDORS_CHANGED;
	}
	if (r == REQ_FINGERPRINT && ok)
		changed |= MODEL_FINGERPRINT;
	if (r == REQ_AIRPLANE && ok)
		changed |= MODEL_STATUS_STALE;
	m->nstage = m->nstage_nets = m->nstage_scans = m->nstage_profs = 0;
	m->nstage_keys = m->nstage_bases = m->has_stage_detail = 0;
	m->nstage_vendors = 0;
	m->answered = r;
	return changed | (ok ? 0 : MODEL_FAILED);
}

static int model_state(struct model *m, const char *line) {
	char name[MODEL_NAME], state[MODEL_NAME];
	if (proto_word(line, 2, name, sizeof(name)) < 0 ||
	    proto_word(line, 3, state, sizeof(state)) < 0)
		return 0;
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].name, name))
			snprintf(m->ifs[i].state, sizeof(m->ifs[i].state), "%s", state);
	return MODEL_STATUS_STALE;
}

int model_line(struct model *m, const char *line) {
	if (proto_is(line, "ALERT"))
		return model_alert(m, line);
	if (proto_is(line, "event")) {
		char word[MODEL_NAME];
		if (proto_word(line, 1, word, sizeof(word)) < 0)
			return 0;
		if (!strcmp(word, "alert-closed"))
			return model_closed(m, line);
		if (!strcmp(word, "connected") || !strcmp(word, "disconnected"))
			return MODEL_STATUS_STALE;
		if (!strcmp(word, "state"))
			return model_state(m, line);
		if (!strcmp(word, "icewall"))
			return MODEL_RULES_STALE;
		if (!strcmp(word, "profiles"))
			return MODEL_PROFILES_STALE;
		if (!strcmp(word, "renamed"))
			return model_renamed(m, line, 2);
		if (!strcmp(word, "scan") &&
		    proto_word(line, 2, m->scanned, sizeof(m->scanned)) == 0)
			return MODEL_NETWORKS_STALE;
		const char *rest = strchr(line, ' ');
		while (rest && *rest == ' ')
			rest++;
		return rest ? model_tor_event(m, word, rest) : 0;
	}
	if (proto_is(line, "iface"))
		return model_stage_iface(m, line);
	if (proto_is(line, "scan"))
		return model_stage_scan(m, line);
	if (proto_is(line, "network"))
		return model_stage_net(m, line);
	if (proto_is(line, "profile"))
		return model_profile_line(m, line);
	if (proto_is(line, "key"))
		return model_key_line(m, line);
	if (proto_is(line, "base"))
		return model_base_line(m, line);
	if (proto_is(line, "vendor"))
		return model_vendor_line(m, line);
	if (proto_is(line, "renamed"))
		return model_renamed(m, line, 1);
	if (proto_is(line, "fingerprint")) {
		if (model_head(m) == REQ_FINGERPRINT)
			proto_word(line, 1, m->fingerprint, sizeof(m->fingerprint));
		return 0;
	}
	if (proto_is(line, "OK") || proto_is(line, "ERROR"))
		return model_answer(m, line);
	if (proto_is(line, "onion") || proto_is(line, "fixed") ||
	    proto_is(line, "root") || proto_is(line, "added") ||
	    proto_is(line, "default"))
		return model_rule_line(m, model_head(m), line);
	return model_tor_line(m, model_head(m), line);
}

void model_offline(struct model *m) {
	m->online = 0;
	m->npending = 0;
	m->nstage = m->nstage_nets = m->nstage_scans = m->nstage_profs = 0;
	m->nstage_keys = m->nstage_bases = m->has_stage_detail = 0;
	m->nstage_vendors = 0;
	m->nal = 0;
	model_tor_reset(m);
	model_rule_reset(m);
}

int model_alerted(const struct model *m, const char *iface,
                  const char *profile) {
	for (int i = 0; i < m->nal; i++)
		if ((!iface || !strcmp(m->al[i].iface, iface)) &&
		    (!profile || !strcmp(m->al[i].profile, profile)))
			return 1;
	return 0;
}

const struct m_iface *model_iface(const struct model *m, const char *name) {
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].name, name))
			return &m->ifs[i];
	return NULL;
}

long model_scan_age(const struct model *m, const char *iface) {
	for (int i = 0; i < m->nscan; i++)
		if (!strcmp(m->scans[i].iface, iface))
			return m->scans[i].age;
	return -1;
}

const struct m_prof *model_profile(const struct model *m, const char *name) {
	for (int i = 0; i < m->nprof; i++)
		if (!strcmp(m->profs[i].name, name))
			return &m->profs[i];
	return NULL;
}

const struct m_key *model_key(const struct model *m, const char *file,
                              const char *name) {
	for (int i = 0; i < m->nkey; i++)
		if (!strcmp(m->keys[i].name, name) &&
		    (!file || !strcmp(m->keys[i].file, file)))
			return &m->keys[i];
	return NULL;
}

const char *model_kv(const struct m_detail *d, const char *key) {
	for (int i = 0; i < d->n; i++)
		if (!strcmp(d->kv[i].key, key))
			return d->kv[i].value;
	return "-";
}

const struct m_vendor *model_vendor(const struct model *m, const char *name) {
	for (int i = 0; i < m->nvendor; i++)
		if (!strcmp(m->vendors[i].name, name))
			return &m->vendors[i];
	return NULL;
}

int model_vendor_makes(const struct m_vendor *v, const char *device) {
	size_t n = strlen(device);
	for (const char *p = v->devices; *p;) {
		size_t len = strcspn(p, ",");
		if (len == n && !strncmp(p, device, n))
			return 1;
		p += len;
		p += *p == ',';
	}
	return 0;
}
