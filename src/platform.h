#ifndef GB9288_PLATFORM_H
#define GB9288_PLATFORM_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef GB_HOST
#include <stdio.h>
typedef FILE IoFile;
#define io_open fopen
#define io_close fclose
#define io_seek fseek
#define io_tell ftell
#define io_remove remove
#define io_rename rename
static size_t io_read(void *p,size_t n,IoFile *f){return fread(p,1,n,f);}
static size_t io_write(const void *p,size_t n,IoFile *f){return fwrite(p,1,n,f);}
static void io_flush(void){fflush(NULL);}
#else
#include "9288s_sdk.h"
typedef FS_FILE IoFile;
#define io_open(p,m) tpDL_FSTable->fopen(p,m)
#define io_close(f) tpDL_FSTable->fclose(f)
/* The vendor API returns the new offset; hosted fseek returns zero. */
#define io_seek(f,o,w) (tpDL_FSTable->fseek(f,o,w)<0?-1:0)
#define io_tell(f) tpDL_FSTable->ftell(f)
#define io_remove(p) tpDL_FSTable->remove(p)
#define io_rename(a,b) tpDL_FSTable->rename(a,b)
static size_t io_read(void *p,size_t n,IoFile *f){return tpDL_FSTable->fread(p,1,n,f);}
static size_t io_write(const void *p,size_t n,IoFile *f){return tpDL_FSTable->fwrite(p,1,n,f);}
static void io_flush(void){tpDL_FSTable->flush_cache();}
#endif
static int io_valid(IoFile *f){return f && f!=(IoFile *)(intptr_t)-1;}
static size_t str_length(const char *s){size_t n=0;while(s[n])n++;return n;}
#endif
