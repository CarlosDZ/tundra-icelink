#include "subtor.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "call.h"
#include "subnet.h"
#include "torfind.h"

static const char *const st_bridges[] = {"obfs4", "snowflake", "meek", "file",
                                         "none"};

static int st_usage(const char *what) {
	fprintf(stderr, "icelink: invalid %s\n", what);
	return 2;
}

static int st_bridge(const char *s) {
	for (size_t i = 0; i < sizeof(st_bridges) / sizeof(*st_bridges); i++)
		if (!strcmp(s, st_bridges[i]))
			return 1;
	return 0;
}

static int st_connected(const struct model *m, char *out, size_t size) {
	int found = 0;
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].state, "connected")) {
			if (!found++)
				snprintf(out, size, "%s", m->ifs[i].name);
		}
	if (found < 2)
		return found;
	fprintf(stderr, "icelink: several connections:");
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].state, "connected"))
			fprintf(stderr, " %s", m->ifs[i].name);
	fprintf(stderr, "\n");
	return found;
}

static int st_set(const struct run_env *env, const char *what,
                  const char *iface, const char *bridge) {
	static struct call c;
	char line[PROTO_LINE], name[TOR_NAME];
	if (iface && !subnet_iface_ok(iface))
		return st_usage("interface");
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = 1;
	if (!iface) {
		if (call_send(&c, REQ_STATUS, "STATUS") < 0 || call_wait(&c) < 0)
			goto out;
		int found = st_connected(&c.m, name, sizeof(name));
		if (!found)
			fprintf(stderr, "icelink: no connection\n");
		if (found != 1)
			goto out;
		iface = name;
	}
	snprintf(line, sizeof(line), "TOR %s %s%s%s", iface, what,
	         bridge ? " " : "", bridge ? bridge : "");
	if (call_send(&c, REQ_TOR_SET, line) == 0 && call_wait(&c) == 0)
		rc = 0;
out:
	call_close(&c);
	return rc;
}

int subtor_on(const struct run_env *env, char **args, int n) {
	const char *iface = NULL, *bridge = NULL;
	for (int i = 0; i < n; i++) {
		if (st_bridge(args[i]) && !bridge)
			bridge = args[i];
		else if (!iface && !bridge)
			iface = args[i];
		else
			return st_usage("arguments: [interface] [bridge]");
	}
	return st_set(env, "on", iface, bridge);
}

int subtor_off(const struct run_env *env, char **args, int n) {
	return st_set(env, "off", n ? args[0] : NULL, NULL);
}

int subtor_profile(const struct run_env *env, char **args, int n) {
	return st_set(env, "profile", n ? args[0] : NULL, NULL);
}

int subtor_status(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = 1;
	if (call_send(&c, REQ_TOR, "TOR") == 0 && call_wait(&c) == 0 &&
	    c.m.t.tor.known) {
		const struct m_tor *t = &c.m.t.tor;
		printf("tor %s %d %s %s %s %s\n", t->state, t->progress, t->iface,
		       t->bridge, t->from, t->guards);
		rc = 0;
	}
	call_close(&c);
	return rc;
}

static void st_join(const struct m_circ *c, int what, char *out, size_t size) {
	size_t k = 0;
	out[0] = '\0';
	for (int i = 0; i < c->nhop && k < size; i++) {
		const struct m_hop *h = &c->hop[i];
		const char *v = what == 0 ? h->cc : what == 1 ? h->name : h->fp;
		k += (size_t)snprintf(out + k, size - k, "%s%s", i ? "," : "", v);
	}
	if (!c->nhop)
		snprintf(out, size, "-");
}

