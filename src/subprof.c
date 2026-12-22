#include "subprof.h"

#include <stdio.h>
#include <string.h>

#include "call.h"
#include "subnet.h"

#define SUBPROF_PASS 64

static int sp_usage(const char *what) {
	fprintf(stderr, "icelink: invalid %s\n", what);
	return 2;
}

static int sp_print(struct buf *out) {
	int rc = out->oom ? 1 : 0;
	if (!rc && out->n)
		fwrite(out->s, 1, out->n, stdout);
	buf_free(out);
	return rc;
}

static int sp_active(const struct model *m, const char *name) {
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].profile, name) &&
		    strcmp(m->ifs[i].state, "idle") && strcmp(m->ifs[i].state, "off"))
			return i;
	return -1;
}

static void sp_invalid(struct buf *out, const char *kind, const char *name,
                       const char *key, const char *error) {
	char line[2 * MODEL_ERROR];
	snprintf(line, sizeof(line), "%s %s ! %s %s\n", kind, name, key, error);
	buf_adds(out, line);
}

void subprof_list_format(const struct model *m, struct buf *out) {
	char line[4 * MODEL_SSID];
	for (int i = 0; i < m->nprof; i++) {
		const struct m_prof *p = &m->profs[i];
		if (p->invalid) {
			sp_invalid(out, "profile", p->name, p->errkey, p->error);
			continue;
		}
		snprintf(line, sizeof(line), "profile %s %s %s %s %s %s\n", p->name,
		         sp_active(m, p->name) >= 0 ? "active" : "-", p->iface, p->tor,
		         p->mac, p->ssid);
		buf_adds(out, line);
	}
	for (int i = 0; i < m->nbase; i++) {
		const struct m_detail *b = &m->bases[i];
		if (b->invalid) {
			sp_invalid(out, "base", b->name, b->errkey, b->error);
			continue;
		}
		snprintf(line, sizeof(line), "base %s %s %s\n", b->name,
		         model_kv(b, "tor"), model_kv(b, "mac"));
		buf_adds(out, line);
	}
}

int subprof_encode(const char *key, const char *value, char *out, size_t size) {
	if (!strcmp(key, "interface") && !strcmp(value, "*"))
		return snprintf(out, size, "*") < (int)size ? 0 : -1;
	return proto_encode(value, strlen(value), out, size) < 0 ? -1 : 0;
}

static int sp_open(struct call *c, const struct run_env *env) {
	return call_open(c, env->netd);
}

static int sp_run(struct call *c, enum req r, const char *line) {
	return call_send(c, r, line) < 0 || call_wait(c) < 0 ? -1 : 0;
}

int subprof_profiles(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (call_send(&c, REQ_STATUS, "STATUS") == 0 &&
	    call_send(&c, REQ_PROFILES, "PROFILES") == 0 &&
	    call_send(&c, REQ_BASE, "BASE") == 0 && call_wait(&c) == 0) {
		struct buf out = {0};
		subprof_list_format(&c.m, &out);
		rc = sp_print(&out);
	}
	call_close(&c);
	return rc;
}

static int sp_name_ok(const char *s) {
	size_t n = strlen(s);
	return n && n <= 64 && s[0] != '.' &&
	       strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
	                 "0123456789._-") == n;
}

static int sp_detail(struct call *c, const char *name) {
	char line[PROTO_LINE];
	snprintf(line, sizeof(line), "PROFILE %s", name);
	if (sp_run(c, REQ_PROFILE, line) < 0)
		return -1;
	if (c->m.detail.invalid && !c->m.detail.n) {
		fprintf(stderr, "icelink: %s has an error: %s\n", name,
		        c->m.detail.error);
		return -1;
	}
	return 0;
}

int subprof_show(const struct run_env *env, char **args, int n) {
	(void)n;
	if (!sp_name_ok(args[0]))
		return sp_usage("profile name");
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (sp_detail(&c, args[0]) == 0) {
		struct buf out = {0};
		char line[MODEL_NAME + MODEL_VALUE + 4];
		for (int i = 0; i < c.m.detail.n; i++) {
			snprintf(line, sizeof(line), "%s %s\n", c.m.detail.kv[i].key,
			         c.m.detail.kv[i].value);
			buf_adds(&out, line);
		}
		rc = sp_print(&out);
		if (c.m.detail.invalid) {
			fprintf(stderr, "icelink: %s has an error: %s\n", args[0],
			        c.m.detail.error);
			rc = 1;
		}
	}
	call_close(&c);
	return rc;
}

int subprof_keys(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (sp_run(&c, REQ_KEYS, "PROFILE-KEYS") == 0) {
		struct buf out = {0};
		char line[3 * MODEL_VALUE];
		for (int i = 0; i < c.m.nkey; i++) {
			const struct m_key *k = &c.m.keys[i];
			snprintf(line, sizeof(line), "%s %s %s %s %s\n", k->name, k->file,
			         k->required ? "yes" : "no", k->values, k->free);
			buf_adds(&out, line);
		}
		rc = sp_print(&out);
	}
	call_close(&c);
	return rc;
}

