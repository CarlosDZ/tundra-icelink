#include "tui.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "netd.h"
#include "scene.h"
#include "screen.h"
#include "sub.h"
#include "term.h"

#define TUI_ESC_MS 30
#define TUI_WAIT_MS 2000

struct tui {
	struct app a;
	struct scene sc;
	struct screen scr;
	struct netd nd;
	struct acts later;
	const struct run_env *env;
	int64_t now;
	int quit, dirty, sudo_wait, ip_later;
};

static volatile sig_atomic_t tui_resized;

static void tui_winch(int sig) {
	(void)sig;
	tui_resized = 1;
}

static int64_t clock_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void tui_ip_query(struct tui *t, const struct act *x) {
	static char out[LAUNCH_OUT + 1];
	char line[PROTO_LINE], *argv[LAUNCH_ARGS], *save = NULL;
	int argc = 0, status = -1;
	snprintf(line, sizeof(line), "%s", x->line);
	for (char *w = strtok_r(line, " ", &save); w && argc < LAUNCH_ARGS;
	     w = strtok_r(NULL, " ", &save))
		argv[argc++] = w;
	out[0] = '\0';
	if (!t->env->launch ||
	    launch_run(t->env->launch, LAUNCH_IP, LAUNCH_CAPTURE, argc, argv, out,
	               sizeof(out), &status) < 0 ||
	    status != 0)
		out[0] = '\0';
	app_ip(&t->a, x->ip, out);
}

static void tui_apply(struct tui *t, struct acts *acts);

static char *tui_file(const char *dir, const char *name, size_t max,
                      size_t *len) {
	char path[PATH_MAX];
	if (!dir ||
	    snprintf(path, sizeof(path), "%s/%s", dir, name) >= (int)sizeof(path))
		return NULL;
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return NULL;
	char *data = malloc(max + 1);
	size_t n = 0;
	ssize_t r = 1;
	while (data && n < max && (r = read(fd, data + n, max - n)) > 0)
		n += (size_t)r;
	close(fd);
	if (!data || r < 0 || n == max) {
		free(data);
		return NULL;
	}
	data[n] = '\0';
	*len = n;
	return data;
}

static int tui_map_one(const char *dir, const char *name, struct tormap *m) {
	size_t n = 0;
	char *toa = tui_file(dir, name, TORMAP_FILE, &n);
	if (toa && tormap_size((const unsigned char *)toa, n, &m->w, &m->h) == 0)
		buf_b64(&m->b64, (const unsigned char *)toa, n);
	free(toa);
	return m->b64.n && !m->b64.oom ? 0 : -1;
}

static const struct tormap *tui_map(const char *dir, int *count) {
	static const char *const name[TORMAP_SIZES] = {
	    "worldmap-small.toa", "worldmap.toa", "worldmap-large.toa"};
	static struct tormap m[TORMAP_SIZES];
	struct tormap *base = &m[1];
	size_t ncc = 0;
	char *cc = NULL;
	*count = 0;
	if (tui_map_one(dir, name[1], base) < 0 ||
	    !(cc = tui_file(dir, "countries", 64 * TORMAP_COUNTRIES, &ncc))) {
		free(cc);
		return NULL;
	}
	tormap_countries(base, cc);
	free(cc);
	int n = 0;
	for (int i = 0; i < TORMAP_SIZES; i++) {
		if (i != 1 && tui_map_one(dir, name[i], &m[i]) < 0)
			continue;
		if (i != 1)
			tormap_scale(&m[i], base);
		if (n != i)
			m[n] = m[i];
		n++;
	}
	*count = n;
	return m;
}

static int tui_askpass(void) {
	const char *v = getenv("SUDO_ASKPASS");
	return v && *v;
}

