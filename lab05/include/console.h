#ifndef LAB05_CONSOLE_H
#define LAB05_CONSOLE_H

#include "contracts.h"

typedef int (*SwitchFunction)(IntegralFunction *, TranslationFunction *);

int run_console(IntegralFunction integral, TranslationFunction translate, SwitchFunction change);

#endif