int subtor_circuits(const struct run_env *env, char **args, int n) {
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = 1;
	if (call_send(&c, REQ_CIRCUITS, "TOR-CIRCUITS") == 0 &&
	    call_wait(&c) == 0) {
		char cc[TOR_HOPS * 4], names[TOR_HOPS * TOR_NICK],
		    path[TOR_HOPS * TOR_FP];
		for (int i = 0; i < c.m.t.ncirc; i++) {
			const struct m_circ *x = &c.m.t.circ[i];
			if (!torfind_match(x, n ? args[0] : NULL))
				continue;
			st_join(x, 0, cc, sizeof(cc));
			st_join(x, 1, names, sizeof(names));
			st_join(x, 2, path, sizeof(path));
			printf("circuit %s %s %s %s %s %s %s %s %s %s %s\n", x->id,
			       x->state, x->purpose, x->pq ? "pq" : "-", cc, names, path,
			       x->program_marks, x->target_marks, x->program, x->target);
		}
		rc = 0;
	}
	call_close(&c);
	return rc;
}

int subtor_newnym(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc =
	    call_send(&c, REQ_IDENTITY, "TOR-IDENTITY") == 0 && call_wait(&c) == 0
	        ? 0
	        : 1;
	call_close(&c);
	return rc;
}

#define SUBTOR_MOAT_MS 120000
#define SUBTOR_COLS 40
#define SUBTOR_ROWS 7

static volatile sig_atomic_t st_stop;

static void st_on_int(int sig) {
	(void)sig;
	st_stop = 1;
}

static int st_kind(const char *s) {
	return !strcmp(s, "obfs4") || !strcmp(s, "webtunnel");
}

static int st_name_ok(const char *s) {
	size_t n = strlen(s);
	return n && n <= 64 && s[0] != '.' && s[0] != '-' &&
	       strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
	                 "0123456789._-") == n;
}

static int st_out(const char *s, size_t n) {
	while (n) {
		ssize_t w = write(STDOUT_FILENO, s, n);
		if (w <= 0)
			return -1;
		s += w;
		n -= (size_t)w;
	}
	return 0;
}

static int st_show(const struct m_captcha *cap, unsigned id) {
	char head[96];
	for (int k = 0; k < cap->got; k++) {
		int m = snprintf(head, sizeof(head), "\033_frost image %u %s ", id,
		                 k == cap->got - 1 ? "data" : "part");
		if (st_out(head, (size_t)m) < 0 ||
		    st_out(cap->b64 + (size_t)k * TOR_CHUNK, (size_t)cap->len[k]) < 0 ||
		    st_out("\033\\", 2) < 0)
			return -1;
	}
	int m = snprintf(head, sizeof(head),
	                 "\033_frost layer %u above; draw %u 0 0 %d %d\033\\", id,
	                 id, SUBTOR_COLS, SUBTOR_ROWS);
	if (st_out(head, (size_t)m) < 0)
		return -1;
	for (int i = 0; i < SUBTOR_ROWS; i++)
		if (st_out("\n", 1) < 0)
			return -1;
	return 0;
}

static void st_drop(unsigned id) {
	char line[64];
	int m = snprintf(line, sizeof(line), "\033_frost image %u drop\033\\", id);
	st_out(line, (size_t)m);
}

static int st_answer(char *out, size_t size) {
	size_t n = 0;
	char ch;
	fprintf(stderr, "answer: ");
	while (read(STDIN_FILENO, &ch, 1) == 1 && ch != '\n')
		if (n + 1 < size && ch != '\r')
			out[n++] = ch;
	out[n] = '\0';
	return n ? 0 : -1;
}

static int st_moat_wait(struct call *c, enum moat_state a, enum moat_state b) {
	for (;;) {
		enum moat_state s = c->m.t.moat.state;
		if (s == MOAT_FAILED) {
			fprintf(stderr, "icelink: no bridges: %s\n", c->m.t.moat.reason);
			return -1;
		}
		if (s == a || s == b)
			return 0;
		c->changed &= ~MODEL_MOAT;
		if (call_until(c, MODEL_MOAT, SUBTOR_MOAT_MS) < 0)
			return -1;
	}
}