static void tui_sudo(struct tui *t, const struct act *x) {
	static char line[PROTO_LINE];
	char *argv[LAUNCH_ARGS], *save = NULL;
	int argc = 0;
	snprintf(line, sizeof(line), "%s", x->line);
	for (char *w = strtok_r(line, "\n", &save); w && argc < LAUNCH_ARGS;
	     w = strtok_r(NULL, "\n", &save))
		argv[argc++] = w;
	if (t->env->launch &&
	    launch_send(t->env->launch, LAUNCH_SUDO,
	                LAUNCH_ASKPASS | LAUNCH_CAPTURE, argc, argv) == 0) {
		t->sudo_wait = 1;
	} else {
		struct acts acts = {.n = 0};
		app_sudo_done(&t->a, -1, "icelink: cannot run sudo", &acts);
		tui_apply(t, &acts);
	}
	explicit_bzero(line, sizeof(line));
}

static void tui_sudo_done(struct tui *t) {
	static char out[LAUNCH_OUT + 1];
	struct acts acts = {.n = 0};
	int status;
	launch_recv(t->env->launch, out, sizeof(out), &status);
	t->sudo_wait = 0;
	app_sudo_done(&t->a, status, out, &acts);
	for (int q = 0; q < 3; q++)
		if (t->ip_later & (1 << q) && acts.n < APP_ACTS) {
			static const char *const what[] = {"link show", "addr show",
			                                   "route show"};
			struct act *x = &acts.a[acts.n++];
			memset(x, 0, sizeof(*x));
			x->kind = ACT_IP;
			x->ip = (enum ip_query)q;
			snprintf(x->line, sizeof(x->line), "%s", what[q]);
		}
	t->ip_later = 0;
	tui_apply(t, &acts);
}

static void tui_apply(struct tui *t, struct acts *acts) {
	for (int i = 0; i < acts->n; i++) {
		struct act *x = &acts->a[i];
		if (x->kind == ACT_QUIT)
			t->quit = 1;
		else if (x->kind == ACT_IP && t->sudo_wait)
			t->ip_later |= 1 << x->ip;
		else if (x->kind == ACT_IP)
			tui_ip_query(t, x);
		else if (x->kind == ACT_SUDO && !t->sudo_wait)
			tui_sudo(t, x);
		else if (x->kind == ACT_SEND && netd_send(&t->nd, x->line) == 0)
			model_sent(&t->a.m, x->req);
		if (x->secret)
			explicit_bzero(x->line, sizeof(x->line));
	}
	if (acts->n)
		t->dirty = 1;
}

static void tui_line(void *data, const char *line) {
	struct tui *t = data;
	app_line(&t->a, line, t->now, &t->later);
	t->dirty = 1;
}

static void tui_netd(struct tui *t, int readable) {
	struct acts acts = {.n = 0};
	if (readable && t->nd.fd >= 0) {
		t->later.n = 0;
		int r = netd_read(&t->nd, tui_line, t);
		tui_apply(t, &t->later);
		if (r < 0) {
			app_offline(&t->a);
			t->dirty = 1;
		}
	}
	if (t->nd.fd < 0 && netd_connect(&t->nd, t->now) > 0) {
		app_online(&t->a, &acts);
		tui_apply(t, &acts);
	}
	if (t->nd.fd < 0 && t->a.m.online) {
		app_offline(&t->a);
		t->dirty = 1;
	}
}

static void tui_key(struct tui *t, const struct key *k) {
	struct acts acts = {.n = 0};
	if (k->code == KEY_MOUSE) {
		const struct zone *z = scene_zone(&t->sc, k->x, k->y);
		app_click(&t->a, z ? z->kind : ZONE_NONE, z ? z->ref : 0, t->now,
		          &acts);
	} else if (k->code != KEY_NONE) {
		app_key(&t->a, k, t->now, &acts);
	}
	tui_apply(t, &acts);
	t->dirty = 1;
}

static size_t tui_keys(struct tui *t, char *buf, size_t n, int final) {
	size_t used = 0;
	while (used < n && !t->quit) {
		struct key k;
		size_t u = key_decode(buf + used, n - used, final, &k);
		if (!u)
			break;
		tui_key(t, &k);
		used += u;
	}
	return used;
}

