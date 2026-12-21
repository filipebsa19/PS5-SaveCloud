#ifndef SAVECLOUD_IDENTITY_H
#define SAVECLOUD_IDENTITY_H
#include <stddef.h>
typedef struct {
    char key[80],name[256],version[32],platform[16];
} sc_game_identity;
/* Identity describes a game, not an edition's title ID. It is not a promise
 * that arbitrary versions use the same save format. */
int sc_identity_make(sc_game_identity *identity,const char *name,const char *platform,const char *version);
int sc_identity_same_name(const char *left,const char *right);
int sc_identity_version_newer(const char *backup,const char *installed);
int sc_identity_write(const char *path,const sc_game_identity *identity);
int sc_identity_read_zip(const char *archive,const char *title,sc_game_identity *identity);
#endif
