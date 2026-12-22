#include "subrule.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "call.h"

static int sr_usage(const char *what) {
	fprintf(stderr, "icelink: invalid %s\n", what);
	return 2;
}

static int sr_digits(const char *s) {
	size_t n = strlen(s);
	return n && n < RULE_WORD && strspn(s, "0123456789") == n;
}

static int sr_key_ok(const char *s) {
	size_t n = strlen(s);
	return n && n < RULE_WORD && strspn(s, "abcdefghijklmnopqrstuvwxyz") == n;
}

static int sr_service_ok(const char *s) {
	size_t n = strlen(s);
	return n && n < RULE_NAME && s[0] != '-' &&
	       strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
	                 "0123456789._-%") == n;
}

void subrule_format(const struct model *m, struct buf *out) {
	char line[PROTO_LINE];
	for (int i = 0; i < m->w.n; i++) {
		model_rule_format(&m->w.r[i], line, sizeof(line));
		buf_adds(out, line);
		buf_adds(out, "\n");
	}
}

static int sr_run(const struct run_env *env, enum req r, const char *line,
                  int print) {
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	c.quiet_root = getuid() != 0;
	int rc = 0;
	if (call_send(&c, r, line) < 0 || call_wait(&c) < 0)
		rc = c.quiet_root && !strcmp(c.m.error, "root required") ? SUB_ROOT : 1;
	if (!rc && print) {
		struct buf out = {0};
		if (r == REQ_RULES) {
			subrule_format(&c.m, &out);
		} else if (c.changed & MODEL_RULE_SAVED) {
			char text[PROTO_LINE];
			model_rule_format(&c.m.w.last, text, sizeof(text));
			buf_adds(&out, text);
			buf_adds(&out, "\n");
		}
		if (out.oom)
			rc = 1;
		else if (out.n)
			fwrite(out.s, 1, out.n, stdout);
		buf_free(&out);
	}
	call_close(&c);
	return rc;
}

int subrule_rules(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	return sr_run(env, REQ_RULES, "RULES", 1);
}

static int sr_rule(const struct run_env *env, const char *id, char **args,
                   int n) {
	char line[PROTO_LINE], enc[3 * RULE_TEXT];
	if (strcmp(args[0], "in") && strcmp(args[0], "out"))
		return sr_usage("direction");
	if (strcmp(args[1], "allow") && strcmp(args[1], "deny"))
		return sr_usage("verdict");
	if (n % 2)
		return sr_usage("keys: each needs its value");
	size_t len =
	    id ? (size_t)snprintf(line, sizeof(line), "RULE-SET %s %s direction %s",
	                          id, args[1], args[0])
	       : (size_t)snprintf(line, sizeof(line), "RULE-ADD %s direction %s",
	                          args[1], args[0]);
	for (int i = 2; i < n; i += 2) {
		if (!sr_key_ok(args[i]))
			return sr_usage("key");
		if (!args[i + 1][0] || proto_encode(args[i + 1], strlen(args[i + 1]),
		                                    enc, sizeof(enc)) < 0)
			return sr_usage("value");
		int w =
		    snprintf(line + len, sizeof(line) - len, " %s %s", args[i], enc);
		if (w < 0 || (size_t)w >= sizeof(line) - len) {
			fprintf(stderr, "icelink: the rule does not fit in a line\n");
			return 1;
		}
		len += (size_t)w;
	}
	return sr_run(env, id ? REQ_RULE_SET : REQ_RULE_ADD, line, 1);
}

int subrule_add(const struct run_env *env, char **args, int n) {
	return sr_rule(env, NULL, args, n);
}

int subrule_set(const struct run_env *env, char **args, int n) {
	if (!sr_digits(args[0]))
		return sr_usage("id");
	return sr_rule(env, args[0], args + 1, n - 1);
}

int subrule_delete(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	if (!sr_digits(args[0]))
		return sr_usage("id");
	snprintf(line, sizeof(line), "RULE-DELETE %s", args[0]);
	return sr_run(env, REQ_RULE_DELETE, line, 0);
}

int subrule_order(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	if (!sr_digits(args[0]))
		return sr_usage("id");
	if (!sr_digits(args[1]) && strcmp(args[1], "up") && strcmp(args[1], "down"))
		return sr_usage("place");
	snprintf(line, sizeof(line), "RULE-ORDER %s %s", args[0], args[1]);
	return sr_run(env, REQ_RULE_ORDER, line, 0);
}

int subrule_onion(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	if (strcmp(args[0], "close") && strcmp(args[0], "open"))
		return sr_usage("onion order");
	if (!sr_service_ok(args[1]))
		return sr_usage("service");
	snprintf(line, sizeof(line), "ONION %s %s", args[0], args[1]);
	return sr_run(env, REQ_ONION, line, 0);
}

int subrule_out(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	if (strcmp(args[0], "allow") && strcmp(args[0], "deny") &&
	    strcmp(args[0], "file"))
		return sr_usage("default");
	snprintf(line, sizeof(line), "OUT %s", args[0]);
	return sr_run(env, REQ_OUT, line, 0);
}
