#ifndef ICELINK_PROFILES_H
#define ICELINK_PROFILES_H

#include "app.h"

#define PROF_ROWS (MODEL_PROFILES + MODEL_BASES)
#define OPT_OTHER "other\xe2\x80\xa6"
#define OPT_UNSET "unset"
#define OPT_PRIVATE "private"

enum prow_kind { PR_PROFILE, PR_BASE };

struct prow {
	enum prow_kind kind;
	int ref;
	char key[PROF_ROWKEY];
};

enum erow_kind { ER_KEY, ER_ADD };

struct erow {
	enum erow_kind kind;
	const struct m_key *k;
	char key[MODEL_NAME];
};

void profiles_open(struct app *a, int64_t now, struct acts *out);
void profiles_key(struct app *a, const struct key *k, int64_t now,
                  struct acts *out);
void profiles_click(struct app *a, enum zone_kind kind, int ref, int64_t now,
                    struct acts *out);
void profiles_changed(struct app *a, int changed, struct acts *out);
void profiles_sudo_done(struct app *a, int status, const char *text,
                        struct acts *out);
int profiles_list(const struct app *a, struct prow *rows, int max);
int profiles_cursor(const struct app *a, const struct prow *rows, int n);
int profiles_erows(const struct app *a, struct erow *rows, int max);
int profiles_options(const struct app *a, const struct erow *r,
                     char (*opts)[MODEL_VALUE], int max);
const char *profiles_value(const struct draft *d, const char *key);
int profiles_choice(const struct app *a, const struct erow *r,
                    char (*opts)[MODEL_VALUE], int n);
int profiles_binary(const struct m_key *k);
int profiles_listed(const struct erow *r);
int profiles_binary_on(const struct m_key *k, const char *value);
int profiles_dirty(const struct draft *d);
int profiles_active(const struct model *m, const char *name);
const char *profiles_file(const struct draft *d);

#endif
