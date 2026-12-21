#include "model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/blueice.h>

void model_init(struct model *m) { memset(m, 0, sizeof(*m)); }

void model_sent(struct model *m, enum req r) {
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

static int model_iface(struct model *m, const char *line) {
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
	m->nstage++;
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
	if (!ok)
		snprintf(m->error, sizeof(m->error), "%s",
		         strncmp(line, "ERROR ", 6) ? line : line + 6);
	if (r == REQ_STATUS && ok) {
		memcpy(m->ifs, m->stage, (size_t)m->nstage * sizeof(*m->ifs));
		m->nif = m->nstage;
		changed |= MODEL_IFACES_CHANGED;
	}
	m->nstage = 0;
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
		return 0;
	}
	if (proto_is(line, "iface"))
		return model_iface(m, line);
	if (proto_is(line, "OK") || proto_is(line, "ERROR"))
		return model_answer(m, line);
	return 0;
}

void model_offline(struct model *m) {
	m->online = 0;
	m->npending = 0;
	m->nstage = 0;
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
