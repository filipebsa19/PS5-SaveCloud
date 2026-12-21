#include "savecloud_events.h"
#include <stdio.h>
#include <string.h>
void sc_events_observe(sc_events *state,const char *title,int app,uint64_t now,unsigned settle_ms) {
    if (!title) title="";
    if (state->running[0] && (strcmp(state->running,title) || state->app!=app)) {
        int slot=-1;
        for (int i=0;i<SC_EVENT_QUEUE;i++) if (!strcmp(state->pending[i].title,state->running)) {slot=i;break;}
        if (slot<0) for (int i=0;i<SC_EVENT_QUEUE;i++) if (!state->pending[i].title[0]) {slot=i;break;}
        if (slot>=0) {snprintf(state->pending[slot].title,sizeof state->pending[slot].title,"%s",state->running);state->pending[slot].due=now+settle_ms;}
    }
    snprintf(state->running,sizeof state->running,"%s",title);state->app=app;
}
const char *sc_events_due(sc_events *state,uint64_t now) {
    int slot=-1;
    for (int i=0;i<SC_EVENT_QUEUE;i++)
        if (state->pending[i].title[0] && state->pending[i].due<=now && strcmp(state->pending[i].title,state->running) &&
            (slot<0 || state->pending[i].due<state->pending[slot].due)) slot=i;
    return slot>=0 ? state->pending[slot].title : NULL;
}
void sc_events_complete(sc_events *state,const char *title) {
    for (int i=0;i<SC_EVENT_QUEUE;i++) if (!strcmp(state->pending[i].title,title)) {memset(&state->pending[i],0,sizeof state->pending[i]);return;}
}
