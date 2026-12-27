#ifndef __types_h__
#define __types_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define	LITTLE_ENDIAN 1234
#define	BIG_ENDIAN 4321
#define	BYTE_ORDER LITTLE_ENDIAN

#ifndef __off_t_defined
#define __off_t_defined
typedef int32_t off_t; // Also in <stdio.h>
#endif
typedef int32_t ino_t;

typedef intptr_t ssize_t;

#ifdef __cplusplus
}
#endif

#endif
