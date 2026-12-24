#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>
#include <minizip/zip.h>
#define SC_DIGEST_DIR "digest"
#define SC_OUTBOX "queue"
#define MAX_PATH_LEN 1024
typedef struct {const char *name,*path;}zip_file_t;
typedef struct {struct {struct {int enabled;const char *path;} local,usb;int drive_enabled;} targets;}cloud_config_t;
static int sc_disk_connected(const cloud_config_t *c){return c->targets.usb.enabled;}
static int backup_name_has_stamp(const char *s){return s[15]=='_';}
static int sc_backup_is_recovery_point(const char *s){return !!strstr(s,"_confirmed.zip");}
static void cloud_backup_file_dir(const char *p,const char *t,const char *u,char *d,size_t n){snprintf(d,n,"%s",p);}
static int remote=1;
static int sc_drive_has_archive(const char *id,const char *name,uint64_t size){return remote&&size&&strcmp(id,"file")==0;}
#include "savecloud_changes.inc"
#define T "PPSA00001"
#define N "20261223-110000_" T "_test_all_enc.zip"
#define P T "/portable/12345678/sdimg_slot/"
static void add(zipFile z,const char *name,const char *data){
 assert(!zipOpenNewFileInZip(z,name,NULL,NULL,0,NULL,0,NULL,0,0));
 assert(!zipWriteInFileInZip(z,data,strlen(data)));assert(!zipCloseFileInZip(z));
}
int main(void){
 char dir[]="/tmp/sc-digest-XXXXXX";assert(mkdtemp(dir)&&!chdir(dir));
 zipFile z=zipOpen(N,0);assert(z);
 add(z,P "save","abc");add(z,P "sce_sys/param.sfo","new");add(z,T "/12345678/sdimg_slot","raw");add(z,T "/plain/source-0/file","abc");assert(!zipClose(z,NULL));
 FILE *f=fopen("save","wb");assert(f);fputs("abc",f);fclose(f);
 zip_file_t files[]={{T "/plain/source-0/file","save"},{P "save","save"},{P "sce_sys/param.sfo","save"},{T "/12345678/sdimg_slot","save"}};
 sc_content_id a,b;cloud_config_t c={0};c.targets.local.path=".";c.targets.local.enabled=1;
 assert(sc_content_digest(T,files,4,NULL,&a)&&sc_unchanged(&c,T,&a));
 assert(sc_content_digest(T,files,1,NULL,&b)&&!sc_unchanged(&c,T,&b));
 assert(!sc_content_digest(T,files+2,2,NULL,&b));
 files[1].name=T "/portable/87654321/sdimg_slot/save";
 assert(sc_content_digest(T,files,4,NULL,&b)&&!sc_unchanged(&c,T,&b));
 files[1].name=P "save";f=fopen("save","wb");fputs("abd",f);fclose(f);
 assert(sc_content_digest(T,files,4,NULL,&b)&&!sc_unchanged(&c,T,&b));
 c.targets.local.enabled=0;c.targets.drive_enabled=1;
 assert(!sc_unchanged(&c,T,&a));sc_note_uploaded(T,N,"drive:file",N,NULL);
 assert(sc_unchanged(&c,T,&a)&&!sc_unchanged(&c,T,&b));remote=0;assert(!sc_unchanged(&c,T,&a));
 mkdir("queue",0700);assert(!rename(N,"queue/" N));assert(sc_unchanged(&c,T,&a));
 assert(!truncate("queue/" N,9));assert(!sc_unchanged(&c,T,&a));
 FILE *slot=fopen("slot","wb");fputs("abc",slot);fclose(slot);
 zip_file_t y[]={{"PPSA26344/portable/12345678/sdimg_suckerpunchUser0/dis.dat","slot"},
                 {"PPSA26344/portable/12345678/sdimg_sce_sdmemory/memory.dat","save"}};
 assert(sc_content_digest("PPSA26344",y,2,NULL,&a));
 y[1].path="slot";assert(sc_content_digest("PPSA26344",y,2,NULL,&b)&&!sc_id_cmp(&a,&b));
 y[0].path="save";assert(sc_content_digest("PPSA26344",y,2,NULL,&b)&&sc_id_cmp(&a,&b));
 y[1].name="PPSA26344/portable/abcdef01/sdimg_sce_sdmemory/memory.dat";
 assert(sc_content_digest("PPSA26344",y,2,NULL,&a));y[1].path="save";
 assert(sc_content_digest("PPSA26344",y,2,NULL,&b)&&sc_id_cmp(&a,&b));
 puts("Content comparison OK including title-screen rewrite and profile separation");
}
