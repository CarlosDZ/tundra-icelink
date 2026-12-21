#include "sub.h"

#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "netd.h"

#define SUB_WAIT_MS 5000

struct call {
	struct netd nd;
	struct model m;
};

static void call_line(void *data, const char *line) {
	struct call *c = data;
	model_line(&c->m, line);
}

static int call_open(struct call *c, const char *path) {
	netd_init(&c->nd, path);
	model_init(&c->m);
	if (netd_connect(&c->nd, 0) < 0) {
		fprintf(stderr, "icelink: tundra-networkd does not answer\n");
		return -1;
	}
	c->m.online = 1;
	return 0;
}

static int call_send(struct call *c, enum req r, const char *line) {
	if (netd_send(&c->nd, line) < 0) {
		fprintf(stderr, "icelink: tundra-networkd closed the connection\n");
		return -1;
	}
	model_sent(&c->m, r);
	return 0;
}

static int call_wait(struct call *c) {
	while (c->m.npending) {
		struct pollfd p = {c->nd.fd, POLLIN, 0};
		int r = poll(&p, 1, SUB_WAIT_MS);
		if (r == 0) {
			fprintf(stderr, "icelink: tundra-networkd does not answer\n");
			return -1;
		}
		if (r < 0 || netd_read(&c->nd, call_line, c) < 0) {
			fprintf(stderr, "icelink: tundra-networkd closed the connection\n");
			return -1;
		}
	}
	if (c->m.error[0]) {
		fprintf(stderr, "icelink: %s\n", c->m.error);
		return -1;
	}
	return 0;
}

void sub_status_format(const struct model *m, struct buf *out) {
	for (int i = 0; i < m->nif; i++) {
		const struct m_iface *f = &m->ifs[i];
		char line[6 * MODEL_SSID];
		snprintf(line, sizeof(line), "%s %s %s %s %s %s\n", f->name, f->state,
		         f->profile, f->address,
		         model_alerted(m, f->name, NULL) ? "alert" : "-", f->ssid);
		buf_adds(out, line);
	}
}

static int sub_status(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static struct call c;
	struct buf out = {0};
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = call_send(&c, REQ_ALERTS, "ALERTS") < 0 ||
	                 call_send(&c, REQ_STATUS, "STATUS") < 0 ||
	                 call_wait(&c) < 0
	             ? 1
	             : 0;
	if (!rc) {
		sub_status_format(&c.m, &out);
		if (out.oom)
			rc = 1;
		else if (out.n)
			fwrite(out.s, 1, out.n, stdout);
	}
	buf_free(&out);
	netd_close(&c.nd);
	return rc;
}

const struct sub subs[] = {
    {"status", "", 0, 0, 0, sub_status},
};

const int nsubs = (int)(sizeof(subs) / sizeof(subs[0]));

static int sub_words(const char *name, int argc, char *const argv[]) {
	int n = 0;
	for (const char *p = name; *p; n++) {
		size_t len = strcspn(p, " ");
		if (n >= argc || strlen(argv[n]) != len || strncmp(argv[n], p, len))
			return 0;
		p += len;
		p += *p == ' ';
	}
	return n;
}

int sub_match(int argc, char *const argv[], int *used) {
	int best = -1;
	*used = 0;
	for (int i = 0; i < nsubs; i++) {
		int n = sub_words(subs[i].name, argc, argv);
		if (n > *used) {
			best = i;
			*used = n;
		}
	}
	return best;
}

void sub_usage(FILE *f, const char *lead) {
	for (int i = 0; i < nsubs; i++)
		fprintf(f, "%s%s%s%s\n", lead, subs[i].name, *subs[i].args ? " " : "",
		        subs[i].args);
}
