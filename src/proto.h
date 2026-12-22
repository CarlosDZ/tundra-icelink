#ifndef ICELINK_PROTO_H
#define ICELINK_PROTO_H

#include <stddef.h>

#define PROTO_TOKEN 64
#define PROTO_LINE 1024

int proto_word(const char *line, int n, char *out, size_t size);
int proto_field(const char *line, int from, const char *key, char *out,
                size_t size);
const char *proto_after(const char *line, int from);
int proto_decode(const char *in, char *out, size_t size);
int proto_encode(const char *in, size_t n, char *out, size_t size);
int proto_is(const char *line, const char *word);

#endif
