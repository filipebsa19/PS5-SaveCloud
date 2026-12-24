/* SaveCloud installer test fixture: no real network or console operations. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "savecloud_bootstrap.h"
static int started,automatic;
int sc_installer_test_request(int port,const char *method,const char *path,const char *body,char *out,size_t cap) {
    if(port==7070 && !strcmp(path,"/api/update")){snprintf(out,cap,"{\"auto_update\":true}");return 200;}
    if (port==7070 && getenv("SC_TEST_NO_MANAGER")) return -1;
    if (port==7070 && getenv("SC_TEST_BAD_CONFIG")) {
        snprintf(out,cap,"{}");return 200;
    }
    if(port==7070 && !strcmp(path,"/api/payloads/import-path")){assert(strstr(body,"/data/ps5-savecloud.elf"));snprintf(out,cap,"{\"ok\":true}");return 200;}
    if(port==7070 && !strcmp(path,"/api/autoloader/config")){
        if(!strcmp(method,"GET"))snprintf(out,cap,"{\"enabled\":false,\"delay\":5,\"sequence\":[]}");
        else{assert(strstr(body,"\"enabled\":true"));assert(strstr(body,"ps5-savecloud.elf"));snprintf(out,cap,"{\"ok\":true}");}return 200;
    }
    if(port==7070 && !strcmp(path,"/api/payloads/launch")){assert(strstr(body,"ps5-savecloud.elf"));started=1;snprintf(out,cap,"{\"ok\":true}");return 200;}
    if(port==8083 && !strcmp(path,"/api/savecloud/settings")){
        if(!started)return -1;
        if(!strcmp(method,"POST")){assert(strstr(body,"\"auto_backup\":true"));automatic=1;snprintf(out,cap,"{\"ok\":true}");}
        else snprintf(out,cap,"{\"auto_backup\":%s,\"external_enabled\":false,\"external_path\":\"\"}",automatic?"true":"false");return 200;
    }
    if(port==8083 && !strcmp(path,"/api/savecloud/drive/status")){snprintf(out,cap,"{\"configured\":%s,\"authorized\":false}","false");return 200;}
    return -1;
}
