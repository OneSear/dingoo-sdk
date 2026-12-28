/*
** sscanf(), vsscanf(), fscanf(), vfscanf(), scanf(), vscanf()
**
** Conversions: d i u o x X p c s [ n and, for the floating-point numbers, e f g a and their capitals; with '*', a width and the sizes hh, h, l,
** ll, L, q, j, z, t, and I64 which the sources written for Windows use.
*/

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Characters that fscanf() reads first, and those it wants to see after the last one it used: a number may go on.
#define SCAN_FIRST 128
#define SCAN_AHEAD 32

// These three functions read <width> characters at most, and return the address of the next one, or NULL if there is no number.
static const char* scan_integer(const char* text, unsigned int width, unsigned int base, unsigned long long* value)
{
	const char* first;
	unsigned long long number;
	unsigned int low = 0, high = 0; // the two halves of the number: GCC would call a function to multiply 64 bits
	bool negative = (*text == '-');

	if(negative || *text == '+') {
		++text;
		--width;
	}
	if((base == 0 || base == 16) && *text == '0' && (text[1] == 'x' || text[1] == 'X') && isxdigit(text[2]) && width > 2) {
		base = 16;
		text += 2;
		width -= 2;
	}
	if(base == 0)
		base = (*text == '0') ? 8 : 10;

	for(first = text; width != 0; ++text, --width) {
		unsigned int digit = *text - '0';
		if(digit > 9) {
			digit = (*text | 0x20) - 'a';
			if(digit > 5)
				break;
			digit += 10;
		}
		if(digit >= base)
			break;
		number = (unsigned long long)low * base + digit;
		low = (unsigned int)number;
		high = high * base + (unsigned int)(number >> 32);
	}
	number = ((unsigned long long)high << 32) | low;
	*value = negative ? -number : number;
	return (text == first) ? NULL : text;
}

static const char* scan_float(const char* text, double* value)
{
	char* end;
	*value = strtod(text, &end);
	return (end == text) ? NULL : end;
}

static const char* __attribute__((__noinline__)) scan_short_float(const char* text, unsigned int width, double* value)
{
	char part[64];
	const char* end;

	if(width > sizeof(part) - 1)
		width = sizeof(part) - 1;
	part[0] = '\0';
	strncat(part, text, width);
	end = scan_float(part, value);
	return (end == NULL) ? NULL : text + (end - part);
}

// The characters between [ and ], one bit for each. Returns the address of the ].
static const char* read_set(const char* format, uint32_t* set)
{
	bool other = (*format == '^');
	unsigned int c, last, i;

	if(other)
		++format;
	for(i = 0; i < 8; ++i)
		set[i] = 0;
	do { // a ] in first place belongs to the set
		c = last = (unsigned char)*format;
		if(c == '\0')
			return format;
		if(format[1] == '-' && format[2] != ']' && format[2] != '\0') {
			last = (unsigned char)format[2];
			format += 2;
		}
		for(; c <= last; ++c)
			set[c >> 5] |= 1u << (c & 31);
	} while(*++format != ']');
	if(other) {
		for(i = 0; i < 8; ++i)
			set[i] = ~set[i];
	}
	set[0] &= ~1u; // the end of the text
	return format;
}

// <size>: as many as there are 'l' (1: long, 2: long long) or 'h' (-1: short, -2: char)
static void store(void* target, int size, unsigned long long value)
{
	if(size >= 2)
		*(unsigned long long*)target = value;
	else if(size >= 0)
		*(unsigned int*)target = (unsigned int)value;
	else if(size == -1)
		*(unsigned short*)target = (unsigned short)value;
	else
		*(unsigned char*)target = (unsigned char)value;
}

