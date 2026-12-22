#include <stdio.h>
#include <string.h>

#include "model.h"

static void mr_field(const char *line, int from, const char *key, char *out,
                     size_t size) {
	if (proto_field(line, from, key, out, size) < 0)
		snprintf(out, size, "-");
}

static int mr_yes(const char *line, int from, const char *key) {
	char v[RULE_WORD];
	mr_field(line, from, key, v, sizeof(v));
	return !strcmp(v, "yes");
}

static void mr_keys(struct m_rule *x, const char *line, int from) {
	mr_field(line, from, "direction", x->dir, sizeof(x->dir));
	mr_field(line, from, "interface", x->iface, sizeof(x->iface));
	mr_field(line, from, "protocol", x->proto, sizeof(x->proto));
	mr_field(line, from, "port", x->port, sizeof(x->port));
	mr_field(line, from, "from", x->from, sizeof(x->from));
	mr_field(line, from, "to", x->to, sizeof(x->to));
	mr_field(line, from, "profile", x->profile, sizeof(x->profile));
	x->active = mr_yes(line, from, "active");
}

static int mr_parse(struct m_rule *x, const char *line) {
	char kind[RULE_WORD];
	memset(x, 0, sizeof(*x));
	if (proto_word(line, 0, kind, sizeof(kind)) < 0)
		return -1;
	if (!strcmp(kind, "onion")) {
		x->kind = RK_ONION;
		snprintf(x->dir, sizeof(x->dir), "in");
		if (proto_word(line, 1, x->svc, sizeof(x->svc)) < 0)
			return -1;
		mr_field(line, 2, "port", x->oport, sizeof(x->oport));
		mr_field(line, 2, "target", x->target, sizeof(x->target));
		x->closed = mr_yes(line, 2, "closed");
		x->closable = mr_yes(line, 2, "closable");
		return 0;
	}
	if (!strcmp(kind, "fixed")) {
		x->kind = RK_FIXED;
		const char *what = NULL;
		if (proto_word(line, 1, x->dir, sizeof(x->dir)) < 0 ||
		    proto_word(line, 2, x->verdict, sizeof(x->verdict)) < 0)
			return -1;
		for (int i = 0, sp = 0; line[i]; i++)
			if (line[i] == ' ' && ++sp == 3) {
				what = line + i + 1;
				break;
			}
		snprintf(x->what, sizeof(x->what), "%s", what ? what : "");
		return 0;
	}
	if (!strcmp(kind, "root") || !strcmp(kind, "added")) {
		x->kind = kind[0] == 'r' ? RK_ROOT : RK_ADDED;
		if (proto_word(line, 1, x->kind == RK_ROOT ? x->file : x->id,
		               x->kind == RK_ROOT ? sizeof(x->file) : sizeof(x->id)) <
		        0 ||
		    proto_word(line, 2, x->verdict, sizeof(x->verdict)) < 0)
			return -1;
		mr_keys(x, line, 3);
		return 0;
	}
	if (!strcmp(kind, "default")) {
		x->kind = RK_DEFAULT;
		if (proto_word(line, 1, x->dir, sizeof(x->dir)) < 0 ||
		    proto_word(line, 2, x->verdict, sizeof(x->verdict)) < 0)
			return -1;
		mr_field(line, 3, "origin", x->origin, sizeof(x->origin));
		return 0;
	}
	return -1;
}

int model_rule_line(struct model *m, enum req head, const char *line) {
	struct rulestate *s = &m->w;
	if (head == REQ_RULES) {
		if (s->nstage == RULE_MAX) {
			s->stage_over++;
			return 0;
		}
		if (mr_parse(&s->stage[s->nstage], line) == 0)
			s->nstage++;
		return 0;
	}
	if ((head == REQ_RULE_ADD || head == REQ_RULE_SET) &&
	    proto_is(line, "added") && mr_parse(&s->last, line) == 0)
		s->has_last = 1;
	return 0;
}

int model_rule_req(enum req r) {
	return r == REQ_RULE_ADD || r == REQ_RULE_SET || r == REQ_RULE_DELETE ||
	       r == REQ_RULE_ORDER || r == REQ_OUT || r == REQ_ONION;
}

int model_rule_answer(struct model *m, enum req r, int ok) {
	struct rulestate *s = &m->w;
	int changed = model_rule_req(r) && ok ? MODEL_RULE_DONE : 0;
	if (r == REQ_RULES && ok) {
		memcpy(s->r, s->stage, (size_t)s->nstage * sizeof(*s->r));
		s->n = s->nstage;
		s->over = s->stage_over;
		s->known = 1;
		changed |= MODEL_RULES;
	}
	if ((r == REQ_RULE_ADD || r == REQ_RULE_SET) && ok && s->has_last)
		changed |= MODEL_RULE_SAVED;
	if (r == REQ_RULE_ADD || r == REQ_RULE_SET)
		s->has_last = 0;
	if (r == REQ_RULES)
		s->nstage = s->stage_over = 0;
	return changed;
}

void model_rule_reset(struct model *m) {
	m->w.nstage = m->w.stage_over = m->w.has_last = 0;
}

const struct m_rule *model_rule(const struct model *m, const char *id) {
	for (int i = 0; i < m->w.n; i++)
		if (m->w.r[i].kind == RK_ADDED && !strcmp(m->w.r[i].id, id))
			return &m->w.r[i];
	return NULL;
}

void model_rule_format(const struct m_rule *x, char *out, size_t size) {
	if (x->kind == RK_ONION) {
		snprintf(out, size, "onion %s port %s target %s closed %s closable %s",
		         x->svc, x->oport, x->target, x->closed ? "yes" : "no",
		         x->closable ? "yes" : "no");
	} else if (x->kind == RK_FIXED) {
		snprintf(out, size, "fixed %s %s %s", x->dir, x->verdict, x->what);
	} else if (x->kind == RK_DEFAULT) {
		snprintf(out, size, "default %s %s origin %s", x->dir, x->verdict,
		         x->origin);
	} else {
		snprintf(out, size,
		         "%s %s %s direction %s interface %s protocol %s port %s from "
		         "%s to %s profile %s active %s",
		         x->kind == RK_ROOT ? "root" : "added",
		         x->kind == RK_ROOT ? x->file : x->id, x->verdict, x->dir,
		         x->iface, x->proto, x->port, x->from, x->to, x->profile,
		         x->active ? "yes" : "no");
	}
}
