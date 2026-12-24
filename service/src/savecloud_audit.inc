/* Watcher owns the reader. UI requests only read completed results. */
#include <minizip/unzip.h>
#define SC_AUDIT_DAY 86400
typedef struct {char path[450];off_t size;time_t modified,checked;ino_t inode;int ok;} sc_audit_record;
static sc_audit_record *sc_checks;
static int sc_check_count;
static pthread_mutex_t sc_checks_lock=PTHREAD_MUTEX_INITIALIZER;
static struct {unzFile zip;sc_audit_record record;uint64_t remaining,bytes,left;int opened,map,data;} sc_reader;
static int sc_same_file(const sc_audit_record *r,const struct stat *s){
    return S_ISREG(s->st_mode)&&r->size==s->st_size&&r->modified==s->st_mtime&&r->inode==s->st_ino;
}
static const char *sc_integrity(const char *path,const struct stat *s){
    const char *status="pending";time_t now=time(NULL);
    pthread_mutex_lock(&sc_checks_lock);
    for(int i=0;i<sc_check_count;i++){
        sc_audit_record *r=&sc_checks[i];
        if(!strcmp(path,r->path)&&sc_same_file(r,s)&&now>=r->checked&&now-r->checked<SC_AUDIT_DAY){
            status=r->ok?"ok":"failed";break;
        }
    }
    pthread_mutex_unlock(&sc_checks_lock);return status;
}
static void sc_audit_end(int result){
    if(sc_reader.zip)unzClose(sc_reader.zip);
    struct stat s;sc_audit_record r=sc_reader.record;
    if(result>=0&&!lstat(r.path,&s)&&sc_same_file(&r,&s)){
        r.checked=time(NULL);r.ok=result;
        pthread_mutex_lock(&sc_checks_lock);
        if(!sc_checks)sc_checks=calloc(4000,sizeof *sc_checks);
        if(sc_checks){
            int i=0;while(i<sc_check_count&&strcmp(sc_checks[i].path,r.path))i++;
            if(i==sc_check_count&&i<4000)sc_check_count++;
            if(i<4000)sc_checks[i]=r;
        }
        pthread_mutex_unlock(&sc_checks_lock);
    }
    memset(&sc_reader,0,sizeof sc_reader);
}
static void sc_audit_open(const char *path,const struct stat *s){
    sc_audit_record *r=&sc_reader.record;
    if(strlen(path)>=sizeof r->path)return;
    strcpy(r->path,path);r->size=s->st_size;r->modified=s->st_mtime;r->inode=s->st_ino;
    unz_global_info64 info;
    sc_reader.zip=unzOpen64(path);
    if(!sc_reader.zip||unzGetGlobalInfo64(sc_reader.zip,&info)!=UNZ_OK||!info.number_entry||
       info.number_entry>65534||unzGoToFirstFile(sc_reader.zip)!=UNZ_OK){sc_audit_end(0);return;}
    sc_reader.remaining=info.number_entry;
}
static void sc_audit_step(void){
    char buf[65536];
    for(int i=0;sc_reader.zip&&i<256;i++){
        if(!sc_reader.opened){
            unz_file_info64 info;char name[1024]={0};
            if(unzGetCurrentFileInfo64(sc_reader.zip,&info,name,sizeof name,NULL,0,NULL,0)!=UNZ_OK||
               info.size_filename>=sizeof name||strlen(name)!=info.size_filename||!sc_relative_path(name)||
               (info.flag&1)||((info.external_fa>>16)&0170000)==0120000||
               info.uncompressed_size>UINT64_C(2147483648)||sc_reader.bytes>UINT64_C(4294967296)-info.uncompressed_size||
               unzOpenCurrentFile(sc_reader.zip)!=UNZ_OK){sc_audit_end(0);return;}
            sc_reader.opened=1;sc_reader.left=info.uncompressed_size;sc_reader.bytes+=info.uncompressed_size;
            if(strlen(name)>10&&name[9]=='/'&&info.uncompressed_size){
                if(!strcmp(name+10,"savecloud-map.tsv"))sc_reader.map=1;
                if(!strncmp(name+10,"portable/",9)||!strncmp(name+10,"plain/",6))sc_reader.data=1;
            }
        }
        int n=unzReadCurrentFile(sc_reader.zip,buf,sizeof buf);
        if(n<0||(uint64_t)n>sc_reader.left){sc_audit_end(0);return;}
        if(n){sc_reader.left-=n;continue;}
        if(unzCloseCurrentFile(sc_reader.zip)!=UNZ_OK||sc_reader.left){sc_audit_end(0);return;}
        sc_reader.opened=0;
        if(!--sc_reader.remaining){sc_audit_end(sc_reader.map&&sc_reader.data);return;}
        if(unzGoToNextFile(sc_reader.zip)!=UNZ_OK){sc_audit_end(0);return;}
    }
}
static int sc_audit_find(const char *root){
    DIR *d=opendir(root);if(!d)return 0;
    struct dirent *e;int found=0;
    while(!found&&(e=readdir(d))){
        if(strlen(e->d_name)!=9||strspn(e->d_name,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=9)continue;
        char folder[450];struct stat s;
        if(snprintf(folder,sizeof folder,"%s/%s",root,e->d_name)>=(int)sizeof folder-5||
           lstat(folder,&s)||!S_ISDIR(s.st_mode))continue;
        strcat(folder,"/all");if(lstat(folder,&s)||!S_ISDIR(s.st_mode))continue;
        DIR *f=opendir(folder);if(!f)continue;struct dirent *a;
        while((a=readdir(f))){
            const char *n=a->d_name;size_t len=strlen(n);char path[450];
            if(len<30||!backup_name_has_stamp(n)||strncmp(n+16,e->d_name,9)||strcmp(n+len-4,".zip")||
               snprintf(path,sizeof path,"%s/%s",folder,n)>=(int)sizeof path||
               lstat(path,&s)||!S_ISREG(s.st_mode)||strcmp(sc_integrity(path,&s),"pending"))continue;
            sc_audit_open(path,&s);found=1;break;
        }
        closedir(f);
    }
    closedir(d);return found;
}
static void sc_audit_idle(cloud_config_t *cfg){
    static time_t next;time_t now=time(NULL);
    if(!sc_reader.zip){
        if(now<next&&next-now<=300)return;
        sc_resolve_external(cfg);
        if(!sc_audit_find(BACKUP_DEFAULT_LOCAL_DIR)&&!(sc_disk_connected(cfg)&&sc_audit_find(cfg->targets.usb.path))){
            next=now+300;return;
        }
    }
    sc_audit_step();
}
