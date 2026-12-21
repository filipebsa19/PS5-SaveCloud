/* SaveCloud runtime installation, with injectable loopback HTTP for host tests. */
#ifndef SC_BOOTSTRAP_H
#define SC_BOOTSTRAP_H
#include <stddef.h>
typedef int (*sc_runtime_request)(int port,const char *method,const char *path,const char *body,char *out,size_t cap);
int sc_bootstrap_install(const char *data_root,const char *app_root,sc_runtime_request request,char *error,size_t cap);
int sc_autoload_add(const char *existing,char *updated,size_t cap);
#endif