static int sp_key_ok(const char *s) {
	size_t n = strlen(s);
	return n && n < MODEL_NAME && strspn(s, "abcdefghijklmnopqrstuvwxyz-") == n;
}

static int sp_pairs(char **args, int n) {
	if (n % 2)
		return sp_usage("keys: each needs its value");
	for (int i = 0; i < n; i += 2)
		if (!sp_key_ok(args[i]))
			return sp_usage("key");
	return 0;
}

static int sp_add(char *line, size_t size, size_t *len, const char *key,
                  const char *value) {
	char enc[3 * MODEL_VALUE];
	if (subprof_encode(key, value, enc, sizeof(enc)) < 0)
		return -1;
	int w = snprintf(line + *len, size - *len, " %s %s", key, enc);
	explicit_bzero(enc, sizeof(enc));
	if (w < 0 || (size_t)w >= size - *len)
		return -1;
	*len += (size_t)w;
	return 0;
}

static int sp_pass(char *line, size_t size, size_t *len, const char *value,
                   const char *label) {
	char pass[SUBPROF_PASS];
	if (!strcmp(value, "-"))
		return sp_add(line, size, len, "passphrase", "-") < 0 ? -1 : 0;
	if (strcmp(value, "?")) {
		fprintf(stderr, "icelink: the passphrase goes as ?, and is asked\n");
		return -2;
	}
	if (subnet_secret(label, pass, sizeof(pass)) < 0)
		return -1;
	int r = sp_add(line, size, len, "passphrase", pass);
	explicit_bzero(pass, sizeof(pass));
	return r;
}

static int sp_send_secret(struct call *c, enum req r, char *line) {
	int rc = sp_run(c, r, line);
	explicit_bzero(line, PROTO_LINE);
	return rc;
}

int subprof_new(const struct run_env *env, char **args, int n) {
	int bad = sp_pairs(args, n);
	if (bad)
		return bad;
	static char line[PROTO_LINE];
	size_t len = (size_t)snprintf(line, sizeof(line), "PROFILE-NEW");
	for (int i = 0; i < n; i += 2) {
		if (!strcmp(args[i + 1], "-"))
			continue;
		int r =
		    !strcmp(args[i], "passphrase")
		        ? sp_pass(line, sizeof(line), &len, args[i + 1], "the profile")
		        : sp_add(line, sizeof(line), &len, args[i], args[i + 1]);
		if (r == -2)
			return 2;
		if (r < 0) {
			fprintf(stderr, "icelink: the profile does not fit in a line\n");
			return 1;
		}
	}
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = sp_send_secret(&c, REQ_NEW, line) < 0 ? 1 : 0;
	if (!rc)
		printf("%s\n", c.m.created);
	call_close(&c);
	return rc;
}

static int sp_known(const struct m_detail *d, const char *key) {
	for (int i = 0; i < d->n; i++)
		if (!strcmp(d->kv[i].key, key))
			return 1;
	return 0;
}

static const char *sp_given(char **args, int n, const char *key) {
	for (int i = 0; i < n; i += 2)
		if (!strcmp(args[i], key))
			return args[i + 1];
	return NULL;
}

static int sp_set_line(struct call *c, const char *name, char **args, int n,
                       char *line, size_t size) {
	const struct m_detail *d = &c->m.detail;
	size_t len = (size_t)snprintf(line, size, "PROFILE-SET %s", name);
	for (int i = 0; i < d->n; i++) {
		const char *key = d->kv[i].key, *given = sp_given(args, n, key);
		if (!strcmp(key, "passphrase"))
			continue;
		if (given) {
			if (strcmp(given, "-") && sp_add(line, size, &len, key, given) < 0)
				return -1;
			continue;
		}
		if (!strcmp(d->kv[i].value, "-"))
			continue;
		int w = snprintf(line + len, size - len, " %s %s", key, d->kv[i].value);
		if (w < 0 || (size_t)w >= size - len)
			return -1;
		len += (size_t)w;
	}
	for (int i = 0; i < n; i += 2) {
		if (strcmp(args[i], "passphrase") && sp_known(d, args[i]))
			continue;
		if (!strcmp(args[i], "passphrase")) {
			int r = sp_pass(line, size, &len, args[i + 1], name);
			if (r < 0)
				return r;
		} else if (strcmp(args[i + 1], "-") &&
		           sp_add(line, size, &len, args[i], args[i + 1]) < 0) {
			return -1;
		}
	}
	return 0;
}

int subprof_set(const struct run_env *env, char **args, int n) {
	if (!sp_name_ok(args[0]))
		return sp_usage("profile name");
	int bad = sp_pairs(args + 1, n - 1);
	if (bad)
		return bad;
	static struct call c;
	static char line[PROTO_LINE];
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (sp_detail(&c, args[0]) == 0) {
		int r = sp_set_line(&c, args[0], args + 1, n - 1, line, sizeof(line));
		if (r == -2)
			rc = 2;
		else if (r < 0)
			fprintf(stderr, "icelink: the profile does not fit in a line\n");
		else
			rc = sp_send_secret(&c, REQ_SAVE, line) < 0 ? 1 : 0;
	}
	explicit_bzero(line, sizeof(line));
	call_close(&c);
	return rc;
}

