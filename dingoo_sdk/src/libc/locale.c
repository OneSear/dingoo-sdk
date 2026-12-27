#include "locale.h"
#include <string.h>

// TODO - Offer a selection of locales.
struct lconv _locale = {
	".", ",", "\3",
	"GBP", "£",
	".", ",", "\3",
	"", "-",
	2, 2,
	1, 0, 1, 0, 1, 1,
	1, 0, 1, 0, 1, 1
	};



struct lconv* localeconv() {
	return &_locale;
}

// There is only the "C" locale, which is also the one of the user (""). The programs which ask for its name (NULL) use the answer as a string.
char* setlocale(int category, const char* locale) {
	(void)category;
	if((locale != NULL) && (*locale != '\0') && (strcmp(locale, "C") != 0) && (strcmp(locale, "POSIX") != 0))
		return NULL;
	return "C";
}