static void tui_free(struct tui *t) {
	netd_close(&t->nd);
	scene_free(&t->sc);
	screen_forget(&t->scr);
}

static int sooner(int a, int b) {
	return a < 0 ? b : b < 0 ? a : a < b ? a : b;
}

int tui_run(const struct run_env *env) {
	static struct tui t;
	struct term tm;
	struct sigaction sa = {.sa_handler = tui_winch}, old;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGWINCH, &sa, &old);
	sigset_t block, mask;
	sigemptyset(&block);
	sigaddset(&block, SIGWINCH);
	sigprocmask(SIG_BLOCK, &block, &mask);
	sigdelset(&mask, SIGWINCH);
	int rc = 1;
	if (term_open(&tm, STDIN_FILENO, STDOUT_FILENO) < 0)
		goto out;
	int w, h;
	term_size(&tm, &w, &h);
	app_init(&t.a, w, h);
	t.a.askpass = tui_askpass();
	t.a.map = tui_map(env->share, &t.a.nmap);
	t.env = env;
	netd_init(&t.nd, env->netd);
	t.now = clock_ms();
	t.dirty = 1;
	tui_netd(&t, 0);
	char keys[4096];
	size_t nkeys = 0;
	for (;;) {
		t.now = clock_ms();
		if (tui_resized) {
			tui_resized = 0;
			term_size(&tm, &w, &h);
			app_resize(&t.a, w, h);
			screen_forget(&t.scr);
			t.dirty = 1;
		}
		if (t.dirty) {
			struct buf b = {0};
			t.dirty = 0;
			if (scene_build(&t.sc, &t.a, t.now) < 0 ||
			    screen_encode(&t.scr, &t.sc, &b) < 0 ||
			    term_put(tm.out, b.s, b.n) < 0) {
				buf_free(&b);
				fprintf(stderr, "icelink: the terminal failed\n");
				break;
			}
			buf_free(&b);
		}
		if (t.quit) {
			rc = 0;
			break;
		}
		struct acts tick = {.n = 0};
		app_tick(&t.a, t.now, &tick);
		tui_apply(&t, &tick);
		int wait = sooner(t.sc.next_ms, app_next_ms(&t.a, t.now));
		if (t.nd.fd < 0)
			wait = sooner(wait, (int)(t.nd.retry_at - t.now));
		if (nkeys)
			wait = sooner(wait, TUI_ESC_MS);
		struct pollfd p[3] = {{tm.in, POLLIN, 0},
		                      {t.nd.fd, POLLIN, 0},
		                      {t.sudo_wait ? env->launch->fd : -1, POLLIN, 0}};
		struct timespec ts = {wait / 1000, (long)(wait % 1000) * 1000000};
		int r = ppoll(p, 3, wait < 0 ? NULL : &ts, &mask);
		if (r < 0 && errno != EINTR)
			break;
		t.now = clock_ms();
		if (r > 0 && p[0].revents) {
			ssize_t k = read(tm.in, keys + nkeys, sizeof(keys) - nkeys);
			if (k <= 0 && !(k < 0 && errno == EINTR))
				break;
			nkeys += k > 0 ? (size_t)k : 0;
		}
		size_t used =
		    tui_keys(&t, keys, nkeys, r == 0 || nkeys == sizeof(keys));
		memmove(keys, keys + used, nkeys - used);
		nkeys -= used;
		tui_netd(&t, r > 0 && p[1].revents);
		if (r > 0 && p[2].revents && t.sudo_wait)
			tui_sudo_done(&t);
		if (r == 0)
			t.dirty = 1;
	}
	term_close(&tm);
out:
	tui_free(&t);
	sigprocmask(SIG_UNBLOCK, &block, NULL);
	sigaction(SIGWINCH, &old, NULL);
	return rc;
}

