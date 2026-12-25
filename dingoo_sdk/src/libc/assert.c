#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

// File name of the application, unless it defines its own _app_name.
__attribute__((weak)) char* _app_name = NULL;

void _assert(const char* inProgram, const char* inFile, unsigned int inLine, const char* inFunction, const char* inExpressionString, int inExpression) {
	if(!inExpression) {
		//fprintf(stdout, "%s: %s:%lu: %s: Assertion '%s' failed.", inPath, inFile, inLine, inFunction, inExpressionString);
		abort();
	}
}

/* This prints an "Assertion failed" message and aborts.  */
void __assert_fail (const char *__assertion, const char *__file, unsigned int __line, const char *__function) {
  abort();
}
