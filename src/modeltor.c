#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "model.h"

static void mt_field(const char *line, int from, const char *key, char *out,
                     size_t size) {
	if (proto_field(line, from, key, out, size) < 0)
		snprintf(out, size, "-");
}

static void mt_tor(struct m_tor *t, const char *line) {
	char n[TOR_WORD];
	memset(t, 0, sizeof(*t));
	if (proto_word(line, 1, t->state, sizeof(t->state)) < 0)
		snprintf(t->state, sizeof(t->state), "off");
	mt_field(line, 2, "iface", t->iface, sizeof(t->iface));
	mt_field(line, 2, "bridge", t->bridge, sizeof(t->bridge));
	mt_field(line, 2, "from", t->from, sizeof(t->from));
	mt_field(line, 2, "guards", t->guards, sizeof(t->guards));
	mt_field(line, 2, "progress", n, sizeof(n));
	t->progress = atoi(n);
	if (t->progress < 0 || t->progress > 100)
		t->progress = 0;
	t->known = 1;
}

static int mt_list(const char *list, int i, char *out, size_t size) {
	const char *p = list;
	for (int k = 0; k < i; k++) {
		p = strchr(p, ',');
		if (!p)
			return -1;
		p++;
	}
	size_t len = strcspn(p, ",");
	if (len >= size)
		len = size - 1;
	memcpy(out, p, len);
	out[len] = '\0';
	return 0;
}

static int mt_circ(struct m_circ *c, const char *line) {
	char path[TOR_HOPS * TOR_FP], names[TOR_HOPS * TOR_NICK], cc[TOR_HOPS * 4];
	char pq[TOR_WORD];
	memset(c, 0, sizeof(*c));
	if (proto_word(line, 1, c->id, sizeof(c->id)) < 0 ||
	    proto_word(line, 2, c->state, sizeof(c->state)) < 0)
		return -1;
	mt_field(line, 3, "purpose", c->purpose, sizeof(c->purpose));
	mt_field(line, 3, "path", path, sizeof(path));
	mt_field(line, 3, "names", names, sizeof(names));
	mt_field(line, 3, "countries", cc, sizeof(cc));
	mt_field(line, 3, "program", c->program, sizeof(c->program));
	mt_field(line, 3, "target", c->target, sizeof(c->target));
	mt_field(line, 3, "program-marks", c->program_marks,
	         sizeof(c->program_marks));
	mt_field(line, 3, "target-marks", c->target_marks, sizeof(c->target_marks));
	mt_field(line, 3, "pq", pq, sizeof(pq));
	c->pq = !strcmp(pq, "yes");
	if (strcmp(path, "-"))
		for (; c->nhop < TOR_HOPS; c->nhop++) {
			struct m_hop *h = &c->hop[c->nhop];
			if (mt_list(path, c->nhop, h->fp, sizeof(h->fp)) < 0)
				break;
			if (mt_list(names, c->nhop, h->name, sizeof(h->name)) < 0)
				snprintf(h->name, sizeof(h->name), "-");
			if (mt_list(cc, c->nhop, h->cc, sizeof(h->cc)) < 0)
				snprintf(h->cc, sizeof(h->cc), "??");
		}
	return 0;
}

static int mt_gone(const struct m_circ *c) {
	return !strcmp(c->state, "CLOSED") || !strcmp(c->state, "FAILED");
}

static int mt_find(const struct torstate *t, const char *id) {
	for (int i = 0; i < t->ncirc; i++)
		if (!strcmp(t->circ[i].id, id))
			return i;
	return -1;
}

const struct m_circ *model_circuit(const struct model *m, const char *id) {
	int i = mt_find(&m->t, id);
	return i < 0 ? NULL : &m->t.circ[i];
}

static int mt_circ_event(struct torstate *t, const char *line) {
	struct m_circ c;
	if (mt_circ(&c, line) < 0)
		return 0;
	int i = mt_find(t, c.id);
	if (mt_gone(&c)) {
		if (i < 0)
			return 0;
		memmove(&t->circ[i], &t->circ[i + 1],
		        (size_t)(t->ncirc - i - 1) * sizeof(*t->circ));
		t->ncirc--;
		return MODEL_CIRCUITS;
	}
	if (i < 0) {
		if (t->ncirc == TOR_CIRCUITS)
			return 0;
		i = t->ncirc++;
	}
	t->circ[i] = c;
	return MODEL_CIRCUITS;
}

static int mt_b64(const char *s, size_t n) {
	return n && n <= TOR_CHUNK &&
	       strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
	                 "0123456789+/=") >= n;
}

