#include "ipout.h"

#include <stdio.h>
#include <string.h>

static const char *ipo_next_line(const char *p, char *line, size_t size) {
	if (!*p)
		return NULL;
	size_t n = strcspn(p, "\n");
	snprintf(line, size, "%.*s", (int)(n < size ? n : size - 1), p);
	return p + n + (p[n] == '\n');
}

static void ipo_after(const char *s, const char *key, char *out, size_t size) {
	const char *p = strstr(s, key);
	out[0] = '\0';
	if (!p)
		return;
	p += strlen(key);
	size_t n = strcspn(p, " ");
	snprintf(out, size, "%.*s", (int)n, p);
}

int ipout_links(const char *text, struct m_virt *v, int max) {
	char line[512], type[VIRT_NAME];
	int n = 0;
	for (const char *p = text;
	     n < max && (p = ipo_next_line(p, line, sizeof(line)));) {
		struct m_virt *x = &v[n];
		memset(x, 0, sizeof(*x));
		int idx;
		if (sscanf(line, "%d - %31s %31s %31s %31s", &idx, x->name, x->state,
		           x->mac, type) != 5)
			continue;
		const char *tail = strchr(line, '>');
		tail = tail ? tail + 1 : "";
		ipo_after(tail, " master ", x->master, sizeof(x->master));
		ipo_after(tail, " kind ", x->kind, sizeof(x->kind));
		ipo_after(tail, " by ", x->by, sizeof(x->by));
		if (!strcmp(type, "loopback") || (!x->kind[0] && !x->by[0]))
			continue;
		n++;
	}
	return n;
}

static struct m_virt *ipo_find(struct m_virt *v, int n, const char *line) {
	const char *s = line + strspn(line, "\t");
	size_t len = strlen(s);
	if (!len || s[len - 1] != ':' || strchr(s, ' '))
		return NULL;
	for (int i = 0; i < n; i++)
		if (strlen(v[i].name) == len - 1 && !strncmp(v[i].name, s, len - 1))
			return &v[i];
	return NULL;
}

static int ipo_heading(const char *line) {
	const char *s = line + strspn(line, "\t");
	size_t len = strlen(s);
	return len && s[len - 1] == ':' && !strchr(s, ' ');
}

void ipout_addrs(const char *text, struct m_virt *v, int n) {
	char line[512];
	struct m_virt *cur = NULL;
	for (const char *p = text; (p = ipo_next_line(p, line, sizeof(line)));) {
		if (ipo_heading(line)) {
			cur = ipo_find(v, n, line);
			continue;
		}
		char addr[VIRT_ITEM];
		if (!cur || line[0] != '\t' || line[1] == '\t' ||
		    sscanf(line, "%63s", addr) != 1 || cur->naddr == VIRT_ADDRS)
			continue;
		snprintf(cur->addr[cur->naddr++], VIRT_ITEM, "%s", addr);
	}
}

void ipout_routes(const char *text, struct m_virt *v, int n) {
	char line[512];
	struct m_virt *cur = NULL;
	for (const char *p = text; (p = ipo_next_line(p, line, sizeof(line)));) {
		if (ipo_heading(line)) {
			cur = ipo_find(v, n, line);
			continue;
		}
		const char *r = strchr(line, ']');
		if (!cur || !r || cur->nroute == VIRT_ROUTES)
			continue;
		r += 1 + strspn(r + 1, " ");
		snprintf(cur->route[cur->nroute++], VIRT_ITEM, "%s", r);
	}
}
