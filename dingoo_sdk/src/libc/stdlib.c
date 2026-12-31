#define __stdlib_inline // abs() and labs() are in the header
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <setjmp.h>
#include <ctype.h>
#include <limits.h>
#include <errno.h>

extern char* _file_path(const char* inPath); /* from stdio.c  */

uint32_t _rand_x = 0x12345678UL;

extern jmp_buf _libc_exit_jmp_buf;
extern int     _libc_exit_status;


typedef void (*_atexit_func_t)(void);

// The first functions need no memory from the firmware: atexit() can't fail for as many as the C standard asks for.
#define _ATEXIT_FIRST 32
static _atexit_func_t  _atexit_first[_ATEXIT_FIRST];
static _atexit_func_t* _atexit_table = _atexit_first;
static uintptr_t       _atexit_count = 0;


void _abort() {
	exit(EXIT_FAILURE);
}

void exit(int status) {
	_libc_exit_status = status;
	longjmp(_libc_exit_jmp_buf, 1);
}

int atexit(void (*func)(void)) {
	// The table has room for the first functions, then for twice the last power of two.
	if((_atexit_count >= _ATEXIT_FIRST) && ((_atexit_count & (_atexit_count - 1)) == 0)) {
		_atexit_func_t* tempTable = (_atexit_func_t*)malloc(sizeof(_atexit_func_t) * (_atexit_count << 1));
		if(tempTable == NULL)
			return -1;
		memcpy(tempTable, _atexit_table, (sizeof(_atexit_func_t) * _atexit_count));
		if(_atexit_table != _atexit_first)
			free(_atexit_table);
		_atexit_table = tempTable;
	}
	_atexit_table[_atexit_count++] = func;
	return 0;
}

// Calls these functions, the last one first. Any of them may call exit(): entry_point.c then calls the ones that are left.
void _atexit_run(void) {
	while(_atexit_count > 0)
		_atexit_table[--_atexit_count]();
	if(_atexit_table != _atexit_first)
		free(_atexit_table);
	_atexit_table = _atexit_first;
}



// The firmware has no environment.
__attribute__((weak)) char* getenv(const char* name) {
	(void)name;
	return NULL;
}

__attribute__((weak)) void* bsearch(const void* key, const void* base, size_t num, size_t size,
		int(* comparator) (const void*, const void*)) {
	const char* tempBase = (const char*)base;
	while(num != 0) {
		const char* tempMid = &tempBase[(num >> 1) * size];
		int         tempCmp = comparator(key, tempMid);
		if(tempCmp == 0)
			return (void*)tempMid;
		if(tempCmp > 0) {
			tempBase = &tempMid[size];
			num--;
		}
		num >>= 1;
	}
	return NULL;
}



#ifdef MPU_JZ4740
div_t div(int numerator, int denominator) {
	div_t tempOut;
	__asm__ volatile (
		"div     %2, %3\n"
		"mflo    %0\n"
		"mfhi    %1\n"
		: "=r"(tempOut.quot), "=r"(tempOut.rem) : "r"(numerator), "r"(denominator));
	return tempOut;
}

ldiv_t ldiv(long int numerator, long int denominator) {
	ldiv_t tempOut;
	__asm__ volatile (
		"div     %2, %3\n"
		"mflo    %0\n"
		"mfhi    %1\n"
		: "=r"(tempOut.quot), "=r"(tempOut.rem) : "r"(numerator), "r"(denominator));
	return tempOut;
}
#endif



bool _gcd_maxint32(uint32_t inArg) {
	if(inArg == 0)
		return false;

	uint32_t tempArg = 0 - inArg;

	while(tempArg != 0) {
		if(inArg > tempArg)
			inArg -= tempArg;
		else
			tempArg -= inArg;
	}

	return (inArg == 1);
}

uint32_t _coprime_maxint32() {
	uint32_t i, j;
	for(i = 1234567890, j = 1; !_gcd_maxint32(i); i -= j, j++);
	return i;
}

void srand(unsigned int inSeed) {
	_rand_x = inSeed;
}

// The low bits of the state repeat after a few calls: they must not be returned as they are.
// This mix is the one of the PCG generators (PCG-RXS-M-XS-32).
int rand() {
	uint32_t tempOut = _rand_x;
	_rand_x = ((_rand_x * 747796405UL) + 2891336453UL);
	tempOut = (((tempOut >> ((tempOut >> 28) + 4)) ^ tempOut) * 277803737UL);
	return (((tempOut >> 22) ^ tempOut) & RAND_MAX);
}

static inline const char* _ato_prepare(const char* str, bool* m)
{
	*m = false;
	while(isspace(*str))
		++str;
	if(*str == '+')
		++str;
	else if(*str == '-') {
		*m = true; ++str;
	}
	return str;
}

int atoi(const char* str) {
	return atol(str);
}

long atol(const char* str) {
	if(str == NULL)
		return 0;
	bool minus;
	str = _ato_prepare(str, &minus);
	unsigned long out = 0;
	unsigned int digit;
	while((digit = ((unsigned int)*str++ - '0')) < 10)
		out = (out * 10) + digit;
	return minus ? -out : out;
}

long long atoll(const char* str) {
	if(str == NULL)
		return 0;
	bool minus;
	str = _ato_prepare(str, &minus);
	long long out = 0;
	for(; isdigit(*str); ++str) {
		out *= 10;
		out += (*str - '0');
	}
	return minus ? -out : out;
}

double atof(const char* str) {
	if(str == NULL)
		return 0;
	return strtod(str, NULL);
}


