#define _GNU_SOURCE
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "savecloud_recovery.h"
#include "savecloud_title_identity.h"
#include "savecloud_sources.h"
#define MAX_PATH_LEN 1024
#define SC_RETARGET_HISTORY_ROOT "/tmp/savecloud-titlemap-test-history"
typedef struct {char path[1024],title_id[32],save_name[256],user_id[16];int is_usb,is_ps4;} save_entry_t;
typedef struct {char kind,prefix[512],uid[16],name[256];int ps4;} sc_restore_item;
typedef struct {char token[33],root[1024],title[16],target_title[16];sc_restore_item items[256];unsigned count;} sc_restore_plan;
static sc_restore_plan recovery;
static save_entry_t g_saves[16];static int g_save_count,g_mounted;
static char g_mount_point[1024],mounted_image[1600],reply[2048],fixture[256];
static int busy,backup_called,fail_next_copy,fail_rename_at,rename_calls,generic_pair;
static int delete_recursive(const char *path);
static int sc_retarget_pair_allowed(void){return generic_pair || sc_title_data_compatible(recovery.title,recovery.target_title);}
static int chives_is_sidecar(const char *relative){return !strcmp(relative,"chives.json");}
typedef struct {const char *original;unsigned checked;} sc_native_compare;
static int sc_compare_native_file(const sc_source *source,const char *path,const char *relative,void *opaque){(void)source;sc_native_compare *c=opaque;if(chives_is_sidecar(relative)||!strncmp(relative,"sce_sys/",8))return 0;char expected[2048];snprintf(expected,sizeof expected,"%s/%s",c->original,relative);if(!sc_files_equal(path,expected))return -1;c->checked++;return 0;}
/* A deliberately non-cryptographic fake image for exercising the real recovery
 * transaction on the PC. Metadata and game data are separate plain fields. */
