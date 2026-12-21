/* Strict staging and reversible directory replacement; never trusts ZIP destinations. */
#include "savecloud_recovery.h"
#include <minizip/unzip.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int sc_native_backup_filename(const char *filename) {
    return filename && !strncmp(filename,"sdimg_sce_bu_",13) && filename[13] && sc_relative_path(filename) && !strchr(filename,'/');
}
const char *sc_native_directory(const char *filename) {
    if(!filename || !sc_relative_path(filename) || strchr(filename,'/'))return NULL;
    if(sc_native_backup_filename(filename))return filename+13;
    return !strncmp(filename,"sdimg_",6) && filename[6] ? filename+6 : filename;
}
int sc_relative_path(const char *path) {
    if (!path || !*path || *path=='/' || strlen(path)>1000) return 0;
    const char *part=path;
    for (const char *p=path;;p++) {
        unsigned char ch=(unsigned char)*p;
        if ((ch && ch<32) || ch=='\\' || ch==':') return 0;
        if (ch!='/' && ch) continue;
        size_t n=(size_t)(p-part);
        if (!n || (n==1 && *part=='.') || (n==2 && part[0]=='.' && part[1]=='.')) return 0;
        if (!ch || !p[1]) return 1;
        part=p+1;
    }
}
static int directories(const char *path) {
    char copy[2048];
    if (strlen(path)>=sizeof copy) return -1;
    strcpy(copy,path);
    for (char *p=copy+1;;p++) {
        if (*p!='/' && *p) continue;
        char save=*p;*p=0;struct stat info;
        if (lstat(copy,&info)) {if (errno!=ENOENT || mkdir(copy,0700)) return -1;}
        else if (!S_ISDIR(info.st_mode)) {errno=ENOTDIR;return -1;}
        *p=save;if (!save) break;
    }
    return 0;
}
static int copy_regular(const char *source,const char *destination,mode_t mode) {
    int input=open(source,O_RDONLY|O_NOFOLLOW),output=-1,result=-1;
    if (input<0) return -1;
    struct stat info;
    if (fstat(input,&info) || !S_ISREG(info.st_mode)) goto done;
    output=open(destination,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,mode&0777);
    if (output<0) goto done;
    char buffer[65536];ssize_t count;
    while ((count=read(input,buffer,sizeof buffer))!=0) {
        if (count<0) {if (errno==EINTR) continue;goto done;}
        size_t offset=0;
        while (offset<(size_t)count) {
            ssize_t written=write(output,buffer+offset,(size_t)count-offset);
            if (written<0 && errno==EINTR) continue;
            if (written<=0) goto done;
            offset+=(size_t)written;
        }
    }
    if (fsync(output)) goto done;
    result=0;
done:
    {int saved=errno;if (output>=0 && close(output)) result=-1;close(input);errno=saved;}
    return result;
}
static int copy_tree(const char *source,const char *destination,unsigned depth) {
    if (depth>40) {errno=ELOOP;return -1;}
    struct stat info;
    if (lstat(source,&info)) return -1;
    if (S_ISREG(info.st_mode)) return copy_regular(source,destination,info.st_mode);
    if (!S_ISDIR(info.st_mode)) {errno=ELOOP;return -1;}
    if (mkdir(destination,info.st_mode&0777)) return -1;
    DIR *dir=opendir(source);if (!dir) return -1;
    struct dirent *item;int result=0;
    for (;;) {
        errno=0;item=readdir(dir);if (!item) {if (errno) result=-1;break;}
        if (!strcmp(item->d_name,".") || !strcmp(item->d_name,"..")) continue;
        char from[2048],to[2048];
        if (snprintf(from,sizeof from,"%s/%s",source,item->d_name)>=(int)sizeof from ||
            snprintf(to,sizeof to,"%s/%s",destination,item->d_name)>=(int)sizeof to ||
            copy_tree(from,to,depth+1)) {result=-1;break;}
    }
    closedir(dir);return result;
}
int sc_copy_tree(const char *source,const char *destination) {return copy_tree(source,destination,0);}
int sc_files_equal(const char *left,const char *right) {
    int a=open(left,O_RDONLY|O_NOFOLLOW),b=open(right,O_RDONLY|O_NOFOLLOW),equal=0;
    struct stat x,y;
    if (a<0 || b<0 || fstat(a,&x) || fstat(b,&y) || !S_ISREG(x.st_mode) || !S_ISREG(y.st_mode) || x.st_size!=y.st_size) goto done;
    char first[65536],second[65536];off_t total=0;
    while (total<x.st_size) {
        ssize_t n=read(a,first,sizeof first);if (n<0 && errno==EINTR) continue;if (n<=0) goto done;
        size_t used=0;
        while (used<(size_t)n) {ssize_t m=read(b,second+used,(size_t)n-used);if (m<0 && errno==EINTR) continue;if (m<=0) goto done;used+=(size_t)m;}
        if (memcmp(first,second,(size_t)n)) goto done;
        total+=n;
    }
    equal=1;
done:
    if (a>=0) close(a);if (b>=0) close(b);return equal;
}

