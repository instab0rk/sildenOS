#ifndef LOCALE_H
#define LOCALE_H
#include "libc.h"
struct lconv { char *decimal_point; }; struct lconv *localeconv(void);
#define strcoll strcmp
#endif
