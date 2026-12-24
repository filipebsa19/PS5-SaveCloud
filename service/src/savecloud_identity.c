/* Edition-independent catalogue metadata. No save data is interpreted here. */
#include "savecloud_identity.h"
#include <minizip/unzip.h>
#include <openssl/sha.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static size_t normalized(const char *input,char output[512]) {
    size_t n=0;
    if (!input) return 0;
    for (const unsigned char *p=(const unsigned char*)input;*p && n<510;p++) {
        if(!strncmp((const char*)p,"\xe2\x84\xa2",3)){p+=2;continue;}
        if(!strncmp((const char*)p,"\xc2\xae",2)){p++;continue;}
        if (isalnum(*p) || *p>=128) output[n++]=(char)(*p<128 ? tolower(*p) : *p);
    }
    output[n]=0;return n;
}
int sc_identity_same_name(const char *left,const char *right) {
    char a[512],b[512];
    return normalized(left,a)>=1 && normalized(right,b)>=1 && !strcmp(a,b);
}
int sc_identity_version_newer(const char *backup,const char *installed) {
    unsigned a[3],b[3];char end;
    if (!backup || !installed || sscanf(backup,"%u.%u.%u%c",a,a+1,a+2,&end)!=3 ||
        sscanf(installed,"%u.%u.%u%c",b,b+1,b+2,&end)!=3) return -1;
    return a[0]>b[0] || (a[0]==b[0] && (a[1]>b[1] || (a[1]==b[1] && a[2]>b[2])));
}
int sc_identity_make(sc_game_identity *id,const char *name,const char *platform,const char *version) {
    memset(id,0,sizeof *id);
    if (!name || !*name || strlen(name)>=sizeof id->name ||
        (strcmp(platform,"PS5") && strcmp(platform,"PS4") && strcmp(platform,"port"))) return -1;
    for (const unsigned char *p=(const unsigned char*)name;*p;p++) if (*p<32) return -1;
    char text[512];if (normalized(name,text)<1) return -1;
    unsigned char digest[SHA256_DIGEST_LENGTH];
    SHA256((const unsigned char*)text,strlen(text),digest);
    snprintf(id->key,sizeof id->key,"%s:",platform);size_t at=strlen(id->key);
    for (unsigned i=0;i<sizeof digest;i++) snprintf(id->key+at+2*i,3,"%02x",digest[i]);
    snprintf(id->name,sizeof id->name,"%s",name);snprintf(id->platform,sizeof id->platform,"%s",platform);
    if (version && strlen(version)<sizeof id->version && strspn(version,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ._-+")==strlen(version)) snprintf(id->version,sizeof id->version,"%s",version);
    return 0;
}
int sc_identity_write(const char *path,const sc_game_identity *id) {
    FILE *f=fopen(path,"w");if (!f) return -1;
    int failed=fprintf(f,"PS5SAVECLOUDIDENTITY\t1\n%s\n%s\n%s\n",id->platform,id->name,id->version)<0;
    if (fflush(f) || fsync(fileno(f))) failed=1;
    if (fclose(f)) failed=1;
    return failed ? -1 : 0;
}
int sc_identity_read_zip(const char *archive,const char *title,sc_game_identity *id) {
    memset(id,0,sizeof *id);
    if (!title || strlen(title)!=9 || strspn(title+4,"0123456789")!=5 ||
        (strncmp(title,"PPSA",4) && strncmp(title,"CUSA",4))) return -1;
    char name[96];snprintf(name,sizeof name,"%s/savecloud-identity.tsv",title);
    unzFile z=unzOpen64(archive);if (!z) return -1;int result=-1;
    if (unzLocateFile(z,name,1)!=UNZ_OK) goto done;
    unz_file_info64 info;
    if (unzGetCurrentFileInfo64(z,&info,NULL,0,NULL,0,NULL,0)!=UNZ_OK || info.uncompressed_size>1024 || (info.flag&1) || unzOpenCurrentFile(z)!=UNZ_OK) goto done;
    char data[1025];size_t total=0;int n;
    while ((n=unzReadCurrentFile(z,data+total,1024-total))>0) {total+=(size_t)n;if (total==1024) break;}
    int closed=unzCloseCurrentFile(z);data[total]=0;
    if (n<0 || closed!=UNZ_OK || total!=info.uncompressed_size) goto done;
    const char *header="PS5SAVECLOUDIDENTITY\t1\n";
    if (strncmp(data,header,strlen(header))) goto done;
    char *platform=data+strlen(header),*game=strchr(platform,'\n');if (!game) goto done;*game++=0;
    char *version=strchr(game,'\n');if (!version) goto done;*version++=0;
    char *end=strchr(version,'\n');if (!end || end[1]) goto done;*end=0;
    result=sc_identity_make(id,game,platform,version);
done:
    unzClose(z);return result;
}
