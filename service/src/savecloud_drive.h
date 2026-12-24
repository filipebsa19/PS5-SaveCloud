#ifndef SAVECLOUD_DRIVE_H
#define SAVECLOUD_DRIVE_H
#include <stddef.h>
int sc_drive_status(char *json,size_t capacity);
int sc_drive_configure(const char *client,const char *secret,char *error,size_t capacity);
int sc_drive_begin(char *json,size_t capacity);
int sc_drive_poll(char *json,size_t capacity);
int sc_drive_upload(const char *path,const char *name,const char *title,char *result,size_t capacity);
int sc_drive_probe(char *result,size_t capacity);
int sc_drive_list(char *result,size_t capacity);
int sc_drive_list_page(char *result,size_t capacity,const char *page_token);
int sc_drive_trash(const char *id,const char *title,const char *name); int sc_drive_download(const char *id,const char *destination,char title[16],char name[256],char *error,size_t capacity);
int sc_drive_has_archive(const char *id,const char *name,unsigned long long size);
#endif
