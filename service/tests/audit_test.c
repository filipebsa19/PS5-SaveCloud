#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <pthread.h>
#include <dirent.h>
#include <unistd.h>
#include <assert.h>
#include <minizip/zip.h>
#include "savecloud_recovery.h"
#define BACKUP_DEFAULT_LOCAL_DIR "."
typedef struct {struct {struct {char *path;}usb;}targets;}cloud_config_t;
static void sc_resolve_external(cloud_config_t *c){}
static int sc_disk_connected(cloud_config_t *c){return 0;}
static int backup_name_has_stamp(const char *n){return n[15]=='_';}
#include "savecloud_audit.inc"
#define T "PPSA12345"
#define N "./" T "/all/20261223-110000_" T "_abc_all_enc.zip"
static void add(zipFile z,const char *name,int blocks){
 char data[65536]={1};
 assert(!zipOpenNewFileInZip(z,name,NULL,NULL,0,NULL,0,NULL,0,0));
 while(blocks--)assert(!zipWriteInFileInZip(z,data,sizeof data));
 assert(!zipCloseFileInZip(z));
}
int main(void){
 char dir[]="/tmp/sc-audit-XXXXXX";assert(mkdtemp(dir)&&!chdir(dir));
 mkdir(T,0700);mkdir(T "/all",0700);
 zipFile z=zipOpen(N,0);assert(z);
 add(z,T "/savecloud-map.tsv",1);add(z,T "/plain/source-0/file",260);assert(!zipClose(z,NULL));
 struct stat s;assert(!stat(N,&s));
 cloud_config_t c={0};
 sc_audit_idle(&c);assert(sc_reader.zip&&!strcmp(sc_integrity(N,&s),"pending"));
 sc_audit_end(-1);assert(!strcmp(sc_integrity(N,&s),"pending"));
 sc_audit_idle(&c);sc_audit_idle(&c);assert(!strcmp(sc_integrity(N,&s),"ok"));
 sc_checks[0].checked-=86401;assert(!strcmp(sc_integrity(N,&s),"pending"));
 FILE *f=fopen(N,"r+b");fseek(f,200000,SEEK_SET);fputc(33,f);fclose(f);
 assert(!stat(N,&s));sc_audit_idle(&c);sc_audit_idle(&c);assert(!strcmp(sc_integrity(N,&s),"failed"));
 assert(!truncate(N,10));assert(!stat(N,&s));assert(!strcmp(sc_integrity(N,&s),"pending"));
 sc_audit_idle(&c);assert(!strcmp(sc_integrity(N,&s),"failed"));unlink(N);
 puts("PASS: multi-step CRC, pause, expiry, single-byte corruption and truncation");
}
