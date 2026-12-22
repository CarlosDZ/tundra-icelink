#include "subnet.h"

#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "call.h"

#define SUBNET_PASS 64

int subnet_iface_ok(const char *s) {
	size_t n = strlen(s);
	if (!n || n > 15)
		return 0;
	return strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
	                 "0123456789._:@-") == n;
}

static int sn_usage(const char *what) {
	fprintf(stderr, "icelink: invalid %s\n", what);
	return 2;
}

void subnet_networks_format(const struct model *m, const char *iface,
                            struct buf *out) {
	char line[4 * MODEL_SSID];
	for (int i = 0; i < m->nscan; i++) {
		const struct m_scan *sc = &m->scans[i];
		if (iface && strcmp(sc->iface, iface))
			continue;
		if (sc->age < 0)
			snprintf(line, sizeof(line), "scan %s -\n", sc->iface);
		else
			snprintf(line, sizeof(line), "scan %s %ld\n", sc->iface, sc->age);
		buf_adds(out, line);
		for (int k = 0; k < m->nnet; k++) {
			const struct m_net *x = &m->nets[k];
			if (strcmp(x->iface, sc->iface))
				continue;
			snprintf(line, sizeof(line), "network %s %s %d %d %s %s %s\n",
			         x->iface, x->bssid, x->freq, x->signal, x->security,
			         x->profile, x->ssid);
			buf_adds(out, line);
		}
	}
}

static int sn_print(struct buf *out) {
	int rc = out->oom ? 1 : 0;
	if (!rc && out->n)
		fwrite(out->s, 1, out->n, stdout);
	buf_free(out);
	return rc;
}

static int sn_list(struct call *c, const char *iface) {
	char line[PROTO_LINE];
	snprintf(line, sizeof(line), "NETWORKS%s%s", iface ? " " : "",
	         iface ? iface : "");
	if (call_send(c, REQ_NETWORKS, line) < 0 || call_wait(c) < 0)
		return 1;
	struct buf out = {0};
	subnet_networks_format(&c->m, iface, &out);
	return sn_print(&out);
}

static int sn_simple(const struct run_env *env, enum req r, const char *line) {
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = call_send(&c, r, line) < 0 || call_wait(&c) < 0 ? 1 : 0;
	call_close(&c);
	return rc;
}

int subnet_networks(const struct run_env *env, char **args, int n) {
	const char *iface = n ? args[0] : NULL;
	if (iface && !subnet_iface_ok(iface))
		return sn_usage("interface");
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = sn_list(&c, iface);
	call_close(&c);
	return rc;
}

static int sn_scan(struct call *c, const char *iface) {
	char line[PROTO_LINE];
	snprintf(line, sizeof(line), "SCAN%s%s", iface ? " " : "",
	         iface ? iface : "");
	if (call_send(c, REQ_OTHER, "SUBSCRIBE") < 0 ||
	    call_send(c, REQ_OTHER, line) < 0 || call_wait(c) < 0)
		return 1;
	for (;;) {
		if (call_until(c, MODEL_NETWORKS_STALE, SUBNET_SCAN_MS) < 0)
			return 1;
		if (!iface || !strcmp(c->m.scanned, iface))
			break;
		c->changed &= ~MODEL_NETWORKS_STALE;
	}
	return sn_list(c, iface);
}

int subnet_scan(const struct run_env *env, char **args, int n) {
	const char *iface = n ? args[0] : NULL;
	if (iface && !subnet_iface_ok(iface))
		return sn_usage("interface");
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = sn_scan(&c, iface);
	call_close(&c);
	return rc;
}

static const char *sn_text(const char *name) {
	if (strlen(name) > 4 && strspn(name, "0123456789") == 3 && name[3] == '-')
		return name + 4;
	return name;
}

int subnet_secret(const char *ssid, char *out, size_t size) {
	struct termios old, raw;
	int tty = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &old) == 0;
	if (tty) {
		fprintf(stderr, "password for %s: ", ssid);
		raw = old;
		raw.c_lflag &= ~(tcflag_t)ECHO;
		tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
	}
	size_t n = 0;
	char ch;
	int r = 0;
	while ((r = (int)read(STDIN_FILENO, &ch, 1)) == 1 && ch != '\n')
		if (n + 1 < size)
			out[n++] = ch;
	out[n] = '\0';
	if (tty) {
		tcsetattr(STDIN_FILENO, TCSAFLUSH, &old);
		fputc('\n', stderr);
	}
	if (!n) {
		fprintf(stderr, "icelink: no password\n");
		return -1;
	}
	return (int)n;
}

