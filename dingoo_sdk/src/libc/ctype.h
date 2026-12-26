#ifndef __ctype_h__
#define __ctype_h__

#ifdef __cplusplus
extern "C"
{
#endif

extern int iscntrl(int chr);
extern int isspace(int chr);
extern int isupper(int chr);
extern int islower(int chr);
extern int isalpha(int chr);
extern int isbdigit(int chr); // Non-Standard
extern int isdigit(int chr);
extern int isodigit(int chr); // Non-Standard
extern int isxdigit(int chr);
extern int isalnum(int chr);
extern int ispunct(int chr);
extern int isgraph(int chr);
extern int isprint(int chr);

extern int toupper(int chr);
extern int tolower(int chr);

extern int isascii(int chr);
extern int toascii(int chr);

#ifndef __cplusplus

// In C these functions are put in place of the calls, ctype.c builds them for C++ and for the pointers to them.
#ifndef __ctype_inline
#ifdef __GNUC_STDC_INLINE__
#define __ctype_inline extern __inline__ __attribute__((__gnu_inline__))
#else
#define __ctype_inline extern __inline__
#endif
#endif

__ctype_inline int iscntrl(int chr) {
	return (((unsigned int)chr < 0x20) || (chr == 0x7F));
}

__ctype_inline int isspace(int chr) {
	return ((((unsigned int)chr - '\t') < 5) || (chr == ' '));
}

__ctype_inline int isupper(int chr) {
	return (((unsigned int)chr - 'A') < 26);
}

__ctype_inline int islower(int chr) {
	return (((unsigned int)chr - 'a') < 26);
}

__ctype_inline int isalpha(int chr) {
	return ((((unsigned int)chr | 0x20) - 'a') < 26);
}

__ctype_inline int isbdigit(int chr) {
	return (((unsigned int)chr - '0') < 2);
}

__ctype_inline int isdigit(int chr) {
	return (((unsigned int)chr - '0') < 10);
}

__ctype_inline int isodigit(int chr) {
	return (((unsigned int)chr - '0') < 8);
}

__ctype_inline int isxdigit(int chr) {
	return ((((unsigned int)chr - '0') < 10) || ((((unsigned int)chr | 0x20) - 'a') < 6));
}

__ctype_inline int isalnum(int chr) {
	return ((((unsigned int)chr - '0') < 10) || ((((unsigned int)chr | 0x20) - 'a') < 26));
}

__ctype_inline int isgraph(int chr) {
	return (((unsigned int)chr - 0x21) < 0x5E);
}

__ctype_inline int isprint(int chr) {
	return (((unsigned int)chr - 0x20) < 0x5F);
}

__ctype_inline int ispunct(int chr) {
	return (isgraph(chr) && !isalnum(chr));
}

__ctype_inline int toupper(int chr) {
	return (chr - ((((unsigned int)chr - 'a') < 26) << 5));
}

__ctype_inline int tolower(int chr) {
	return (chr + ((((unsigned int)chr - 'A') < 26) << 5));
}

__ctype_inline int isascii(int chr) {
	return ((unsigned int)chr < 0x80);
}

__ctype_inline int toascii(int chr) {
	return (chr & 0x7F);
}

#endif

#ifdef __cplusplus
}
#endif

#endif
