#include "term.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define TERM_ENTER                                                             \
	"\x1b[?1049h\x1b[?25l\x1b[?1000h\x1b[?1006h\x1b[?2004h\x1b[>3u"
#define TERM_LEAVE                                                             \
	"\x1b_frost clear\x1b\\\x1b[<u\x1b[?2004l\x1b[?1006l\x1b[?1000l\x1b[0m"    \
	"\x1b[?25h\x1b[?1049l"

int term_put(int fd, const char *s, size_t n) {
	while (n) {
		ssize_t w = write(fd, s, n);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		s += w;
		n -= (size_t)w;
	}
	return 0;
}

int term_open(struct term *t, int in, int out) {
	memset(t, 0, sizeof(*t));
	t->in = in;
	t->out = out;
	if (tcgetattr(in, &t->saved) < 0) {
		perror("tcgetattr error");
		return -1;
	}
	struct termios r = t->saved;
	r.c_iflag &= ~(tcflag_t)(BRKINT | ICRNL | INLCR | IGNCR | ISTRIP | IXON);
	r.c_lflag &= ~(tcflag_t)(ECHO | ICANON | ISIG | IEXTEN);
	r.c_cc[VMIN] = 1;
	r.c_cc[VTIME] = 0;
	if (tcsetattr(in, TCSADRAIN, &r) < 0) {
		perror("tcsetattr error");
		return -1;
	}
	t->raw = 1;
	return term_put(out, TERM_ENTER, sizeof(TERM_ENTER) - 1);
}

void term_close(struct term *t) {
	if (!t->raw)
		return;
	t->raw = 0;
	term_put(t->out, TERM_LEAVE, sizeof(TERM_LEAVE) - 1);
	tcsetattr(t->in, TCSADRAIN, &t->saved);
}

void term_size(const struct term *t, int *w, int *h) {
	struct winsize ws;
	*w = 80;
	*h = 24;
	if (ioctl(t->out, TIOCGWINSZ, &ws) == 0) {
		if (ws.ws_col > 0)
			*w = ws.ws_col;
		if (ws.ws_row > 0)
			*h = ws.ws_row;
	}
}