int sc_unpack_backup(const char *zip,const char *destination,uint64_t *bytes,unsigned *files,char *error,size_t cap) {
    *bytes=0;*files=0;
    unzFile archive=unzOpen64(zip);
    if (!archive) {snprintf(error,cap,"Cannot read the backup ZIP");return -1;}
    unz_global_info64 global;
    int result=-1;
    if (unzGetGlobalInfo64(archive,&global)!=UNZ_OK || !global.number_entry || global.number_entry>65534) goto done;
    /* The caller supplies a freshly created empty, private staging directory. */
    DIR *dir=opendir(destination);if (!dir) goto done;
    struct dirent *item;int empty=1;
    while ((item=readdir(dir))) if (strcmp(item->d_name,".") && strcmp(item->d_name,"..")) {empty=0;break;}
    closedir(dir);if (!empty || unzGoToFirstFile(archive)!=UNZ_OK) goto done;
    for (ZPOS64_T index=0;index<global.number_entry;index++) {
        unz_file_info64 info;char name[1024],path[2048];
        if (unzGetCurrentFileInfo64(archive,&info,name,sizeof name,NULL,0,NULL,0)!=UNZ_OK ||
            info.size_filename>=sizeof name || !sc_relative_path(name) || (info.flag&1) ||
            (((info.external_fa>>16)&0170000)==0120000) ||
            info.uncompressed_size>UINT64_C(2147483648) || *bytes>UINT64_C(4294967296)-info.uncompressed_size ||
            snprintf(path,sizeof path,"%s/%s",destination,name)>=(int)sizeof path) goto done;
        if (name[strlen(name)-1]=='/') {if (directories(path)) goto done;}
        else {
            char parent[2048];strcpy(parent,path);*strrchr(parent,'/')=0;
            if (directories(parent) || unzOpenCurrentFile(archive)!=UNZ_OK) goto done;
            int fd=open(path,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600),failed=fd<0;
            char buffer[65536];int count=0;uint64_t actual=0;
            while (!failed && (count=unzReadCurrentFile(archive,buffer,sizeof buffer))>0) {
                size_t offset=0;actual+=(unsigned)count;
                if (actual>info.uncompressed_size) {failed=1;break;}
                while (offset<(size_t)count) {
                    ssize_t written=write(fd,buffer+offset,(size_t)count-offset);
                    if (written<0 && errno==EINTR) continue;
                    if (written<=0) {failed=1;break;}
                    offset+=(size_t)written;
                }
            }
            if (count<0 || actual!=info.uncompressed_size) failed=1;
            if (fd>=0) {if (fsync(fd)) failed=1;if (close(fd)) failed=1;}
            /* minizip verifies the stored CRC, including data-descriptor ZIPs. */
            if (unzCloseCurrentFile(archive)!=UNZ_OK) failed=1;
            if (failed) goto done;
            (*files)++;*bytes+=actual;
        }
        if (index+1<global.number_entry && unzGoToNextFile(archive)!=UNZ_OK) goto done;
    }
    result=0;
done:
    unzClose(archive);
    if (result) snprintf(error,cap,"Invalid, damaged or unsafe backup ZIP; original saves were not changed");
    return result;
}
int sc_replace_tree(const char *staged,const char *destination,char *previous,size_t cap) {
    char temp[2048],parent[2048];struct stat info;
    if (strlen(destination)>1500) return -1;
    strcpy(parent,destination);char *slash=strrchr(parent,'/');if (!slash) return -1;*slash=0;
    if (directories(parent)) return -1;
    snprintf(temp,sizeof temp,"%s.savecloud-new-XXXXXX",destination);
    if (!mkdtemp(temp)) return -1;
    /* Copy into a new sibling on the destination filesystem before swapping. */
    char next[2048];snprintf(next,sizeof next,"%s/tree",temp);
    if (sc_copy_tree(staged,next)) return -1;
    int exists=!lstat(destination,&info);
    if (exists && !S_ISDIR(info.st_mode)) return -1;
    if (!exists && errno!=ENOENT) return -1;
    snprintf(previous,cap,"%s/previous",temp);
    if (exists && rename(destination,previous)) return -1;
    if (rename(next,destination)) {if (exists) rename(previous,destination);return -1;}
    if (!exists) previous[0]=0;
    return 0;
}
static int port_writable(const char *path,unsigned depth) {
    if(depth>40)return -1;struct stat st;if(lstat(path,&st))return -1;
    if(S_ISLNK(st.st_mode))return -1;
    if(S_ISREG(st.st_mode))return chmod(path,0666);
    if(!S_ISDIR(st.st_mode) || chmod(path,0777))return -1;
    DIR *dir=opendir(path);if(!dir)return -1;struct dirent *e;int result=0;
    while((e=readdir(dir))){
        if(!strcmp(e->d_name,".") || !strcmp(e->d_name,".."))continue;
        char child[2048];if(snprintf(child,sizeof child,"%s/%s",path,e->d_name)>=(int)sizeof child || port_writable(child,depth+1)){result=-1;break;}
    }
    closedir(dir);return result;
}
int sc_replace_port_tree(const char *staged,const char *destination,char *previous,size_t cap) {
    /* Registered port data may have been copied by another UID. The native
       title must be able to write restored data; this never handles PFS saves. */
    char parent[2048];if(strlen(destination)>=sizeof parent)return -1;strcpy(parent,destination);
    char *slash=strrchr(parent,'/');if(!slash)return -1;*slash=0;
    if(directories(parent) || chmod(parent,0777))return -1;
    if(sc_replace_tree(staged,destination,previous,cap))return -1;
    return port_writable(destination,0);
}
