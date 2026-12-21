#ifndef SAVECLOUD_EVENTS_H
#define SAVECLOUD_EVENTS_H
#include <stdint.h>
#define SC_EVENT_QUEUE 64
typedef struct {char title[16];uint64_t due;} sc_close_event;
typedef struct {char running[16];int app;sc_close_event pending[SC_EVENT_QUEUE];} sc_events;
void sc_events_observe(sc_events *state,const char *title,int app,uint64_t now,unsigned settle_ms);
const char *sc_events_due(sc_events *state,uint64_t now);
void sc_events_complete(sc_events *state,const char *title);
#endif
