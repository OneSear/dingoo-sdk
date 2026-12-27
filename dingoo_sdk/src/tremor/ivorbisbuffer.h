/*
Extension of tremor, supports ogg files from buffer.
Thanks to http://www.devmaster.net/articles/openal-ogg-file/
*/
#ifndef _OV_BUF_H_
#define _OV_BUF_H_

#ifdef __cplusplus
extern "C"
{
#endif /* __cplusplus */

#include <string.h>
#include "ivorbisfile.h"

// Opens an ogg file which is in memory. The data must stay there until ov_clear().
int ov_open_buffer(OggVorbis_File *vf, char* buffer, int length);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
