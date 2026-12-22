#ifndef ICELINK_SUBRULE_H
#define ICELINK_SUBRULE_H

#include "sub.h"

#define SUBRULE_KEYS 6

void subrule_format(const struct model *m, struct buf *out);
int subrule_rules(const struct run_env *env, char **args, int n);
int subrule_add(const struct run_env *env, char **args, int n);
int subrule_set(const struct run_env *env, char **args, int n);
int subrule_delete(const struct run_env *env, char **args, int n);
int subrule_order(const struct run_env *env, char **args, int n);
int subrule_onion(const struct run_env *env, char **args, int n);
int subrule_out(const struct run_env *env, char **args, int n);

#endif
