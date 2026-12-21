#ifndef ICELINK_TUI_H
#define ICELINK_TUI_H

struct run_env;

int tui_run(const struct run_env *env);
int tui_headless(const struct run_env *env, int w, int h);

#endif
