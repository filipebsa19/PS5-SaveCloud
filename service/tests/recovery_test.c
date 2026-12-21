#define _GNU_SOURCE
#include "savecloud_recovery.h"
#include "savecloud_events.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static void put(const char *path,const char *data) {FILE *f=fopen(path,"w");assert(f);fputs(data,f);fclose(f);}
int main(int argc,char **argv) {
    assert(!strcmp(sc_native_directory("sdimg_sce_bu_SAVEDATAPlayer"),"SAVEDATAPlayer"));
    assert(!strcmp(sc_native_directory("sdimg_SAVEDATAPlayer"),"SAVEDATAPlayer"));
    assert(sc_native_backup_filename("sdimg_sce_bu_sce_sdmemory"));
    assert(!sc_native_backup_filename("sdimg_sce_sdmemory"));
    assert(!sc_native_directory("sdimg_sce_bu_../escape"));
    assert(!sc_native_directory("sdimg_sce_bu_foo/bar"));
    if (argc==4) {
        uint64_t bytes;unsigned files;char error[512];
        int okay=!sc_unpack_backup(argv[1],argv[2],&bytes,&files,error,sizeof error);
        assert(okay==atoi(argv[3]));printf("ZIP expected=%d result=%d files=%u\n",atoi(argv[3]),okay,files);return 0;
    }
    const char *bad[]={"../save","game/../save","/user/save","game//save","C:/save","game\\save","game/./save",""};
    for (unsigned i=0;i<sizeof bad/sizeof bad[0];i++) assert(!sc_relative_path(bad[i]));
    assert(sc_relative_path("game/user_a/save/.index"));
    sc_events events={0};
    sc_events_observe(&events,"PPSA11111",1,0,15000);
    sc_events_observe(&events,"PPSA22222",2,10000,15000);
    assert(!sc_events_due(&events,24999));assert(!strcmp(sc_events_due(&events,25000),"PPSA11111"));
    sc_events_observe(&events,"",0,27000,15000);
    assert(!strcmp(sc_events_due(&events,50000),"PPSA11111"));
    sc_events_complete(&events,"PPSA11111");assert(!strcmp(sc_events_due(&events,50000),"PPSA22222"));
    sc_events_observe(&events,"PPSA22222",3,51000,15000);assert(!sc_events_due(&events,60000));
    sc_events_observe(&events,"",0,61000,15000);assert(!sc_events_due(&events,75999));assert(sc_events_due(&events,76000));
    char root[]="/tmp/savecloud-recovery-test-XXXXXX";assert(mkdtemp(root));
    char source[1024],target[1024],file[2048],previous[2048];
    snprintf(source,sizeof source,"%s/staged",root);assert(!mkdir(source,0700));
    snprintf(target,sizeof target,"%s/installed",root);assert(!mkdir(target,0700));
    snprintf(file,sizeof file,"%s/old.bin",target);put(file,"old save");
    snprintf(file,sizeof file,"%s/.index",source);put(file,"hidden save index");
    assert(!sc_replace_tree(source,target,previous,sizeof previous));
    char old[4096];snprintf(old,sizeof old,"%s/old.bin",previous);assert(!access(old,R_OK));
    snprintf(file,sizeof file,"%s/.index",target);assert(!access(file,R_OK));
    snprintf(old,sizeof old,"%s/.index",source);assert(sc_files_equal(old,file));
    put(file,"different");assert(!sc_files_equal(old,file));
    snprintf(file,sizeof file,"%s/link",source);assert(!symlink("/etc/passwd",file));
    snprintf(file,sizeof file,"%s/reject-symlink",root);assert(sc_copy_tree(source,file)<0);
    puts("PASS: close-event queue, delayed jobs, reopen protection, profile tree replacement, previous-save preservation, hidden files, symlink/path rejection and byte comparisons");
    char port_source[1200],port_target[1200],port_file[1600];
    snprintf(port_source,sizeof port_source,"%s/port-source",root);assert(!mkdir(port_source,0700));
    snprintf(port_file,sizeof port_file,"%s/option.sav",port_source);put(port_file,"port progress");assert(!chmod(port_file,0444));
    snprintf(port_target,sizeof port_target,"%s/port-parent/save",root);
    assert(!sc_replace_port_tree(port_source,port_target,previous,sizeof previous));
    snprintf(port_file,sizeof port_file,"%s/option.sav",port_target);struct stat mode;assert(!stat(port_file,&mode));assert((mode.st_mode&0777)==0666);
    assert(!stat(port_target,&mode));assert((mode.st_mode&0777)==0777);
    puts("PASS: restored port directories and files remain writable by the game");
    return 0;
}
