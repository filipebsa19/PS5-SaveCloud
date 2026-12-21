#ifndef SAVECLOUD_SOURCES_H
#define SAVECLOUD_SOURCES_H
#include <stddef.h>
#include <stdint.h>

#define SC_MAX_SOURCES 128
typedef struct {
    char title_id[16];
    char name[128];
    char path[1024];
} sc_source;
typedef int (*sc_file_fn)(const sc_source *, const char *, const char *, void *);
size_t sc_load_sources(const char *config, sc_source *sources, size_t capacity);
int sc_validate_source(const sc_source *source);
int sc_walk_source(const sc_source *source, sc_file_fn callback, void *context);
int sc_walk_all_files(const sc_source *source, sc_file_fn callback, void *context);
int sc_source_signature(const sc_source *source, uint64_t *signature);
int sc_source_exists(const sc_source *source);
typedef int (*sc_destination_present_fn)(const char *save_root, void *context);
/* Storage aliases resolve only when exactly one matching game directory is
 * present, including internal archives restored after a USB migration.
 * Returns -2 for ambiguity and -3 when the game directory is absent. */
int sc_resolve_port_destination(const sc_source *sources, size_t count,
    const char *title_id, const char *original, char *resolved, size_t capacity,
    sc_destination_present_fn present, void *context);
#endif
