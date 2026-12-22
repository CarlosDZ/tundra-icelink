#ifndef ICELINK_SUBTOR_H
#define ICELINK_SUBTOR_H

#include "sub.h"

int subtor_status(const struct run_env *env, char **args, int n);
int subtor_on(const struct run_env *env, char **args, int n);
int subtor_off(const struct run_env *env, char **args, int n);
int subtor_profile(const struct run_env *env, char **args, int n);
int subtor_circuits(const struct run_env *env, char **args, int n);
int subtor_newnym(const struct run_env *env, char **args, int n);
int subtor_bridges(const struct run_env *env, char **args, int n);

#endif
