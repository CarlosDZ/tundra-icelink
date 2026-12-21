#ifndef ICELINK_SPAWN_H
#define ICELINK_SPAWN_H

#include <stddef.h>

#define SPAWN_OUT_MAX (64 << 10)
#define SPAWN_TIMEOUT_MS 120000

int spawn_drop(void);
int spawn_capture(char *const argv[], char **out, size_t *len, int *status);
int spawn_wait(char *const argv[], int *status);

#endif