#define FL_UNSIGNED   1
#define FL_NEG        2
#define FL_OVERFLOW   4
#define FL_READDIGIT  8

static unsigned long strtoxl(const char *nptr, const char **endptr, int ibase, int flags)
{
    const char *p;
    char c;
    unsigned long number;
    unsigned digval;
    unsigned long maxval;

    p = nptr;
    number = 0;

    c = *p++;
    while (isspace((int)(unsigned char)c)) {
        c = *p++;
    }

    if (c == '-') {
        flags |= FL_NEG;
        c = *p++;
    } else if (c == '+') {
        c = *p++;
    }

    if (ibase < 0 || ibase == 1 || ibase > 36) {
        if (endptr) {
            *endptr = nptr;
        }
        return 0L;
    } else if (ibase == 0) {
        if (c != '0') {
            ibase = 10;
        } else if (*p == 'x' || *p == 'X') {
            ibase = 16;
        } else {
            ibase = 8;
        }
    }

    if (ibase == 16) {
        if (c == '0' && (*p == 'x' || *p == 'X') && isxdigit((int)(unsigned char)p[1])) {
            ++p;
            c = *p++;
        }
    }

    for (;;) {
        digval = (unsigned)c - '0';
        if (digval >= 10) {
            if (!isalpha((int)(unsigned char)c)) {
                break;
            }
            digval = (c | 0x20) - 'a' + 10;
        }

        if (digval >= (unsigned)ibase) {
            break;
        }

        flags |= FL_READDIGIT;

        /* The first test avoids the divisions: no base goes over from there */
        if (number < ULONG_MAX / 36 || number < (maxval = ULONG_MAX / ibase) || (number == maxval && (unsigned long)digval <= ULONG_MAX % ibase)) {
            number = number * ibase + digval;
        } else {
            flags |= FL_OVERFLOW;
        }

        c = *p++;
    }

    --p;

    if (!(flags & FL_READDIGIT)) {
        if (endptr) {
            p = nptr;
        }
        number = 0L;
    } else if ((flags & FL_OVERFLOW) || (!(flags & FL_UNSIGNED) && (((flags & FL_NEG) && (number > (0UL + LONG_MAX + 1))) || (!(flags & FL_NEG) && (number > LONG_MAX))))) {
        errno = ERANGE;

        if (flags & FL_UNSIGNED) {
            number = ULONG_MAX;
        } else if (flags & FL_NEG) {
            number = (0UL + LONG_MAX + 1);
        } else {
            number = LONG_MAX;
        }
    }

    if (endptr != NULL) {
        *endptr = p;
    }

    if ((flags & FL_NEG) && !((flags & FL_OVERFLOW) && (flags & FL_UNSIGNED))) {
        number = 0UL - number;
    }

    return number;
}

long strtol(const char *nptr, char **endptr, int ibase)
{
    return (long)strtoxl(nptr, (const char **)endptr, ibase, 0);
}

unsigned long strtoul(const char *nptr, char **endptr, int ibase)
{
    return strtoxl(nptr, (const char **)endptr, ibase, FL_UNSIGNED);
}

/*
**  realpath()
**  
**  On success, the realpath() function returns the address of the resulting
**  absolute pathname, which is resolved_name if it was non-NULL, or the
**  address of newly allocated memory.  If an error occurs, realpath()
**  returns NULL.  If resolved_name was non-NULL, it will contains the path-
**  name which caused the problem.
**  
**  WARNING POSIX difference
**  The realpath() function will resolve both absolute and relative paths and
**  return the absolute pathname corresponding to file_name.
**  In POSIX All components of file_name must exist when realpath() is called.
**  This version makes no such checks!
**  
*/
char * realpath(const char * file_name, char *resolved_name)
{
    char* temp_path = NULL;
    int tmp_len=0;
    
    if (file_name == NULL)
    {
        errno = EINVAL;
        return NULL;
    }
    
    /*
    ** NOTE this makes use of existing _file_path() routine
    **  this is inefficient and could cause memory fragmentation
    ** Also _file_path() can't handle pathalogically difficult
    ** input params such as:
    **      1\\\
    **      d2\\\1
    **      d2\.\..\1
    **      .\.
    **      .\.\
    **      .\.\.\ - etc.
    **      \dir - etc (no drive letter
    **      A:\\dir
    **      A:\dir\..
    **      
    **  It may be worth cloning a comptible license
    **  implementation of realpath and changing to support
    **  '\\' instead of '/' uclibc is LGPL so could be
    **  suitable source.
    */
    tmp_len = strlen(file_name);
    if (tmp_len == 2 && file_name[1] == ':')
    {
        /*
        ** we have a drive letter with no path,
        ** _file_path() does not handle this
        ** NOTE this sanity check may be appropriate
        ** to _file_path()
        */
        temp_path = malloc(tmp_len + 2);
        if (temp_path == NULL)
            return NULL;
        strcpy(temp_path, file_name);
        strcat(temp_path, "\\");
    }
    else if (tmp_len == 3 && file_name[1] == ':' && file_name[2] == '\\')
    {
        temp_path = malloc(tmp_len + 1);
        if (temp_path == NULL)
            return NULL;
        strcpy(temp_path, file_name);
    }
    else
    {
        temp_path = _file_path(file_name);
        if (temp_path == NULL)
            temp_path = strdup(file_name); /* The caller will free() it. */
        if (temp_path == NULL)
        {
            errno = ENOMEM;
            return NULL;
        }
    }

    if (resolved_name != NULL)
    {
        strcpy(resolved_name, temp_path);
        free(temp_path);
        temp_path = resolved_name;
    }
    return temp_path;
}
