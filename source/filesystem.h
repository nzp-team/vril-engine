#ifndef FILESYSTEM_H
#define FILESYSTEM_H
#include "nzportable_def.h"

typedef enum {
    FS_PATH_READ,
    FS_PATH_WRITABLE
} fs_pathtype_t;

qboolean FS_Init(void);
void FS_Shutdown(void);
const char *FS_GetPath(fs_pathtype_t type);

#endif