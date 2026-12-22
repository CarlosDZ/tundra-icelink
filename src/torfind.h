#ifndef ICELINK_TORFIND_H
#define ICELINK_TORFIND_H

#include "model.h"

int torfind_match(const struct m_circ *c, const char *text);
const char *torfind_profile(const struct model *m);

#endif
