#define _GNU_SOURCE
#include "savecloud_sources.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int seen,account,progress,hidden;
static int usb_present(const char *path,void *context) {
    const char *mode=context;
    return !strcmp(path,"/mnt/usb0/mario-wonder-ps5/saves") ||
        (!strcmp(mode,"ambiguous") && !strcmp(path,"/mnt/usb1/mario-wonder-ps5/saves"));
}
static int absent(const char *path,void *context) {(void)path;(void)context;return 0;}
static int internal_present(const char *path,void *context) {
    (void)context;return !strcmp(path,"/data/mario-wonder-ps5/saves");
}
static int both_present(const char *path,void *context) {
    return internal_present(path,context)||usb_present(path,"one");
}
static int portable_present(const char *path,void *context) {
    (void)context;return !strcmp(path,"/mnt/usb1/homebrew/PPSA99310/data/saves");
}
static int inspect(const sc_source *source,const char *path,const char *relative,void *context) {
    (void)source;(void)context;
    assert(!strstr(relative,"cache/") && !strstr(relative,"save-tx/work/"));
    FILE *file=fopen(path,"r");assert(file);fclose(file);
    seen++;
    account+=!strcmp(relative,"user_a/account.uid");
    progress+=!strcmp(relative,"user_a/save/progress.bin");
    hidden+=!strcmp(relative,"user_a/save/.index");
    return 0;
}
static void put(const char *root,const char *relative,const char *text) {
    char path[2048];snprintf(path,sizeof path,"%s/%s",root,relative);
    FILE *file=fopen(path,"w");assert(file);fputs(text,file);fclose(file);
}
static void directory(const char *root,const char *relative) {
    char path[2048];snprintf(path,sizeof path,"%s/%s",root,relative);assert(!mkdir(path,0700));
}
int main(void) {
    sc_source item={"PPSA99310","Mario","/data/mario-wonder-ps5/saves"};
    assert(!sc_validate_source(&item));
    const char *bad[]={"/data/../user/home","/data/saves/../../etc","/data/savecloud/google.json",
                       "/data/garlic/cloud.json","/data//saves","/data/./saves","/data/saves/","/etc/passwd",
                       "/mnt/usb8/game/saves","/mnt/usb01/game/saves","/mnt/usb0/../data/saves",
                       "/mnt/usb0/PS5-SaveCloud/backups","/mnt/usb1/savecloud/google.json"};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++){strcpy(item.path,bad[i]);assert(sc_validate_source(&item));}
    strcpy(item.path,"/mnt/ext1/my-game/saves");assert(!sc_validate_source(&item));
    strcpy(item.path,"/mnt/usb7/my-game/saves");assert(!sc_validate_source(&item));
    strcpy(item.title_id,"PPSA12x45");assert(sc_validate_source(&item));strcpy(item.title_id,"PPSA99310");
    char root[]="/tmp/savecloud-source-test-XXXXXX";assert(mkdtemp(root));
    strcpy(item.path,root);
    directory(root,"user_a");directory(root,"user_a/save");directory(root,"user_a/cache");
    directory(root,"user_a/save-tx");directory(root,"user_a/save-tx/work");
    put(root,"user_a/account.uid","identity");put(root,"user_a/save/progress.bin","progress");
    put(root,"user_a/save/.index","index");put(root,"user_a/cache/shader","exclude");
    put(root,"user_a/save-tx/work/uncommitted.bin","exclude");
    put(root,"instance.lock","");
    assert(sc_source_exists(&item));assert(!sc_walk_source(&item,inspect,NULL));
    assert(seen==3 && account==1 && progress==1 && hidden==1);
    uint64_t first,again,changed;assert(!sc_source_signature(&item,&first));assert(!sc_source_signature(&item,&again));assert(first==again);
    put(root,"user_a/save/progress.bin","new progress contents");assert(!sc_source_signature(&item,&changed));assert(first!=changed);
    char linkpath[2048];snprintf(linkpath,sizeof linkpath,"%s/user_a/save/escape",root);assert(!symlink("/etc/passwd",linkpath));
    assert(sc_walk_source(&item,inspect,NULL)<0);assert(!unlink(linkpath));
    char config[2048];snprintf(config,sizeof config,"%s/sources.tsv",root);
    FILE *f=fopen(config,"w");assert(f);
    fputs("PPSA12345\tCustom port\t/data/custom/saves\nPPSA12345\tDuplicate\t/data/custom/saves\nPPSA12346\tBad\t/data/../user\n",f);fclose(f);
    sc_source sources[SC_MAX_SOURCES];size_t count=sc_load_sources(config,sources,SC_MAX_SOURCES);
    assert(count==100);assert(!strcmp(sources[99].title_id,"PPSA12345"));
    assert(!strcmp(sources[3].path,"/data/mario-wonder-ps5/saves"));
    assert(!strcmp(sources[9].path,"/data/homebrew/PPSA93339/user/save"));
    int found_portworld=0;
    for(size_t i=0;i<count;i++) if(!strcmp(sources[i].title_id,"PPSA99180") && !strcmp(sources[i].path,"/mnt/usb1/mkwps5/profile"))found_portworld=1;
    assert(found_portworld);
    char resolved[1024];
    assert(!sc_resolve_port_destination(sources,count,"PPSA99310","/mnt/usb1/mario-wonder-ps5/saves",resolved,sizeof resolved,usb_present,"one"));
    assert(!strcmp(resolved,"/mnt/usb0/mario-wonder-ps5/saves"));
    assert(sc_resolve_port_destination(sources,count,"PPSA99310","/mnt/usb1/mario-wonder-ps5/saves",resolved,sizeof resolved,usb_present,"ambiguous")==-2);
    assert(sc_resolve_port_destination(sources,count,"PPSA99310","/mnt/usb1/mario-wonder-ps5/saves",resolved,sizeof resolved,absent,NULL)==-3);
    assert(sc_resolve_port_destination(sources,count,"PPSA99310","/mnt/usb1/unregistered/saves",resolved,sizeof resolved,usb_present,"one")==-1);
    assert(!sc_resolve_port_destination(sources,count,"PPSA99310","/data/mario-wonder-ps5/saves",resolved,sizeof resolved,internal_present,NULL));
    assert(!strcmp(resolved,"/data/mario-wonder-ps5/saves"));
    assert(!sc_resolve_port_destination(sources,count,"PPSA99310","/data/mario-wonder-ps5/saves",resolved,sizeof resolved,usb_present,"one"));
    assert(!strcmp(resolved,"/mnt/usb0/mario-wonder-ps5/saves"));
    assert(sc_resolve_port_destination(sources,count,"PPSA99310","/data/mario-wonder-ps5/saves",resolved,sizeof resolved,both_present,NULL)==-2);
    assert(sc_resolve_port_destination(sources,count,"PPSA99310","/data/mario-wonder-ps5/saves",resolved,sizeof resolved,absent,NULL)==-3);
    assert(!sc_resolve_port_destination(sources,count,"PPSA99310","/data/mario-wonder-ps5/saves",resolved,sizeof resolved,portable_present,NULL));
    assert(!strcmp(resolved,"/mnt/usb1/homebrew/PPSA99310/data/saves"));
    assert(sc_load_sources(config,sources,2)==2);
    printf("PASS: native folder adapters preserve profiles, exclude caches/work, reject traversal and symlinks, track changes and deduplicate registry sources\n");
    printf("PASS: USB0-7 and Port World discovery; USB-number changes resolve uniquely; absent or ambiguous drives cannot redirect recovery\n");
    printf("PASS: older internal-storage archives resolve to the unique current USB save folder\n");
    return 0;
}
