#include <SDL.h>
#include <stdlib.h>
#include "filesystem.h"
#include <common.h>
#include "nzportable_def.h"

#if !defined(_WIN32)
    #include <unistd.h>
#endif

static qboolean FS_IsFlatpak = false;
static char *FS_WritablePath = NULL;

qboolean FS_Init(void)
{
    #if !defined(_WIN32)
    FS_IsFlatpak = (getenv("FLATPAK_ID") != NULL) || (access("/.flatpak-info", F_OK) == 0);
    #endif

    if (FS_IsFlatpak)
    {
        FS_WritablePath = SDL_GetPrefPath("", "nzp");
        if (!FS_WritablePath)
            Sys_Error("Failed to get writable path: %s\n", SDL_GetError());
    }

    Con_Printf("Filesystem initialized\n");
    return true;
}

const char *FS_GetPath(fs_pathtype_t type)
{
    switch (type)
    {
        case FS_PATH_READ:
            return com_gamedir;

        case FS_PATH_WRITABLE:
            if (FS_IsFlatpak)
                return FS_WritablePath;
            return com_gamedir;
        default:
            Con_Printf("Unknown filesystem path...");
            return NULL;
    }
}

void FS_Shutdown(void)
{
    if (FS_WritablePath)
    {
        SDL_free(FS_WritablePath);
        FS_WritablePath = NULL;
    }
}