#ifdef ICELINK_TEST
static void tui_wait(struct tui *t) {
	int64_t until = clock_ms() + TUI_WAIT_MS;
	while ((t->nd.fd >= 0 && t->a.m.npending) || t->sudo_wait) {
		int left = (int)(until - clock_ms());
		struct pollfd p[2] = {
		    {t->nd.fd, POLLIN, 0},
		    {t->sudo_wait ? t->env->launch->fd : -1, POLLIN, 0}};
		if (left <= 0 || poll(p, 2, left) <= 0)
			break;
		if (p[0].revents)
			tui_netd(t, 1);
		if (p[1].revents && t->sudo_wait)
			tui_sudo_done(t);
	}
}

static void tui_show(struct tui *t) {
	char row[4096];
	if (scene_build(&t->sc, &t->a, t->now) < 0)
		return;
	for (int y = 0; y < t->sc.h; y++)
		if (scene_row(&t->sc, y, row, sizeof(row)) >= 0)
			printf("%s\n", row);
	for (int i = 0; i < t->sc.nl; i++) {
		struct buf b = {0};
		screen_layer(&t->sc, &t->sc.l[i], &b);
		printf("at %d %d %s\n", t->sc.l[i].col, t->sc.l[i].row, b.s ? b.s : "");
		buf_free(&b);
	}
	printf("--\n");
	fflush(stdout);
}

static void tui_ip(struct tui *t, char *line) {
	char *argv[LAUNCH_ARGS], *save = NULL;
	int argc = 0, status;
	for (char *w = strtok_r(line, " ", &save); w && argc < LAUNCH_ARGS;
	     w = strtok_r(NULL, " ", &save))
		argv[argc++] = w;
	static char out[LAUNCH_OUT + 1];
	int r = launch_run(t->env->launch, LAUNCH_IP, LAUNCH_CAPTURE, argc, argv,
	                   out, sizeof(out), &status);
	printf("%sstatus %d%s\n--\n", out, status, r < 0 ? " refused" : "");
	fflush(stdout);
}

int tui_headless(const struct run_env *env, int w, int h) {
	static struct tui t;
	char line[1024], keys[1024];
	app_init(&t.a, w, h);
	t.a.askpass = tui_askpass();
	t.a.map = tui_map(env->share, &t.a.nmap);
	t.env = env;
	netd_init(&t.nd, env->netd);
	tui_netd(&t, 0);
	while (!t.quit && fgets(line, sizeof(line), stdin)) {
		line[strcspn(line, "\n")] = '\0';
		long ms;
		int x, y;
		if (!strncmp(line, "keys ", 5)) {
			int n = proto_decode(line + 5, keys, sizeof(keys));
			if (n > 0)
				tui_keys(&t, keys, (size_t)n, 1);
		} else if (sscanf(line, "click %d %d", &x, &y) == 2) {
			struct key k = {
			    .code = KEY_MOUSE, .type = KEY_PRESS, .x = x, .y = y};
			scene_build(&t.sc, &t.a, t.now);
			tui_key(&t, &k);
		} else if (sscanf(line, "time %ld", &ms) == 1) {
			t.now = ms;
			struct acts tick = {.n = 0};
			app_tick(&t.a, t.now, &tick);
			tui_apply(&t, &tick);
		} else if (!strcmp(line, "wait")) {
			tui_wait(&t);
		} else if (!strcmp(line, "show")) {
			tui_show(&t);
		} else if (!strcmp(line, "ids")) {
			printf("gid %u egid %u\n--\n", (unsigned)getgid(),
			       (unsigned)getegid());
			fflush(stdout);
		} else if (!strcmp(line, "exec")) {
			fflush(stdout);
			execl("/bin/true", "true", (char *)NULL);
			printf("exec ran\n--\n");
		} else if (!strncmp(line, "ip ", 3)) {
			tui_ip(&t, line + 3);
		} else if (!strcmp(line, "model")) {
			struct buf b = {0};
			sub_status_format(&t.a.m, &b);
			printf("%s--\n", b.s ? b.s : "");
			buf_free(&b);
		}
	}
	tui_free(&t);
	return 0;
}
#endif
