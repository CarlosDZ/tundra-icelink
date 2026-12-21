#ifndef ICELINK_TERM_H
#define ICELINK_TERM_H

#include <stddef.h>
#include <termios.h>

struct term {
	int in, out, raw;
	struct termios saved;
};

int term_open(struct term *t, int in, int out);
void term_close(struct term *t);
void term_size(const struct term *t, int *w, int *h);
int term_put(int fd, const char *s, size_t n);

#endif
