#define _GNU_SOURCE
#include "savecloud_identity.h"
#include "savecloud_online.h"
#include <minizip/zip.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void archive(const char *path,const char *title,const char *identity) {
    zipFile z=zipOpen64(path,APPEND_STATUS_CREATE);assert(z);char entry[128];
    snprintf(entry,sizeof entry,"%s/savecloud-identity.tsv",title);
    assert(zipOpenNewFileInZip(z,entry,NULL,NULL,0,NULL,0,NULL,0,0)==ZIP_OK);
    assert(zipWriteInFileInZip(z,identity,(unsigned)strlen(identity))==ZIP_OK);
    assert(zipCloseFileInZip(z)==ZIP_OK);assert(zipClose(z,NULL)==ZIP_OK);
}
int main(void) {
    sc_game_identity a,b,c;
    assert(!sc_identity_make(&a,"A Future Game","PS5","01.000.000"));
    assert(!sc_identity_make(&b,"a future game","PS5","02.001.000"));
    assert(!strcmp(a.key,b.key));assert(strcmp(a.version,b.version));
    assert(!sc_identity_make(&c,"A Future Game","PS4","01.000.000"));assert(strcmp(a.key,c.key));
    assert(sc_identity_same_name("A Future Game","A FUTURE GAME"));
    assert(!sc_identity_same_name("A Future Game 2","A Future Game"));
    assert(!sc_identity_same_name("",""));assert(sc_identity_make(&c,"bad\nname","PS5","")<0);
    assert(!sc_identity_make(&c,"Go","PS5","01.000.000"));
    assert(sc_identity_version_newer("02.003.001","01.999.999")==1);
    assert(sc_identity_version_newer("01.002.000","01.003.000")==0);
    assert(sc_identity_version_newer("","01.003.000")==-1);
    assert(!sc_identity_make(&c,"A Future Game","PS5","bad\"version"));assert(!c.version[0]);
    char folder[]="/tmp/savecloud-identity-XXXXXX";assert(mkdtemp(folder));char zip[256];snprintf(zip,sizeof zip,"%s/backup.zip",folder);
    archive(zip,"PPSA70001","PS5SAVECLOUDIDENTITY\t1\nPS5\nA Future Game\n01.000.000\n");
    assert(!sc_identity_read_zip(zip,"PPSA70001",&c));assert(!strcmp(a.key,c.key));assert(sc_identity_read_zip(zip,"PPSA70002",&c)<0);
    char title[256];assert(!sc_online_extract_title("<html><h1>Demon&#039;s <span>Souls</span></h1></html>",title,sizeof title));assert(!strcmp(title,"Demon's Souls"));
    assert(sc_online_extract_title("<h1>Just a moment...</h1>",title,sizeof title)<0);
    assert(sc_online_extract_title("<h1>PlayStation 5 game update database</h1>",title,sizeof title)<0);
    assert(sc_online_extract_title("<h1>404 Not Found</h1>",title,sizeof title)<0);
    sc_online_result result;assert(sc_online_lookup("PPSA/evil",&result)<0);assert(!result.url[0]);
    unlink(zip);rmdir(folder);
    puts("PASS: future-game identity across editions/versions, platform separation, ZIP identity, metadata validation, public-catalogue parsing and invalid-ID rejection");
    return 0;
}
