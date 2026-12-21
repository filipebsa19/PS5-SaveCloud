#ifndef SAVECLOUD_ONLINE_H
#define SAVECLOUD_ONLINE_H
#include <stddef.h>
typedef struct {char name[256],url[160];long http_status;int found;} sc_online_result;
int sc_online_extract_title(const char *html,char *name,size_t capacity);
int sc_online_lookup(const char *title,sc_online_result *result);
#endif
