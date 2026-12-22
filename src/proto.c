#include "proto.h"

#include <stdio.h>
#include <string.h>

static const char *skip(const char *p) {
	while (*p == ' ')
		p++;
	return p;
}

static int copy(const char *p, size_t n, char *out, size_t size) {
	if (n >= size)
		return -1;
	memcpy(out, p, n);
	out[n] = '\0';
	return 0;
}

int proto_word(const char *line, int n, char *out, size_t size) {
	const char *p = skip(line);
	for (int i = 0; *p; i++) {
		size_t len = strcspn(p, " ");
		if (i == n)
			return copy(p, len, out, size);
		p = skip(p + len);
	}
	return -1;
}

int proto_field(const char *line, int from, const char *key, char *out,
                size_t size) {
	const char *p = skip(line);
	size_t klen = strlen(key);
	for (int i = 0; *p; i++) {
		size_t len = strcspn(p, " ");
		int at_key = i >= from && (i - from) % 2 == 0;
		if (at_key && len == 2 && !strncmp(p, "--", 2))
			return -1;
		const char *v = skip(p + len);
		size_t vlen = strcspn(v, " ");
		if (at_key && len == klen && !strncmp(p, key, klen) && *v)
			return copy(v, vlen, out, size);
		p = v;
	}
	return -1;
}

const char *proto_after(const char *line, int from) {
	const char *p = skip(line);
	for (int i = 0; *p; i++) {
		size_t len = strcspn(p, " ");
		if (i >= from && (i - from) % 2 == 0 && len == 2 &&
		    !strncmp(p, "--", 2))
			return skip(p + len);
		p = skip(p + len);
	}
	return NULL;
}

static int hex(char c) {
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

int proto_decode(const char *in, char *out, size_t size) {
	size_t n = 0;
	for (const char *p = in; *p; p++) {
		int c = (unsigned char)*p;
		if (c == '%') {
			int a = hex(p[1]), b = a < 0 ? -1 : hex(p[2]);
			if (b < 0 || (a == 0 && b == 0))
				return -1;
			c = a * 16 + b;
			p += 2;
		}
		if (n + 1 >= size)
			return -1;
		out[n++] = (char)c;
	}
	if (!size)
		return -1;
	out[n] = '\0';
	return (int)n;
}

static int bare(unsigned char c) {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
	       (c >= '0' && c <= '9') || strchr("._:@,/-", c);
}

int proto_encode(const char *in, size_t n, char *out, size_t size) {
	size_t k = 0;
	for (size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)in[i];
		int keep = c && bare(c) && !(i == 0 && c == '-');
		if (k + (keep ? 1 : 3) >= size)
			return -1;
		if (keep)
			out[k++] = (char)c;
		else
			k += (size_t)snprintf(out + k, size - k, "%%%02X", c);
	}
	if (!size)
		return -1;
	out[k] = '\0';
	return (int)k;
}

int proto_is(const char *line, const char *word) {
	size_t n = strlen(word);
	return !strncmp(line, word, n) && (line[n] == ' ' || line[n] == '\0');
}