// Also gives the address of the first character that was not read.
static int scan(const char* text, const char* format, va_list ap, const char** end)
{
	const char* start = text;
	int count = 0;

	for(; *format != '\0'; ++format) {
		bool suppress = false;
		unsigned int width = 0;
		int size = 0;
		void* target = NULL;
		char* string;
		char conversion;

		if(isspace(*format)) {
			while(isspace(*text))
				++text;
			continue;
		}
		if(*format != '%') {
			if(*text == '\0')
				goto end_of_text;
			if(*text != *format)
				goto done;
			++text;
			continue;
		}

		if(*++format == '*') {
			suppress = true;
			++format;
		}
		for(; isdigit(*format); ++format)
			width = width * 10 + (*format - '0');
		if(width == 0)
			width = UINT_MAX;
		for(;; ++format) {
			if(*format == 'l')
				++size;
			else if(*format == 'h')
				--size;
			else if(*format == 'L' || *format == 'q' || *format == 'j')
				size = 2;
			else if(*format == 'I' && format[1] == '6' && format[2] == '4') {
				size = 2;
				format += 2;
			} else if(*format != 'z' && *format != 't')
				break;
		}
		conversion = *format;
		if(conversion == '\0')
			break;
		if(!suppress && conversion != '%')
			target = va_arg(ap, void*);
		if(conversion == 'n') {
			if(target != NULL)
				store(target, size, text - start);
			continue;
		}
		if(conversion != 'c' && conversion != '[') {
			while(isspace(*text))
				++text;
		}
		if(*text == '\0')
			goto end_of_text;

		string = (char*)target;
		switch(conversion) {
			case '%':
				if(*text != '%')
					goto done;
				++text;
				continue;

			case 'c':
				if(width == UINT_MAX)
					width = 1;
				for(; width != 0 && *text != '\0'; --width, ++text) {
					if(string != NULL)
						*string++ = *text;
				}
				break;

			case 's':
				do {
					if(string != NULL)
						*string++ = *text;
					++text;
				} while(--width != 0 && *text != '\0' && !isspace(*text));
				if(string != NULL)
					*string = '\0';
				break;

			case '[':
				{
					uint32_t set[8];
					const char* first = text;
					format = read_set(format + 1, set);
					if(*format == '\0')
						goto done;
					for(; (set[(unsigned char)*text >> 5] >> (*text & 31)) & 1; ++text) {
						if(string != NULL)
							*string++ = *text;
						if(--width == 0) {
							++text;
							break;
						}
					}
					if(text == first)
						goto done;
					if(string != NULL)
						*string = '\0';
				}
				break;

			case 'e': case 'f': case 'g': case 'a':
			case 'E': case 'F': case 'G': case 'A':
				{
					double value;
					const char* next = (width == UINT_MAX) ? scan_float(text, &value) : scan_short_float(text, width, &value);
					if(next == NULL)
						goto done;
					text = next;
					if(target == NULL)
						break;
					if(size > 0) // a long double is a double here
						*(double*)target = value;
					else
						*(float*)target = (float)value;
				}
				break;

			case 'd': case 'u': case 'i': case 'o': case 'x': case 'X': case 'p':
				{
					unsigned long long value;
					unsigned int base = (conversion == 'd' || conversion == 'u') ? 10 : (conversion == 'i') ? 0 : (conversion == 'o') ? 8 : 16;
					const char* next = scan_integer(text, width, base, &value);
					if(next == NULL)
						goto done;
					text = next;
					if(target != NULL)
						store(target, size, value);
				}
				break;

			default:
				goto done;
		}
		if(target != NULL)
			++count;
	}
	goto done;

end_of_text:
	if(count == 0)
		count = EOF;
done:
	*end = text;
	return count;
}

int vsscanf(const char* text, const char* format, va_list ap)
{
	const char* end;
	return scan(text, format, ap, &end);
}

int sscanf(const char* text, const char* format, ...)
{
	va_list ap;
	int count;

	va_start(ap, format);
	count = vsscanf(text, format, ap);
	va_end(ap);
	return count;
}

/*
** Reads the next characters of the file, scans them, and goes back to the first one that was not used. When there were not enough
** of them for the format, starts again with more.
** What is not a number stays to be read, even a sign or 0x with no digit after it, as with the libraries of the BSD systems.
*/
int vfscanf(FILE* stream, const char* format, va_list ap)
{
	char  first[SCAN_FIRST + 1];
	char* text = first;
	size_t size = SCAN_FIRST, length;
	long start = ftell(stream);
	int count;

	if(start < 0)
		return EOF;
	for(;;) {
		const char* end;
		va_list again;

		length = fread(text, 1, size, stream);
		text[length] = '\0';
		va_copy(again, ap);
		count = scan(text, format, again, &end);
		va_end(again);
		if(length < size || (size_t)(end - text) + SCAN_AHEAD <= length) {
			if((size_t)(end - text) < length) // otherwise feof() has to stay true, and fseek() would change that
				fseek(stream, start + (end - text), SEEK_SET);
			break;
		}

		fseek(stream, start, SEEK_SET);
		if(text != first)
			free(text);
		size *= 4;
		text = (char*)malloc(size + 1);
		if(text == NULL)
			return EOF;
	}
	if(text != first)
		free(text);
	return count;
}

int fscanf(FILE* stream, const char* format, ...)
{
	va_list ap;
	int count;

	va_start(ap, format);
	count = vfscanf(stream, format, ap);
	va_end(ap);
	return count;
}

int vscanf(const char* format, va_list ap)
{
	return vfscanf(stdin, format, ap);
}

int scanf(const char* format, ...)
{
	va_list ap;
	int count;

	va_start(ap, format);
	count = vfscanf(stdin, format, ap);
	va_end(ap);
	return count;
}