static int sp_renames(const struct run_env *env, const char *line) {
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = sp_run(&c, REQ_RENAME, line) < 0 ? 1 : 0;
	for (int i = 0; !rc && i < c.m.nren; i++)
		printf("%s %s\n", c.m.ren[i].from, c.m.ren[i].to);
	call_close(&c);
	return rc;
}

int subprof_rename(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE], enc[3 * MODEL_NAME];
	if (!sp_name_ok(args[0]))
		return sp_usage("profile name");
	if (proto_encode(args[1], strlen(args[1]), enc, sizeof(enc)) < 0)
		return sp_usage("text");
	snprintf(line, sizeof(line), "PROFILE-RENAME %s %s", args[0], enc);
	return sp_renames(env, line);
}

int subprof_order(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	const char *to = args[1];
	size_t len = strlen(to);
	if (!sp_name_ok(args[0]))
		return sp_usage("profile name");
	if (strcmp(to, "up") && strcmp(to, "down") &&
	    (!len || len > 3 || strspn(to, "0123456789") != len))
		return sp_usage("number, up or down");
	snprintf(line, sizeof(line), "PROFILE-ORDER %s %s", args[0], to);
	return sp_renames(env, line);
}

int subprof_delete(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	if (!sp_name_ok(args[0]))
		return sp_usage("profile name");
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (sp_run(&c, REQ_STATUS, "STATUS") == 0) {
		int act = sp_active(&c.m, args[0]);
		snprintf(line, sizeof(line), "DISCONNECT %s",
		         act >= 0 ? c.m.ifs[act].name : "");
		if (act < 0 || sp_run(&c, REQ_OTHER, line) == 0) {
			snprintf(line, sizeof(line), "PROFILE-DELETE %s", args[0]);
			rc = sp_run(&c, REQ_DELETE, line) < 0 ? 1 : 0;
		}
	}
	call_close(&c);
	return rc;
}

int subprof_fingerprint(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE], iface[MODEL_NAME];
	if (!sp_name_ok(args[0]))
		return sp_usage("profile name");
	static struct call c;
	static char set[PROTO_LINE];
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (sp_detail(&c, args[0]) == 0) {
		const char *v = model_kv(&c.m.detail, "interface");
		if (proto_decode(v, iface, sizeof(iface)) < 0 ||
		    !subnet_iface_ok(iface)) {
			fprintf(stderr, "icelink: the fingerprint needs one interface\n");
			goto out;
		}
		snprintf(line, sizeof(line), "FINGERPRINT %s", iface);
		if (sp_run(&c, REQ_FINGERPRINT, line) < 0)
			goto out;
		char *pair[] = {"fingerprint", c.m.fingerprint};
		if (sp_set_line(&c, args[0], pair, 2, set, sizeof(set)) < 0 ||
		    sp_run(&c, REQ_SAVE, set) < 0)
			goto out;
		printf("%s\n", c.m.fingerprint);
		rc = 0;
	}
out:
	call_close(&c);
	return rc;
}

int subprof_base(const struct run_env *env, char **args, int n) {
	char line[PROTO_LINE];
	if (n && !subnet_iface_ok(args[0]))
		return sp_usage("interface");
	snprintf(line, sizeof(line), "BASE%s%s", n ? " " : "", n ? args[0] : "");
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = 1;
	if (sp_run(&c, REQ_BASE, line) == 0) {
		struct buf out = {0};
		char text[MODEL_KV * (MODEL_NAME + MODEL_VALUE)];
		for (int i = 0; i < c.m.nbase; i++) {
			const struct m_detail *b = &c.m.bases[i];
			if (b->invalid) {
				sp_invalid(&out, "base", b->name, b->errkey, b->error);
				continue;
			}
			size_t k = (size_t)snprintf(text, sizeof(text), "base %s", b->name);
			for (int j = 0; j < b->n && k < sizeof(text); j++)
				k += (size_t)snprintf(text + k, sizeof(text) - k, " %s %s",
				                      b->kv[j].key, b->kv[j].value);
			buf_adds(&out, text);
			buf_adds(&out, "\n");
		}
		rc = sp_print(&out);
	}
	call_close(&c);
	return rc;
}

int subprof_base_set(const struct run_env *env, char **args, int n) {
	if (!subnet_iface_ok(args[0]))
		return sp_usage("interface");
	int bad = sp_pairs(args + 1, n - 1);
	if (bad)
		return bad;
	char line[PROTO_LINE];
	size_t len = (size_t)snprintf(line, sizeof(line), "BASE-SET %s", args[0]);
	for (int i = 1; i < n; i += 2)
		if (sp_add(line, sizeof(line), &len, args[i], args[i + 1]) < 0) {
			fprintf(stderr, "icelink: the base does not fit in a line\n");
			return 1;
		}
	static struct call c;
	if (sp_open(&c, env) < 0)
		return 1;
	int rc = sp_run(&c, REQ_OTHER, line) < 0 ? 1 : 0;
	call_close(&c);
	return rc;
}
