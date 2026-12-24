/* PS5 SaveCloud runtime installation. Only owned files and the Manager autoloader are configured. */
#include "savecloud_bootstrap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <ctype.h>
static int string_value(const char *json,const char *key,char *out,size_t cap) {
    char pattern[128];snprintf(pattern,sizeof pattern,"\"%s\"",key);
    const char *p=strstr(json,pattern);if(!p || !(p=strchr(p+strlen(pattern),':')))return -1;
    do{++p;}while(isspace((unsigned char)*p));if(*p++!='"')return -1;
    size_t n=0;while(*p && *p!='"'){if(*p=='\\' || (unsigned char)*p<32 || n+1>=cap)return -1;out[n++]=*p++;}
    out[n]=0;return *p=='"' ? 0 : -1;
}
static int boolean(const char *json,const char *key) {
    char pattern[128];snprintf(pattern,sizeof pattern,"\"%s\"",key);
    const char *p=strstr(json,pattern);if(!p || !(p=strchr(p+strlen(pattern),':')))return 0;
    do{++p;}while(isspace((unsigned char)*p));return !strncmp(p,"true",4);
}
int sc_autoload_add(const char *existing,char *updated,size_t cap) {
    if(!existing || strlen(existing)+100>=cap)return -1;
    strcpy(updated,existing);
    char *p=strstr(updated,"\"enabled\"");if(!p || !(p=strchr(p,':')))return -1;
    do{++p;}while(isspace((unsigned char)*p));
    if(!strncmp(p,"false",5)){memmove(p+4,p+5,strlen(p+5)+1);memcpy(p,"true",4);}
    else if(strncmp(p,"true",4))return -1;
    p=strstr(updated,"\"sequence\"");if(!p || !(p=strchr(p,'[')))return -1;
    char *start=p;int depth=0,in_string=0,escape=0;char *end=NULL;
    for(;*p;p++) {
        if(in_string){if(escape)escape=0;else if(*p=='\\')escape=1;else if(*p=='"')in_string=0;continue;}
        if(*p=='"'){in_string=1;continue;}
        if(*p=='[')depth++;else if(*p==']' && !--depth){end=p;break;}
    }
    if(!end)return -1;
    /* Only this exact payload identity counts; similarly named files do not. */
    char *own=strstr(start,"\"ps5-savecloud.elf\"");if(own && own<end)return 0;
    int empty=1;for(p=start+1;p<end;p++)if(!isspace((unsigned char)*p)){empty=0;break;}
    const char *entry=empty ? "{\"type\":\"load\",\"value\":\"ps5-savecloud.elf\"}" : ",{\"type\":\"load\",\"value\":\"ps5-savecloud.elf\"}";
    size_t n=strlen(entry);if(strlen(updated)+n>=cap)return -1;
    memmove(end+n,end,strlen(end)+1);memcpy(end,entry,n);return 0;
}
static int mkdir_safe(const char *path) {
    struct stat st;if(!lstat(path,&st))return S_ISDIR(st.st_mode)?0:-1;
    return mkdir(path,0700);
}
static int copy_payload(const char *source,const char *target) {
    FILE *in=fopen(source,"rb");if(!in)return -1;
    unsigned char magic[4];if(fread(magic,1,4,in)!=4 || memcmp(magic,"\177ELF",4)){fclose(in);return -1;}rewind(in);
    char staged[1700];if(snprintf(staged,sizeof staged,"%s.install-XXXXXX",target)>=(int)sizeof staged){fclose(in);return -1;}
    int fd=mkstemp(staged);if(fd<0){fclose(in);return -1;}FILE *out=fdopen(fd,"wb");if(!out){close(fd);unlink(staged);fclose(in);return -1;}
    unsigned char data[65536];size_t n,total=0;int okay=1;
    while((n=fread(data,1,sizeof data,in))){total+=n;if(total>32u*1024u*1024u || fwrite(data,1,n,out)!=n){okay=0;break;}}
    if(ferror(in))okay=0;if(fclose(in))okay=0;
    if(fflush(out) || fsync(fileno(out)))okay=0;if(fclose(out))okay=0;
    struct stat old;if(!lstat(target,&old) && !S_ISREG(old.st_mode))okay=0;
    if(okay && !rename(staged,target))return 0;
    unlink(staged);return -1;
}
int sc_bootstrap_install(const char *data_root,const char *app_root,sc_runtime_request request,char *error,size_t cap) {
    char source[1600],target[1600],private_dir[1600],json[16384],updated[16500],body[4096];
#define FAIL(message) do{snprintf(error,cap,"%s",message);return -1;}while(0)
    snprintf(source,sizeof source,"%s/strings/payloads/ps5-savecloud.elf",app_root);
    snprintf(target,sizeof target,"%s/ps5-savecloud.elf",data_root);
    if(copy_payload(source,target))FAIL("Cannot install the included backup service");
    snprintf(private_dir,sizeof private_dir,"%s/savecloud",data_root);if(mkdir_safe(private_dir))FAIL("Cannot create SaveCloud configuration storage");
    if(request(7070,"POST","/api/payloads/import-path","{\"path\":\"/data/ps5-savecloud.elf\"}",json,sizeof json)!=200 || !boolean(json,"ok"))FAIL("Prospero Manager could not register the included service");
    if(request(7070,"GET","/api/autoloader/config",NULL,json,sizeof json)!=200 || sc_autoload_add(json,updated,sizeof updated))FAIL("Cannot read the Prospero autoloader configuration");
    if(strcmp(json,updated)) {
        snprintf(target,sizeof target,"%s/autoloader-before-install.json",private_dir);
        FILE *backup=fopen(target,"wx");if(backup){fputs(json,backup);fclose(backup);}
        if(request(7070,"POST","/api/autoloader/config",updated,json,sizeof json)!=200 || !boolean(json,"ok"))FAIL("Cannot register SaveCloud for automatic startup");
    }
    if(request(8083,"GET","/api/savecloud/settings",NULL,json,sizeof json)!=200 || !strstr(json,"\"auto_backup\"")) {
        if(request(7070,"POST","/api/payloads/launch","{\"name\":\"ps5-savecloud.elf\"}",json,sizeof json)!=200 || !boolean(json,"ok"))FAIL("Cannot start the included background backup service");
        int ready=0;
        for(int i=0;i<80;i++){if(request(8083,"GET","/api/savecloud/settings",NULL,json,sizeof json)==200 && strstr(json,"\"auto_backup\"")){ready=1;break;}usleep(250000);}
        if(!ready)FAIL("The included backup service did not become ready");
    }
    /* Preserve an existing selected disk, or recognize a recovery-kit disk. */
    char external[1536]={0};int external_enabled=boolean(json,"external_enabled");
    if(external_enabled && string_value(json,"external_path",external,sizeof external))FAIL("Cannot preserve the configured external disk");
    if(!external_enabled && !external[0])for(int i=0;i<8;i++) {
        char marker[128];struct stat st;snprintf(marker,sizeof marker,"/mnt/usb%d/PS5-SaveCloud/device.id",i);
        if(!lstat(marker,&st) && S_ISREG(st.st_mode)){snprintf(external,sizeof external,"/mnt/usb%d/PS5-SaveCloud/backups",i);external_enabled=1;break;}
    }
    if(request(8083,"GET","/api/savecloud/drive/status",NULL,json,sizeof json)!=200)FAIL("Cannot inspect Google Drive authorization");
    int authorized=boolean(json,"authorized");
    snprintf(body,sizeof body,"{\"auto_backup\":true,\"external_enabled\":%s,\"external_path\":\"%s\",\"drive_enabled\":%s}",external_enabled?"true":"false",external,authorized?"true":"false");
    if(request(8083,"POST","/api/savecloud/settings",body,json,sizeof json)!=200 || !boolean(json,"ok"))FAIL("Cannot activate automatic game-close backups");
    if(request(8083,"GET","/api/savecloud/settings",NULL,json,sizeof json)!=200 || !boolean(json,"auto_backup"))FAIL("Automatic backup configuration did not read back correctly");
    /* Let the manager check its own official feed. Never interrupt a live
       backup or replace the manager process from the installer. */
    if(request(7070,"GET","/api/update",NULL,json,sizeof json)==200 && strstr(json,"\"auto_update\"")) {
        if(!boolean(json,"auto_update"))
            request(7070,"POST","/api/update/auto","{\"enabled\":true}",json,sizeof json);
        request(7070,"POST","/api/update/check","{}",json,sizeof json);
    }
    return 0;
#undef FAIL
}
