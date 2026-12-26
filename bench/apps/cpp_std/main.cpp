/* C++ : fonctions C dans l'espace std avec STLport, fonctions C ajoutées au SDK, et new quand la mémoire manque.
 * Avec le SDK d'avant, cet essai ne se compile pas. */
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <new>
#include <string>
#include <vector>
extern "C" void text(const char* s);

static void ok(const char* what, bool good) {
	text(what);
	text(good ? " : ok\n" : " : FAUX\n");
}

static int compare(const void* a, const void* b) { return std::strcmp(*(const char* const*)a, *(const char* const*)b); }
static bool order(const std::string& a, const std::string& b) { return a < b; }
static void strings() {
	const char* name[] = {"poire", "abricot", "figue", "cerise"};
	const char* key = "figue";
	char b[16];
	ok("std::strlen(), strcmp(), strchr(), memcpy()",
	    std::strlen("abc") == 3 && std::strcmp("a", "b") < 0 && *std::strchr("abc", 'b') == 'b' && std::memcpy(b, "x", 2) == b);
	std::qsort(name, 4, sizeof name[0], compare);
	ok("std::qsort() et bsearch()", std::strcmp(name[0], "abricot") == 0 && std::strcmp(name[3], "poire") == 0 &&
	                                     std::bsearch(&key, name, 4, sizeof name[0], compare) == &name[2]);
	std::vector<std::string> list(name, name + 4);
	std::reverse(list.begin(), list.end());
	std::sort(list.begin(), list.end(), order);
	ok("std::vector et std::string", list.size() == 4 && list[1] == "cerise" && list[1] + "s" == "cerises");
	ok("std::strtol(), atoi(), strtod(), abs()",
	    std::strtol("0x1F", NULL, 0) == 31 && std::atoi("-7") == -7 && std::strtod("2.5", NULL) == 2.5 && std::abs(-3) == 3);
	ok("std::getenv() et strerror()", std::getenv("HOME") == NULL && std::strlen(std::strerror(2)) > 0);
}

static void numbers() {
	const float two = 2;
	/* Les versions float : le compilateur choisit d'après le type. */
	ok("std::sqrt(), sin(), pow(), abs() en float", sizeof std::sqrt(two) == sizeof(float) && std::sqrt(two) == sqrtf(two) &&
	                                                     std::sin(two) == sinf(two) && std::pow(two, 3.0f) == 8 && std::abs(-two) == two);
	ok("std::floor(), fmod(), atan2(), log10() en double",
	    std::floor(-2.5) == -3 && std::fmod(7.0, 4.0) == 3 && std::atan2(0.0, 1.0) == 0 && std::log10(1000.0) == 3);
	ok("INFINITY, NAN, HUGE_VAL et std::numeric_limits", INFINITY == std::numeric_limits<float>::infinity() && HUGE_VAL > 1e300 &&
	                                                         NAN != NAN && std::numeric_limits<int>::min() == INT_MIN && std::min(5, INT_MAX) == 5);
}

static int format(char* s, const char* f, ...) {
	va_list a, copy;
	va_start(a, f);
	va_copy(copy, a);
	int n = std::vsprintf(s, f, a);
	n += std::vsprintf(s + n, f, copy);
	va_end(copy);
	va_end(a);
	return n;
}
static void files() {
	char b[64];
	std::fpos_t position;
	std::FILE* f = std::fopen("a.txt", "wb+");
	std::setvbuf(f, NULL, _IONBF, 0);
	std::fputs("0123456789", f);
	std::rewind(f);
	std::fgetc(f);
	std::fgetpos(f, &position);
	std::fgetc(f);
	std::ungetc('x', f);
	bool good = std::fgetc(f) == 'x' && std::fgetc(f) == '2';
	std::fsetpos(f, &position);
	ok("std::ungetc(), setvbuf(), fgetpos(), fsetpos()", good && std::fgetc(f) == '1');
	std::fclose(f);
	ok("std::vsprintf() et va_copy()", format(b, "%d,%s;", 12, "ab") == 12 && std::strcmp(b, "12,ab;12,ab;") == 0);
	std::tm date = {5, 4, 3, 2, 0, 126, 5, 1, 0};
	ok("std::strftime()", std::strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S %a", &date) == 23 && std::strcmp(b, "2026-01-02 03:04:05 Fri") == 0);
	ok("std::asctime()", std::strcmp(std::asctime(&date), "Fri Jan  2 03:04:05 2026\n") == 0);
}

static int built;
struct big {
	char data[64 << 20]; /* plus que la mémoire de la console */
	big() {
		built++;
		if(this)
			data[0] = 1;
	}
};
static void no_memory() {
	big* p = new big;
	ok("new rend NULL quand la memoire manque", p == NULL);
	delete p;
	p = new(std::nothrow) big;
	ok("new(std::nothrow) aussi", p == NULL);
	p = new big[2];
	ok("new[] aussi", p == NULL);
	ok("le constructeur n'est pas appele", built == 0);
	int* number = new(std::nothrow) int(5);
	ok("new(std::nothrow) quand la memoire suffit", number && *number == 5);
	delete number;
}

int main() {
	strings();
	numbers();
	files();
	no_memory();
	return 0;
}