static int st_round(struct call *c, const char *profile, unsigned id) {
	char answer[64], enc[3 * sizeof(answer)], line[PROTO_LINE];
	if (st_moat_wait(c, MOAT_CAPTCHA, MOAT_CAPTCHA) < 0)
		return -1;
	if (call_send(c, REQ_CAPTCHA, "TOR-MOAT-CAPTCHA") < 0 || call_wait(c) < 0)
		return -1;
	if (!c->m.t.cap.done) {
		fprintf(stderr, "icelink: the captcha came broken\n");
		return -1;
	}
	if (c->m.t.moat.wrong)
		fprintf(stderr, "icelink: wrong answer, another one\n");
	if (st_show(&c->m.t.cap, id) < 0) {
		perror("write error");
		return -1;
	}
	int got = st_answer(answer, sizeof(answer));
	st_drop(id);
	if (got < 0 || st_stop) {
		if (!st_stop)
			fprintf(stderr, "icelink: no answer\n");
		return -1;
	}
	if (proto_encode(answer, strlen(answer), enc, sizeof(enc)) < 0)
		return -1;
	snprintf(line, sizeof(line), "TOR-MOAT-SOLVE %s %s", profile, enc);
	explicit_bzero(answer, sizeof(answer));
	if (call_send(c, REQ_SOLVE, line) < 0 || call_wait(c) < 0)
		return -1;
	if (st_moat_wait(c, MOAT_DONE, MOAT_CAPTCHA) < 0)
		return -1;
	return c->m.t.moat.state == MOAT_DONE;
}

static int st_pick(struct call *c, const char *want, char *out, size_t size) {
	if (call_send(c, REQ_STATUS, "STATUS") < 0 ||
	    call_send(c, REQ_TOR, "TOR") < 0 ||
	    call_send(c, REQ_PROFILES, "PROFILES") < 0 || call_wait(c) < 0)
		return -1;
	const char *name = want ? want : torfind_profile(&c->m);
	if (!name) {
		fprintf(stderr, "icelink: no active profile: name the one to keep "
		                "them\n");
		return -1;
	}
	for (int i = 0; i < c->m.nprof; i++)
		if (!strcmp(c->m.profs[i].name, name)) {
			snprintf(out, size, "%s", name);
			return 0;
		}
	fprintf(stderr, "icelink: no profile %s\n", name);
	return -1;
}

int subtor_bridges(const struct run_env *env, char **args, int n) {
	static struct call c;
	const char *profile = NULL, *kind = NULL, *term = getenv("TERM");
	char name[TOR_NAME], line[PROTO_LINE];
	for (int i = 0; i < n; i++) {
		if (st_kind(args[i]) && !kind)
			kind = args[i];
		else if (!profile && !kind && st_name_ok(args[i]))
			profile = args[i];
		else
			return st_usage("arguments: [profile] [obfs4|webtunnel]");
	}
	if (!term || strcmp(term, "frost")) {
		fprintf(stderr, "icelink: the captcha of the bridges needs frost\n");
		return 1;
	}
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = 1;
	unsigned id = 1 + (unsigned)getpid() % 65535;
	struct sigaction sa = {.sa_handler = st_on_int};
	sigemptyset(&sa.sa_mask);
	sigaction(SIGINT, &sa, NULL);
	snprintf(line, sizeof(line), "TOR-MOAT %s", kind ? kind : "obfs4");
	if (st_pick(&c, profile, name, sizeof(name)) < 0 ||
	    call_send(&c, REQ_OTHER, "SUBSCRIBE") < 0 ||
	    call_send(&c, REQ_MOAT, line) < 0 || call_wait(&c) < 0)
		goto out;
	int r;
	while ((r = st_round(&c, name, id)) == 0)
		;
	if (r > 0) {
		printf("bridges %s %d\n", c.m.t.moat.profile, c.m.t.moat.bridges);
		rc = 0;
	}
out:
	if (rc && c.m.t.moat.state != MOAT_IDLE &&
	    c.m.t.moat.state != MOAT_FAILED && c.m.t.moat.state != MOAT_DONE)
		call_send(&c, REQ_OTHER, "TOR-MOAT-CANCEL");
	call_close(&c);
	return rc;
}
