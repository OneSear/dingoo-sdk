#ifndef __assert_h__
#define __assert_h__

#ifdef __cplusplus
extern "C"
{
#endif

#ifdef NDEBUG
	#define assert(expression) ((void)0)
#else
	extern char* _app_name __attribute__((__section__(".data"))); // See doc/small-data.txt.
	extern void _assert(const char* inProgram, const char* inFile, unsigned int inLine, const char* inFunction, const char* inExpressionString, int inExpression);
	#define assert(inExpression) _assert(_app_name, __FILE__, __LINE__, __FUNCTION__, #inExpression, ((inExpression) ? 1 : 0))
#endif

#ifdef __cplusplus
}
#endif

#endif
