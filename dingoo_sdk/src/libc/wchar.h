#ifndef __libc_wchar_h__
#define __libc_wchar_h__

#include <stddef.h>

/*
** wchar_t has 32 bits in C++. In C, the SDK gives it the 16 bits of the texts of the firmware: L"text" then needs the option
** -fshort-wchar. These functions are here, and not in the library, to suit both.
*/

static __inline__ __attribute__((__unused__)) size_t wcslen(const wchar_t* str) {
	const wchar_t* tempStr = str;
	while(*tempStr != 0)
		tempStr++;
	return (size_t)(tempStr - str);
}

static __inline__ __attribute__((__unused__)) wchar_t* wcscpy(wchar_t* dest, const wchar_t* src) {
	wchar_t* tempDest = dest;
	while((*tempDest++ = *src++) != 0);
	return dest;
}

static __inline__ __attribute__((__unused__)) wchar_t* wcsncpy(wchar_t* dest, const wchar_t* src, size_t n) {
	size_t i;
	for(i = 0; (i < n) && (src[i] != 0); i++)
		dest[i] = src[i];
	for(; i < n; i++)
		dest[i] = 0;
	return dest;
}

static __inline__ __attribute__((__unused__)) wchar_t* wcscat(wchar_t* dest, const wchar_t* src) {
	wcscpy(&dest[wcslen(dest)], src);
	return dest;
}

static __inline__ __attribute__((__unused__)) int wcsncmp(const wchar_t* a, const wchar_t* b, size_t n) {
	for(; n != 0; n--, a++, b++) {
		if(*a != *b)
			return (*a < *b ? -1 : 1);
		if(*a == 0)
			break;
	}
	return 0;
}

static __inline__ __attribute__((__unused__)) int wcscmp(const wchar_t* a, const wchar_t* b) {
	return wcsncmp(a, b, (size_t)-1);
}

static __inline__ __attribute__((__unused__)) wchar_t* wcschr(const wchar_t* str, wchar_t c) {
	for(; *str != c; str++) {
		if(*str == 0)
			return NULL;
	}
	return (wchar_t*)str;
}

static __inline__ __attribute__((__unused__)) wchar_t* wcsrchr(const wchar_t* str, wchar_t c) {
	const wchar_t* tempFound = NULL;
	do {
		if(*str == c)
			tempFound = str;
	} while(*str++ != 0);
	return (wchar_t*)tempFound;
}

static __inline__ __attribute__((__unused__)) wchar_t* wmemcpy(wchar_t* dest, const wchar_t* src, size_t n) {
	size_t i;
	for(i = 0; i < n; i++)
		dest[i] = src[i];
	return dest;
}

static __inline__ __attribute__((__unused__)) wchar_t* wmemset(wchar_t* dest, wchar_t c, size_t n) {
	size_t i;
	for(i = 0; i < n; i++)
		dest[i] = c;
	return dest;
}

static __inline__ __attribute__((__unused__)) wchar_t* wmemmove(wchar_t* dest, const wchar_t* src, size_t n) {
	if(dest <= src)
		return wmemcpy(dest, src, n);
	while(n-- != 0)
		dest[n] = src[n];
	return dest;
}

static __inline__ __attribute__((__unused__)) int wmemcmp(const wchar_t* a, const wchar_t* b, size_t n) {
	size_t i;
	for(i = 0; i < n; i++) {
		if(a[i] != b[i])
			return (a[i] < b[i] ? -1 : 1);
	}
	return 0;
}

static __inline__ __attribute__((__unused__)) wchar_t* wmemchr(const wchar_t* str, wchar_t c, size_t n) {
	size_t i;
	for(i = 0; i < n; i++) {
		if(str[i] == c)
			return (wchar_t*)&str[i];
	}
	return NULL;
}

/*
** One byte for each character, whose code stays the same: a character above 255 cannot be converted. n is the size of dest, in
** bytes or in characters. Without dest, only gives the length.
*/
static __inline__ __attribute__((__unused__)) size_t wcstombs(char* dest, const wchar_t* src, size_t n) {
	size_t i;
	for(i = 0; (dest == NULL) || (i < n); i++) {
		unsigned int tempChar = (unsigned int)src[i];
		if(tempChar > 255)
			return (size_t)-1;
		if(dest != NULL)
			dest[i] = (char)tempChar;
		if(tempChar == 0)
			break;
	}
	return i;
}

static __inline__ __attribute__((__unused__)) size_t mbstowcs(wchar_t* dest, const char* src, size_t n) {
	size_t i;
	for(i = 0; (dest == NULL) || (i < n); i++) {
		if(dest != NULL)
			dest[i] = (unsigned char)src[i];
		if(src[i] == '\0')
			break;
	}
	return i;
}

#endif
