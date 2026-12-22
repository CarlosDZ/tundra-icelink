#ifndef ICELINK_SUBPROF_H
#define ICELINK_SUBPROF_H

#include "sub.h"

void subprof_list_format(const struct model *m, struct buf *out);
int subprof_encode(const char *key, const char *value, char *out, size_t size);
int subprof_profiles(const struct run_env *env, char **args, int n);
int subprof_show(const struct run_env *env, char **args, int n);
int subprof_keys(const struct run_env *env, char **args, int n);
int subprof_new(const struct run_env *env, char **args, int n);
int subprof_set(const struct run_env *env, char **args, int n);
int subprof_rename(const struct run_env *env, char **args, int n);
int subprof_order(const struct run_env *env, char **args, int n);
int subprof_delete(const struct run_env *env, char **args, int n);
int subprof_fingerprint(const struct run_env *env, char **args, int n);
int subprof_base(const struct run_env *env, char **args, int n);
int subprof_base_set(const struct run_env *env, char **args, int n);

#endif
