#ifndef ICELINK_TEXT_H
#define ICELINK_TEXT_H

#include <stddef.h>
#include <stdint.h>

struct buf {
	char *s;
	size_t n, cap;
	int oom;
};

void buf_add(struct buf *b, const char *s, size_t n);
void buf_adds(struct buf *b, const char *s);
void buf_addc(struct buf *b, char c);
char *buf_take(struct buf *b);

struct b64s {
	struct buf *b;
	unsigned v;
	int n;
};

void b64_byte(struct b64s *e, unsigned char c);
void b64_end(struct b64s *e);
void buf_b64(struct buf *b, const unsigned char *p, size_t n);
void buf_free(struct buf *b);

size_t utf8_decode(const char *s, size_t n, uint32_t *cp);
size_t utf8_encode(uint32_t cp, char *out);
int text_width(const char *s, size_t n);
size_t text_fit(const char *s, size_t n, int cols);

#endif