static int sn_by_profile(struct call *c, const char *name, const char *iface,
                         const char **found) {
	const struct m_prof *hit[MODEL_PROFILES];
	int nh = 0;
	*found = NULL;
	for (int i = 0; i < c->m.nprof; i++) {
		const struct m_prof *p = &c->m.profs[i];
		if (!strcmp(p->name, name)) {
			*found = p->name;
			return 0;
		}
		if (!strcmp(sn_text(p->name), name) &&
		    (!iface || !strcmp(p->iface, iface) || !strcmp(p->iface, "*")))
			hit[nh++] = p;
	}
	if (nh == 1)
		*found = hit[0]->name;
	if (nh > 1) {
		fprintf(stderr, "icelink: several profiles match:");
		for (int i = 0; i < nh; i++)
			fprintf(stderr, " %s", hit[i]->name);
		fputc('\n', stderr);
		return -1;
	}
	return 0;
}

static const struct m_net *sn_by_network(struct call *c, const char *name,
                                         const char *iface, int *several) {
	const struct m_net *best[MODEL_IFACES];
	int nb = 0;
	char ssid[MODEL_SSID];
	*several = 0;
	for (int i = 0; i < c->m.nnet; i++) {
		const struct m_net *x = &c->m.nets[i];
		int len = proto_decode(x->ssid, ssid, sizeof(ssid));
		if (len < 0 || strcmp(x->ssid, "-") == 0 ||
		    (size_t)len != strlen(name) || memcmp(ssid, name, (size_t)len) ||
		    (iface && strcmp(x->iface, iface)))
			continue;
		int k = 0;
		while (k < nb && strcmp(best[k]->iface, x->iface))
			k++;
		if (k == nb && nb < MODEL_IFACES)
			best[nb++] = x;
		else if (k < nb && x->signal > best[k]->signal)
			best[k] = x;
	}
	if (nb > 1) {
		fprintf(stderr, "icelink: several interfaces see %s:", name);
		for (int i = 0; i < nb; i++)
			fprintf(stderr, " %s", best[i]->iface);
		fputc('\n', stderr);
		*several = 1;
		return NULL;
	}
	return nb ? best[0] : NULL;
}

static int sn_supported(const char *sec) {
	return !strcmp(sec, "open") || !strcmp(sec, "wpa2") ||
	       !strcmp(sec, "wpa3") || !strcmp(sec, "wpa2/wpa3");
}

static int sn_create(struct call *c, const struct m_net *x, char *name,
                     size_t size) {
	static char line[PROTO_LINE], enc[3 * SUBNET_PASS + 1];
	char pass[SUBNET_PASS], ssid[MODEL_SSID];
	int n = snprintf(line, sizeof(line), "PROFILE-NEW interface %s ssid %s",
	                 x->iface, x->ssid);
	if (strcmp(x->security, "open")) {
		if (proto_decode(x->ssid, ssid, sizeof(ssid)) < 0)
			snprintf(ssid, sizeof(ssid), "%s", x->ssid);
		int len = subnet_secret(ssid, pass, sizeof(pass));
		if (len < 0)
			return -1;
		int e = proto_encode(pass, (size_t)len, enc, sizeof(enc));
		explicit_bzero(pass, sizeof(pass));
		if (e >= 0)
			snprintf(line + n, sizeof(line) - (size_t)n, " passphrase %s", enc);
		explicit_bzero(enc, sizeof(enc));
	}
	int rc = call_send(c, REQ_NEW, line);
	explicit_bzero(line, sizeof(line));
	if (rc < 0 || call_wait(c) < 0)
		return -1;
	snprintf(name, size, "%s", c->m.created);
	return name[0] ? 0 : -1;
}

