#ifndef SAVECLOUD_TITLE_IDENTITY_H
#define SAVECLOUD_TITLE_IDENTITY_H
#include <string.h>
static inline int sc_backup_is_recovery_point(const char *name) {
    size_t n=name ? strlen(name) : 0;
    const char *suffix="_confirmed.zip";
    return n>=strlen(suffix) && !strcmp(name+n-strlen(suffix),suffix);
}

/* Compatibility is evidence based, never inferred from a similar display name.
 * This pair was loaded successfully (auto + original manual) on this console.
 * Add other editions only after equivalent gameplay validation. */
static inline int sc_title_data_compatible(const char *source,const char *target) {
    return source && target &&
        ((!strcmp(source,"PPSA38500") && !strcmp(target,"PPSA01547")) ||
         (!strcmp(source,"PPSA01547") && !strcmp(target,"PPSA38500")));
}
static inline const char *sc_title_other_edition(const char *title) {
    if (!strcmp(title,"PPSA38500")) return "PPSA01547";
    if (!strcmp(title,"PPSA01547")) return "PPSA38500";
    return NULL;
}
/* Only ordinary game files are transferred; native metadata stays in place. */
static inline const char *sc_title_game_file(const char *name) {
    if (!strcmp(name,"sdimg_SAVEDATAPlayer")) return "Player";
    if (!strcmp(name,"sdimg_SAVEDATASettingsProfileSettings")) return "SettingsProfileSettings";
    if (!strcmp(name,"sdimg_sce_sdmemory")) return "memory.dat";
    const char *prefix="sdimg_SAVEDATASARC";
    if (strlen(name)!=strlen(prefix)+4 || strncmp(name,prefix,strlen(prefix))) return NULL;
    for (const char *p=name+strlen(prefix);*p;p++) if (*p<'0' || *p>'9') return NULL;
    return name+14; /* SARC followed by the four slot digits */
}
#endif
