#ifndef SAVECLOUD_RECOVERY_H
#define SAVECLOUD_RECOVERY_H
#include <stddef.h>
#include <stdint.h>
int sc_relative_path(const char *path);
const char *sc_native_directory(const char *filename);
int sc_native_backup_filename(const char *filename);
int sc_copy_tree(const char *source,const char *destination);
int sc_files_equal(const char *left,const char *right);
int sc_unpack_backup(const char *zip,const char *empty_destination,uint64_t *bytes,unsigned *files,char *error,size_t capacity);
int sc_replace_tree(const char *staged,const char *destination,char *previous,size_t capacity);
int sc_replace_port_tree(const char *staged,const char *destination,char *previous,size_t capacity);
#endif
