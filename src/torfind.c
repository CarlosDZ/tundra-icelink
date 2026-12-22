#include "torfind.h"

#include <ctype.h>
#include <string.h>

static void tf_lower(char *s) {
	for (; *s; s++)
		*s = (char)tolower((unsigned char)*s);
}

static int tf_has(const char *encoded, const char *text) {
	char plain[TOR_TEXT], want[TOR_TEXT];
	size_t n = strlen(text);
	if (!strcmp(encoded, "-") || n >= sizeof(want))
		return 0;
	int len = proto_decode(encoded, plain, sizeof(plain));
	if (len <= 0)
		return 0;
	plain[len] = '\0';
	memcpy(want, text, n + 1);
	tf_lower(plain);
	tf_lower(want);
	return strstr(plain, want) != NULL;
}

int torfind_match(const struct m_circ *c, const char *text) {
	return !text || !*text || tf_has(c->program, text) ||
	       tf_has(c->target, text);
}

const char *torfind_profile(const struct model *m) {
	const struct m_iface *f = model_iface(m, m->t.tor.iface);
	if (f && !strcmp(f->state, "connected") && strcmp(f->profile, "-"))
		return f->profile;
	const char *found = NULL;
	for (int i = 0; i < m->nif; i++)
		if (!strcmp(m->ifs[i].state, "connected") &&
		    strcmp(m->ifs[i].profile, "-")) {
			if (found)
				return NULL;
			found = m->ifs[i].profile;
		}
	return found;
}