static int sn_connect(struct call *c, const char *name, const char *iface) {
	const char *found;
	char made[MODEL_NAME], line[PROTO_LINE];
	if (call_send(c, REQ_PROFILES, "PROFILES") < 0 || call_wait(c) < 0 ||
	    sn_by_profile(c, name, iface, &found) < 0)
		return 1;
	const char *on = iface;
	if (!found) {
		int several;
		if (call_send(c, REQ_NETWORKS, "NETWORKS") < 0 || call_wait(c) < 0)
			return 1;
		const struct m_net *x = sn_by_network(c, name, iface, &several);
		if (several)
			return 1;
		if (!x) {
			fprintf(stderr, "icelink: no profile or network %s\n", name);
			return 1;
		}
		if (!sn_supported(x->security)) {
			fprintf(stderr, "icelink: %s networks are not supported\n",
			        x->security);
			return 1;
		}
		if (sn_create(c, x, made, sizeof(made)) < 0)
			return 1;
		found = made;
		on = x->iface;
	}
	snprintf(line, sizeof(line), "CONNECT %s%s%s", found, on ? " " : "",
	         on ? on : "");
	if (call_send(c, REQ_OTHER, line) < 0 || call_wait(c) < 0)
		return 1;
	printf("%s\n", found);
	return 0;
}

int subnet_connect(const struct run_env *env, char **args, int n) {
	const char *iface = n > 1 ? args[1] : NULL;
	if (iface && !subnet_iface_ok(iface))
		return sn_usage("interface");
	static struct call c;
	if (call_open(&c, env->netd) < 0)
		return 1;
	int rc = sn_connect(&c, args[0], iface);
	call_close(&c);
	return rc;
}

int subnet_disconnect(const struct run_env *env, char **args, int n) {
	(void)n;
	char line[PROTO_LINE];
	if (!subnet_iface_ok(args[0]))
		return sn_usage("interface");
	snprintf(line, sizeof(line), "DISCONNECT %s", args[0]);
	return sn_simple(env, REQ_OTHER, line);
}

int subnet_wifi(const struct run_env *env, char **args, int n) {
	(void)n;
	if (strcmp(args[0], "on") && strcmp(args[0], "off"))
		return sn_usage("value, on or off");
	return sn_simple(env, REQ_AIRPLANE,
	                 strcmp(args[0], "on") ? "AIRPLANE on" : "AIRPLANE off");
}

static void sn_join(char (*items)[VIRT_ITEM], int n, char *out, size_t size) {
	size_t k = 0;
	out[0] = '\0';
	for (int i = 0; i < n && k + 1 < size; i++)
		k +=
		    (size_t)snprintf(out + k, size - k, "%s%s", i ? "," : "", items[i]);
	if (!n)
		snprintf(out, size, "-");
}

void subnet_virtual_format(const struct m_virt *v, int n, struct buf *out) {
	char addrs[VIRT_ADDRS * VIRT_ITEM], line[sizeof(addrs) + 6 * VIRT_NAME];
	for (int i = 0; i < n; i++) {
		sn_join((char (*)[VIRT_ITEM])v[i].addr, v[i].naddr, addrs,
		        sizeof(addrs));
		snprintf(line, sizeof(line), "%s %s %s %s %s %s\n", v[i].name,
		         v[i].kind[0] ? v[i].kind : "-", v[i].state,
		         v[i].master[0] ? v[i].master : "-", v[i].by[0] ? v[i].by : "-",
		         addrs);
		buf_adds(out, line);
	}
}

static int sn_ip(const struct run_env *env, char *what, char *out,
                 size_t size) {
	char *argv[] = {what, "show"};
	int status = -1;
	if (launch_run(env->launch, LAUNCH_IP, LAUNCH_CAPTURE, 2, argv, out, size,
	               &status) < 0 ||
	    status != 0) {
		fprintf(stderr, "icelink: tundra-ip failed\n");
		return -1;
	}
	return 0;
}

int subnet_virtual(const struct run_env *env, char **args, int n) {
	(void)args;
	(void)n;
	static char text[LAUNCH_OUT + 1];
	static struct m_virt v[VIRT_MAX];
	if (sn_ip(env, "link", text, sizeof(text)) < 0)
		return 1;
	int nv = ipout_links(text, v, VIRT_MAX);
	if (sn_ip(env, "addr", text, sizeof(text)) < 0)
		return 1;
	ipout_addrs(text, v, nv);
	struct buf out = {0};
	subnet_virtual_format(v, nv, &out);
	return sn_print(&out);
}
