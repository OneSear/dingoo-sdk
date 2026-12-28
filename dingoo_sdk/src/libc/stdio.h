#ifndef __libc_stdio_h__
#define __libc_stdio_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <dingoo/fsys.h>
#include <stdarg.h>

typedef FSYS_FILE FILE;
typedef long int fpos_t;
#ifndef __off_t_defined
#define __off_t_defined
typedef int32_t off_t; // Also in <sys/types.h>
#endif

#define EOF -1

#define BUFSIZ 512

#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2

#define SEEK_SET FSYS_SEEK_SET
#define SEEK_CUR FSYS_SEEK_CUR
#define SEEK_END FSYS_SEEK_END

#define FILENAME_MAX FSYS_FILENAME_MAX

// The section keeps the code from looking for them from the register gp, whatever the option -G: see doc/small-data.txt.
extern FILE* stdin __attribute__((__section__(".data")));
extern FILE* stdout __attribute__((__section__(".data")));
extern FILE* stderr __attribute__((__section__(".data")));

extern int fprintf(FILE*, const char*, ...);
extern int printf(const char*, ...);
extern int sprintf(char*, const char*, ...);
extern int vsnprintf (char *str, size_t count, const char *fmt, va_list args);
extern int snprintf(char *str,size_t count,const char *fmt,...);
extern int vasprintf(char **ptr, const char *format, va_list ap);
extern int asprintf(char **ptr, const char *format, ...);
extern int vfprintf(FILE *stream, const char *format, va_list ap);
extern int vprintf(const char *format, va_list ap);
extern int _vsprintf(char *str, const char *format, va_list ap);
#define vsprintf _vsprintf

extern void perror(const char* prefix);
// Gives another file to a stream. The console shows nothing of stdout and stderr: freopen("log.txt", "w", stdout) and
// freopen("errors.txt", "w", stderr) keep what printf() and the error messages write. Each write to stderr then goes to the
// drive at once, which is slow, so that the last message is there even if the application never ends.
extern FILE* freopen(const char* filename, const char* mode, FILE* stream);

//#define printf(...) fprintf(stdout, __VA_ARGS__)
//#define eprintf(...) fprintf(stderr, __VA_ARGS__)

// "res:name" opens a file stored in the application by elf2app, to read it. The whole file is then in memory until fclose().
extern FILE* fopen(const char* filename, const char* mode);
extern int  fclose(FILE* stream);
extern FILE *fdopen(int fd, const char *mode);
extern int fileno(FILE *f);
extern void setbuf(FILE *stream, char *buf);
extern int  setvbuf(FILE* stream, char* buf, int mode, size_t size);

extern int      fseek(FILE* stream, long int offset, int origin);
extern void     rewind(FILE *stream);
extern long int ftell(FILE* stream);
extern int      fseeko(FILE* stream, off_t offset, int origin);
extern off_t    ftello(FILE* stream);
extern int      fgetpos(FILE* stream, fpos_t* pos);
extern int      fsetpos(FILE* stream, const fpos_t* pos);
extern int      ferror(FILE* stream);
extern int      feof(FILE* stream);
extern size_t   fread(void* ptr, size_t size, size_t count, FILE* stream);
extern size_t   fwrite(const void* ptr, size_t size, size_t count, FILE* stream);
extern int      fflush(FILE* stream);
extern void     clearerr(FILE *stream);

extern FILE* fmemopen(void* buf, size_t size, const char* mode);

extern int rename(const char *oldpath, const char *newpath);
extern int remove(const char* filename);
#define unlink remove

extern int   getc(FILE* stream);
extern int   getchar();
extern char* gets(char* s);

extern int   fgetc(FILE* stream);
extern int   fputc(int c, FILE* stream);
extern int   putc(int c, FILE* stream);
extern int   putchar(int c);

extern char* fgets(char* s, int n, FILE* stream);
extern int   fputs(const char* str, FILE* stream);
extern int   puts(const char* s);

extern int ungetc(int _c, FILE *_stream);

extern int sscanf(const char *text, const char *fmt, ...);
extern int vsscanf(const char *text, const char *fmt, va_list ap);
extern int fscanf(FILE* stream, const char *fmt, ...);
extern int vfscanf(FILE* stream, const char *fmt, va_list ap);
extern int scanf(const char *fmt, ...);
extern int vscanf(const char *fmt, va_list ap);

#define getc fgetc
#define putc fputc
#define getchar() fgetc(stdin)
#define putchar(c) putc((c), stdout)	 

#ifdef __cplusplus
}
#endif

#endif
