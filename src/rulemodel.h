#ifndef ICELINK_RULEMODEL_H
#define ICELINK_RULEMODEL_H

#define RULE_MAX 544
#define RULE_WORD 16
#define RULE_NAME 72
#define RULE_TEXT 192

enum rule_kind { RK_ONION, RK_FIXED, RK_ROOT, RK_ADDED, RK_DEFAULT };

struct m_rule {
	enum rule_kind kind;
	char dir[RULE_WORD], verdict[RULE_WORD], id[RULE_WORD];
	char what[RULE_NAME], file[RULE_NAME], iface[RULE_NAME];
	char proto[RULE_WORD * 2], port[RULE_TEXT], from[RULE_NAME / 2];
	char to[RULE_NAME / 2], profile[RULE_NAME], svc[RULE_NAME];
	char oport[RULE_WORD], target[RULE_NAME], origin[RULE_WORD];
	int active, closed, closable;
};

struct rulestate {
	struct m_rule r[RULE_MAX], stage[RULE_MAX], last;
	int n, nstage, over, stage_over, known, has_last;
};

#endif
