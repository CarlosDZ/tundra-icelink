#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/blueice.h>

void model_init(struct model *m) { memset(m, 0, sizeof(*m)); }

void model_sent(struct model *m, enum req r) {
	if (r == REQ_NEW)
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
		field(line, "key", p->errkey, sizeof(p->errkey));
		const char *why = strstr(line, " -- ");
		snprintf(p->error, sizeof(p->error), "%s", why ? why + 4 : "");
		return;
	}
	field(line, "interface", p->iface, sizeof(p->iface));
	field(line, "ssid", p->ssid, sizeof(p->ssid));
	field(line, "security", p->security, sizeof(p->security));
	field(line, "mac", p->mac, sizeof(p->mac));
	field(line, "tor", p->tor, sizeof(p->tor));
	field(line, "autoconnect", p->autoconnect, sizeof(p->autoconnect));
	field(line, "trusted", p->trusted, sizeof(p->trusted));
}

static int model_profile_line(struct model *m, const char *line) {
	enum req r = model_head(m);
	if (r == REQ_NEW)
		proto_word(line, 1, m->created, sizeof(m->created));
	else if (r == REQ_PROFILES && m->nstage_profs < MODEL_PROFILES)
		model_prof(&m->stage_prof[m->nstage_profs++], line);
	return 0;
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
	if (r == REQ_AIRPLANE && ok)
		changed |= MODEL_STATUS_STALE;
	m->nstage = m->nstage_nets = m->nstage_scans = m->nstage_profs = 0;
	m->answered = r;
	return changed | (ok ? 0 : MODEL_FAILED);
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
		if (!strcmp(word, "scan") &&
		    proto_word(line, 2, m->scanned, sizeof(m->scanned)) == 0)
			return MODEL_NETWORKS_STALE;
		return 0;
	}
	if (proto_is(line, "iface"))
		return model_stage_iface(m, line);
	if (proto_is(line, "scan"))
		return model_stage_scan(m, line);
	if (proto_is(line, "network"))
		return model_stage_net(m, line);
	if (proto_is(line, "profile"))
		return model_profile_line(m, line);
	if (proto_is(line, "OK") || proto_is(line, "ERROR"))
		return model_answer(m, line);
	return 0;
}

void model_offline(struct model *m) {
	m->online = 0;
	m->npending = 0;
	m->nstage = m->nstage_nets = m->nstage_scans = m->nstage_profs = 0;
	m->nal = 0;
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