typedef struct {char metadata[32],name[64];unsigned bytes;} fake_image;
static fake_image mounted_header;
static void write_bytes(const char *path,const void *data,size_t length) {
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(data,1,length,f)==length);assert(!fclose(f));
}
static void fake_write(const char *path,const char *name,const char *data) {
    fake_image h={0};strcpy(h.metadata,"GENUINE-TARGET-METADATA");strcpy(h.name,name);h.bytes=strlen(data);
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(&h,1,sizeof h,f)==sizeof h);assert(fwrite(data,1,h.bytes,f)==h.bytes);assert(!fclose(f));
}
static int copy_file(const char *from,const char *to) {
    if (fail_next_copy && strstr(to,".savecloud-new-")) {fail_next_copy=0;return -1;}
    int a=open(from,O_RDONLY),b=open(to,O_WRONLY|O_CREAT|O_TRUNC,0600);if(a<0||b<0)return -1;
    char buf[4096];ssize_t n;int r=0;
    while((n=read(a,buf,sizeof buf))>0) if(write(b,buf,n)!=n){r=-1;break;}
    if(n<0||fsync(b))r=-1;close(a);close(b);return r;
}
static int mount_by_path(const char *path) {
    assert(!g_mounted);FILE *f=fopen(path,"rb");if(!f)return -1;
    assert(fread(&mounted_header,1,sizeof mounted_header,f)==sizeof mounted_header);
    assert(mounted_header.bytes<4096);char data[4096];assert(fread(data,1,mounted_header.bytes,f)==mounted_header.bytes);fclose(f);
    snprintf(g_mount_point,sizeof g_mount_point,"%s/mount",fixture);mkdir(g_mount_point,0700);
    char target[1200];snprintf(target,sizeof target,"%s/%s",g_mount_point,mounted_header.name);write_bytes(target,data,mounted_header.bytes);
    snprintf(target,sizeof target,"%s/sce_sys",g_mount_point);mkdir(target,0700);snprintf(target,sizeof target,"%s/sce_sys/param.sfo",g_mount_point);write_bytes(target,mounted_header.metadata,sizeof mounted_header.metadata);
    strcpy(mounted_image,path);g_mounted=1;return 0;
}
static int unmount_save(void) {
    char target[1500],data[4096],metadata[32];snprintf(target,sizeof target,"%s/%s",g_mount_point,mounted_header.name);
    FILE *f=fopen(target,"rb");assert(f);size_t n=fread(data,1,sizeof data,f);assert(!ferror(f));fclose(f);
    snprintf(target,sizeof target,"%s/sce_sys/param.sfo",g_mount_point);f=fopen(target,"rb");assert(f);assert(fread(metadata,1,32,f)==32);fclose(f);
    assert(!memcmp(metadata,mounted_header.metadata,32));mounted_header.bytes=n;
    f=fopen(mounted_image,"wb");assert(f);assert(fwrite(&mounted_header,1,sizeof mounted_header,f)==sizeof mounted_header);assert(fwrite(data,1,n,f)==n);fclose(f);
    delete_recursive(g_mount_point);rmdir(g_mount_point);
    g_mounted=0;return 0;
}
static int cmp_cloud_running(void){return busy;}
static void scan_saves(void){}
static int sc_before_restore_title(const char *title,char *buffer,char *error,size_t cap){(void)title;(void)buffer;(void)error;(void)cap;backup_called++;return 0;}
static void http_json(int sock,const char *json){(void)sock;snprintf(reply,sizeof reply,"%s",json);}
static void sc_restore_error(int sock,const char *error){(void)sock;snprintf(reply,sizeof reply,"ERROR: %s",error);}
static int delete_recursive(const char *path) {
    DIR *d=opendir(path);if(!d)return unlink(path);struct dirent *e;char child[2048];
    while((e=readdir(d))) {if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;snprintf(child,sizeof child,"%s/%s",path,e->d_name);struct stat st;assert(!lstat(child,&st));if(S_ISDIR(st.st_mode)){delete_recursive(child);rmdir(child);}else unlink(child);}closedir(d);return 0;
}
static int test_rename(const char *from,const char *to) {
    rename_calls++;
    if(fail_rename_at && rename_calls==fail_rename_at){errno=EIO;return -1;}
    return rename(from,to);
}
#define rename test_rename
#include "savecloud_retarget.inc"
#undef rename
static void setup(void) {
    char pattern[]="/tmp/savecloud-title-recovery-XXXXXX";strcpy(fixture,mkdtemp(pattern));
    memset(&recovery,0,sizeof recovery);snprintf(recovery.root,sizeof recovery.root,"%s/archive",fixture);assert(!mkdir(recovery.root,0700));
    strcpy(recovery.title,"PPSA38500");strcpy(recovery.target_title,"PPSA01547");strcpy(recovery.token,"0123456789abcdef0123456789abcdef");
    const char *names[]={"sdimg_SAVEDATAPlayer","sdimg_SAVEDATASettingsProfileSettings","sdimg_sce_sdmemory","sdimg_SAVEDATASARC0000"};
    for(unsigned i=0;i<4;i++) {
        sc_restore_item *item=&recovery.items[i];item->kind='N';strcpy(item->uid,"00000001");strcpy(item->name,names[i]);snprintf(item->prefix,sizeof item->prefix,"slot%u",i);
        char directory[1200],path[1400];snprintf(directory,sizeof directory,"%s/%s",recovery.root,item->prefix);assert(!mkdir(directory,0700));snprintf(path,sizeof path,"%s/%s",directory,sc_title_game_file(names[i]));write_bytes(path,"RESTORED-PROGRESS",17);
        save_entry_t *entry=&g_saves[i];memset(entry,0,sizeof *entry);strcpy(entry->title_id,recovery.target_title);strcpy(entry->user_id,"00000001");strcpy(entry->save_name,names[i]);snprintf(entry->path,sizeof entry->path,"%s/%s",fixture,names[i]);fake_write(entry->path,sc_title_game_file(names[i]),"CURRENT-PROGRESS");
    }
    g_save_count=recovery.count=4;busy=backup_called=fail_next_copy=fail_rename_at=rename_calls=generic_pair=0;reply[0]=0;
}
static void assert_contents(const char *expected) {
    for(unsigned i=0;i<4;i++) {
        FILE *f=fopen(g_saves[i].path,"rb");assert(f);fake_image h;char data[256]={0};assert(fread(&h,1,sizeof h,f)==sizeof h);assert(!strcmp(h.metadata,"GENUINE-TARGET-METADATA"));assert(fread(data,1,h.bytes,f)==h.bytes);fclose(f);assert(!strcmp(data,expected));
    }
}
int main(void) {
    assert(sc_title_data_compatible("PPSA38500","PPSA01547"));
    assert(!sc_title_data_compatible("PPSA38500","PPSA99999"));
    assert(!sc_title_game_file("sdimg_SAVEDATASARC0000/../sce_sys"));
    assert(!strcmp(sc_title_game_file("sdimg_SAVEDATASARC0000"),"SARC0000"));
    assert(sc_backup_is_recovery_point("20240120-120000_PPSA01547_token_confirmed.zip"));
    assert(!sc_backup_is_recovery_point("20240120-120000_PPSA01547_all_enc.zip"));
    setup();sc_retarget_native(0,"{}","00000001","00000001",0,NULL);assert(strstr(reply,"\"ok\":true"));assert_contents("CURRENT-PROGRESS");assert(!backup_called);
    setup();g_save_count=3;sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"Create the missing slot"));assert_contents("CURRENT-PROGRESS");assert(!backup_called);
    setup();sc_retarget_native(0,"{}","deadbeef","00000001",1,NULL);assert(strstr(reply,"Create the missing slot"));assert_contents("CURRENT-PROGRESS");
    setup();strcpy(recovery.items[3].name,"sdimg_UNKNOWN");sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"Create the missing slot"));assert_contents("CURRENT-PROGRESS");
    setup();busy=1;sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"Wait for"));assert_contents("CURRENT-PROGRESS");
    setup();fail_next_copy=1;sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"no saves were installed"));assert_contents("CURRENT-PROGRESS");
    setup();fail_rename_at=4;sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"all original saves were put back"));assert_contents("CURRENT-PROGRESS");
    setup();sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"\"installed\":true"));assert(strstr(reply,"\"metadata_replaced\":false"));assert(backup_called==1);assert_contents("RESTORED-PROGRESS");assert(!recovery.token[0]);
    setup();generic_pair=1;strcpy(recovery.title,"PPSA70001");strcpy(recovery.target_title,"PPSA70002");recovery.count=g_save_count=1;
    strcpy(recovery.items[0].name,"sdimg_ANY_FUTURE_SLOT");strcpy(g_saves[0].title_id,recovery.target_title);strcpy(g_saves[0].save_name,"sdimg_ANY_FUTURE_SLOT");
    char old[1400],data[1400];snprintf(old,sizeof old,"%s/slot0/Player",recovery.root);assert(!unlink(old));snprintf(data,sizeof data,"%s/slot0/progress.dat",recovery.root);write_bytes(data,"FUTURE-GAME-PROGRESS",20);fake_write(g_saves[0].path,"progress.dat","NEW-GAME-PROGRESS");
    sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"\"installed\":true"));
    setup();snprintf(data,sizeof data,"%s/slot0/new-format-only.dat",recovery.root);write_bytes(data,"INCOMPATIBLE",12);sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"incompatible data-file layouts"));assert_contents("CURRENT-PROGRESS");
    setup();generic_pair=1;strcpy(recovery.title,"CUSA70001");strcpy(recovery.target_title,"CUSA70002");recovery.count=g_save_count=1;recovery.items[0].ps4=g_saves[0].is_ps4=1;strcpy(g_saves[0].title_id,recovery.target_title);
    char companion[1400];snprintf(companion,sizeof companion,"%s/SAVEDATAPlayer.bin",fixture);write_bytes(companion,"UNCHANGED-NATIVE-COMPANION",26);
    sc_retarget_native(0,"{}","00000001","00000001",1,NULL);assert(strstr(reply,"\"installed\":true"));
    FILE *companion_file=fopen(companion,"rb");assert(companion_file);char companion_data[27]={0};assert(fread(companion_data,1,26,companion_file)==26);fclose(companion_file);assert(!strcmp(companion_data,"UNCHANGED-NATIVE-COMPANION"));
    puts("PASS: title compatibility, protected checkpoint, dry run, missing slot, wrong profile, unknown slot, busy guard, copy failure, rollback and successful data-only recovery");
    return 0;
}