static void mt_captcha(struct m_captcha *cap, const char *line) {
	char part[TOR_WORD], chunk[TOR_CHUNK + 2];
	int n, total;
	if (proto_word(line, 1, part, sizeof(part)) < 0 ||
	    sscanf(part, "%d/%d", &n, &total) != 2 ||
	    proto_word(line, 2, chunk, sizeof(chunk)) < 0)
		return;
	size_t len = strlen(chunk);
	if (n == 1) {
		cap->got = cap->done = 0;
		cap->total = total;
	}
	if (total < 1 || total > TOR_CHUNKS || total != cap->total || n < 1 ||
	    n > total || n != cap->got + 1 || !mt_b64(chunk, len)) {
		cap->got = cap->total = -1;
		return;
	}
	memcpy(cap->b64 + (size_t)cap->got * TOR_CHUNK, chunk, len);
	cap->len[cap->got++] = (short)len;
}

int model_tor_line(struct model *m, enum req head, const char *line) {
	struct torstate *t = &m->t;
	if (proto_is(line, "tor")) {
		if (head == REQ_TOR) {
			mt_tor(&t->stage_tor, line);
			t->has_stage_tor = 1;
		}
		return 0;
	}
	if (proto_is(line, "circuit")) {
		if (head == REQ_CIRCUITS && t->nstage < TOR_CIRCUITS &&
		    mt_circ(&t->stage[t->nstage], line) == 0 &&
		    !mt_gone(&t->stage[t->nstage]))
			t->nstage++;
		return 0;
	}
	if (proto_is(line, "captcha") && head == REQ_CAPTCHA)
		mt_captcha(&t->cap, line);
	return 0;
}

static int mt_moat(struct torstate *t, const char *rest) {
	struct m_moat *mo = &t->moat;
	char what[TOR_WORD], n[TOR_WORD];
	if (proto_word(rest, 1, what, sizeof(what)) < 0)
		return 0;
	if (!strcmp(what, "captcha")) {
		mo->state = MOAT_CAPTCHA;
	} else if (!strcmp(what, "wrong")) {
		mo->state = MOAT_SOLVING;
		mo->wrong = 1;
	} else if (!strcmp(what, "failed")) {
		const char *why = strstr(rest, " failed ");
		mo->state = MOAT_FAILED;
		snprintf(mo->reason, sizeof(mo->reason), "%s", why ? why + 8 : "");
	} else if (!strcmp(what, "bridges")) {
		mo->state = MOAT_DONE;
		mo->wrong = 0;
		if (proto_word(rest, 2, mo->profile, sizeof(mo->profile)) < 0)
			mo->profile[0] = '\0';
		mo->bridges = proto_word(rest, 3, n, sizeof(n)) == 0 ? atoi(n) : 0;
	} else {
		return 0;
	}
	return MODEL_MOAT;
}

int model_tor_event(struct model *m, const char *what, const char *rest) {
	struct torstate *t = &m->t;
	if (!strcmp(what, "tor")) {
		mt_tor(&t->tor, rest);
		return MODEL_TOR;
	}
	if (!strcmp(what, "circuit"))
		return mt_circ_event(t, rest);
	if (!strcmp(what, "moat"))
		return mt_moat(t, rest);
	return 0;
}

int model_tor_answer(struct model *m, enum req r, int ok) {
	struct torstate *t = &m->t;
	int changed = 0;
	if (r == REQ_TOR && ok && t->has_stage_tor) {
		t->tor = t->stage_tor;
		changed |= MODEL_TOR;
	}
	if (r == REQ_CIRCUITS && ok) {
		memcpy(t->circ, t->stage, (size_t)t->nstage * sizeof(*t->circ));
		t->ncirc = t->nstage;
		changed |= MODEL_CIRCUITS;
	}
	if (r == REQ_CAPTCHA) {
		if (ok && t->cap.total > 0 && t->cap.got == t->cap.total) {
			t->cap.done = 1;
			t->cap.serial++;
		} else {
			t->cap.got = t->cap.done = 0;
		}
		changed |= MODEL_CAPTCHA;
	}
	if (r == REQ_MOAT && ok) {
		t->moat.state = MOAT_ASKING;
		t->moat.wrong = 0;
		changed |= MODEL_MOAT;
	}
	if (r == REQ_TOR_SET && ok)
		changed |= MODEL_TOR_STALE;
	if (r == REQ_IDENTITY && ok)
		changed |= MODEL_IDENTITY;
	if (r == REQ_SOLVE && ok) {
		t->moat.state = MOAT_SOLVING;
		changed |= MODEL_MOAT;
	}
	if (r == REQ_TOR || r == REQ_CIRCUITS)
		t->has_stage_tor = t->nstage = 0;
	return changed;
}

void model_tor_reset(struct model *m) {
	m->t.has_stage_tor = m->t.nstage = 0;
	if (!m->t.cap.done)
		m->t.cap.got = 0;
}
