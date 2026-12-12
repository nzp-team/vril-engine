#include "../../filesystem.h"
#include "../../common.h"
#include "../../nzportable_def.h"

qboolean FS_Init(void)
{
    return true;
}

const char *FS_GetPath(fs_pathtype_t type)
{
    switch (type)
    {
        case FS_PATH_READ:
            return com_gamedir;
        case FS_PATH_WRITABLE:
            return com_gamedir;
        default:
            Con_Printf("Unknown filesystem path...");
            return NULL;
    }
}