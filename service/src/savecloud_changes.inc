/* Compare actual game files, not ZIP headers, filesystem times, regenerated
 * native containers or the system's rolling second copy of each slot. */
#include <openssl/sha.h>
#include <minizip/unzip.h>
typedef struct { unsigned char bytes[SHA256_DIGEST_LENGTH]; } sc_content_id;
static int sc_id_cmp(const void *a,const void *b){return memcmp(a,b,sizeof(sc_content_id));}
static int sc_content_member(const char *title,const char *name){
    size_t n=strlen(title);
    if(strncmp(name,title,n)||name[n]!='/')return -1;
    const char *p=name+n+1;
    if(!*p||p[strlen(p)-1]=='/')return 0;
    if(!strncmp(p,"plain/",6))return 1;
    if(!strncmp(p,"portable/",9)){
        const char *slot=strchr(p+9,'/');
        if(!slot || !*++slot)return -1;
        const char *file=strchr(slot,'/');
        if(!file || !*++file)return -1;
        return strncmp(slot,"sdimg_sce_bu_",13) && strncmp(file,"sce_sys/",8) && strcasecmp(file,"chives.json");
    }
    if(!strcmp(p,"savecloud-manifest.json")||!strcmp(p,"savecloud-map.tsv")||!strcmp(p,"savecloud-identity.tsv"))return 0;
    const char *sep=strchr(p,'/');
    if(sep && sep-p==8 && strspn(p,"0123456789abcdefABCDEF")==8 &&
        (!strncmp(sep+1,"sdimg_",6)|| (strlen(sep)>4&&!strcmp(p+strlen(p)-4,".bin"))))return 0;
    return 1;
}
static int sc_content_digest(const char *title,const zip_file_t *files,int count,const char *archive,sc_content_id *id){
    unzFile zip=NULL;sc_content_id *parts=NULL;int used=0,ok=0;
    if(archive){
        unz_global_info64 info;
        zip=unzOpen64(archive);
        if(!zip||unzGetGlobalInfo64(zip,&info)!=UNZ_OK||!info.number_entry||info.number_entry>65534||unzGoToFirstFile(zip)!=UNZ_OK)goto end;
        count=(int)info.number_entry;
    }
    if(count<=0||count>65534||!(parts=calloc(count,sizeof(*parts))))goto end;
    /* Ghost of Yotei rewrites memory.dat at the title screen. Ignore only
       its payload when the same profile also has an actual progression slot.
       Its name stays in the digest, and the full file stays in every ZIP. */
    typedef struct {char uid[9];int slots,index;} sc_slot_group;
    sc_slot_group groups[64]={0};int ng=0;
    uint64_t total=0;
    for(int i=0;i<count;i++){
        char entry[1400]={0};const char *name;
        unz_file_info64 meta={0};
        if(zip){
            if((i&&unzGoToNextFile(zip)!=UNZ_OK)||unzGetCurrentFileInfo64(zip,&meta,entry,sizeof entry,NULL,0,NULL,0)!=UNZ_OK ||
               meta.size_filename>=sizeof entry||strlen(entry)!=meta.size_filename)goto end;
            name=entry;
        }else name=files[i].name;
        int include=sc_content_member(title,name);
        if(include<0)goto end;
        if(!include)continue;
        if(!strcmp(title,"PPSA26344")&&!strncmp(name+10,"portable/",9)){
            const char *uid=name+19;
            if(strspn(uid,"0123456789abcdefABCDEF")==8&&uid[8]=='/'){
                const char *slot=uid+9;
                const int memory=!strcmp(slot,"sdimg_sce_sdmemory/memory.dat");
                const char *number=!strncmp(slot,"sdimg_suckerpunchAuto",sizeof("sdimg_suckerpunchAuto")-1)?
                    slot+sizeof("sdimg_suckerpunchAuto")-1:
                    !strncmp(slot,"sdimg_suckerpunchUser",sizeof("sdimg_suckerpunchUser")-1)?slot+sizeof("sdimg_suckerpunchUser")-1:NULL;
                if(memory||(number&&*number>='0'&&*number<='9'&&!strcmp(number+strspn(number,"0123456789"),"/dis.dat"))){
                    int g=0;while(g<ng&&strncmp(uid,groups[g].uid,8))g++;
                    if(g==64)goto end;
                    if(g==ng){memcpy(groups[g].uid,uid,8);ng++;}
                    if(memory)groups[g].index=used+1;
                    else groups[g].slots++;
                }
            }
        }
        SHA256_CTX h;
        if(!SHA256_Init(&h)||!SHA256_Update(&h,name,strlen(name)+1))goto end;
        int fd=-1;struct stat st;uint64_t expected=0;
        if(zip){
            if(meta.flag&1||unzOpenCurrentFile(zip)!=UNZ_OK)goto end;
            expected=meta.uncompressed_size;
        }else{
            fd=open(files[i].path,O_RDONLY|O_NOFOLLOW);
            if(fd<0)goto end;
            if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<0){close(fd);goto end;}
            expected=(uint64_t)st.st_size;
        }
        char buf[65536];uint64_t bytes=0;int failed=0;
        for(;;){
            int n=zip?unzReadCurrentFile(zip,buf,sizeof buf):(int)read(fd,buf,sizeof buf);
            if(n<0 && !zip && errno==EINTR)continue;
            if(!n)break;
            if(n<0||(bytes+=(unsigned)n)>expected||(total+=(unsigned)n)>UINT64_C(4294967296)||!SHA256_Update(&h,buf,n)){failed=1;break;}
        }
        if(zip){if(unzCloseCurrentFile(zip)!=UNZ_OK)failed=1;}else close(fd);
        if(failed||bytes!=expected||!SHA256_Final(parts[used++].bytes,&h))goto end;
    }
    if(used){
        for(int g=0;g<ng;g++)if(groups[g].slots&&groups[g].index){
            char marker[80];snprintf(marker,sizeof marker,"PPSA26344/%s/auxiliary-memory",groups[g].uid);
            if(!SHA256((const unsigned char*)marker,strlen(marker),parts[groups[g].index-1].bytes))goto end;
        }
        qsort(parts,used,sizeof *parts,sc_id_cmp);
        ok=SHA256((unsigned char*)parts,used*sizeof *parts,id->bytes)!=NULL;
    }
end:
    free(parts);if(zip)unzClose(zip);return ok;
}
static void sc_latest_content_file(const char *dir,const char *title,char *latest,char *path,size_t cap){
    DIR *d=opendir(dir);if(!d)return;
    struct dirent *f;
    while((f=readdir(d))){
        const char *n=f->d_name;size_t l=strlen(n);
        if(l<36||l>=256||!backup_name_has_stamp(n)||strncmp(n+16,title,9)||n[25]!='_'||
           (strcmp(n+l-12,"_all_enc.zip")&&!sc_backup_is_recovery_point(n))||strcmp(n,latest)<=0)continue;
        char candidate[MAX_PATH_LEN];struct stat st;
        if(snprintf(candidate,sizeof candidate,"%s/%s",dir,n)>=(int)sizeof candidate||lstat(candidate,&st)||!S_ISREG(st.st_mode))continue;
        strcpy(latest,n);snprintf(path,cap,"%s",candidate);
    }
    closedir(d);
}
#ifndef SC_DIGEST_DIR
#define SC_DIGEST_DIR "/data/savecloud/content"
#endif
typedef struct {sc_content_id digest;char name[256],drive[256];uint64_t size;} sc_remote_stamp;
static void sc_note_uploaded(const char *title,const char *name,const char *result,const char *zip,const sc_content_id *digest){
    if(strncmp(result,"drive:",6)||strlen(title)!=9||strchr(title,'/')||strlen(name)>=256||
       strlen(name)<36||strcmp(name+strlen(name)-12,"_all_enc.zip"))return;
    struct stat st;if(stat(zip,&st)||st.st_size<=0)return;
    sc_remote_stamp r={0};
    if(digest)r.digest=*digest;
    else if(!sc_content_digest(title,NULL,0,zip,&r.digest))return;
    r.size=st.st_size;strcpy(r.name,name);snprintf(r.drive,sizeof r.drive,"%s",result+6);
    char dst[128],tmp[160];mkdir(SC_DIGEST_DIR,0700);
    snprintf(dst,sizeof dst,"%s/%s",SC_DIGEST_DIR,title);
    sc_remote_stamp prior;int fd=open(dst,O_RDONLY|O_NOFOLLOW);
    if(fd>=0){int older=read(fd,&prior,sizeof prior)==sizeof prior&&strncmp(prior.name,name,15)>0;close(fd);if(older)return;}
    snprintf(tmp,sizeof tmp,"%s-XXXXXX",dst);fd=mkstemp(tmp);if(fd<0)return;
    int ok=write(fd,&r,sizeof r)==sizeof r&&!fsync(fd);close(fd);
    if(!ok||rename(tmp,dst))unlink(tmp);
}
static int sc_unchanged(const cloud_config_t *cfg,const char *title,const sc_content_id *now){
    char latest[256]={0},path[MAX_PATH_LEN]={0},dir[MAX_PATH_LEN];sc_content_id prev;
    if(cfg->targets.local.enabled){
        cloud_backup_file_dir(cfg->targets.local.path,title,"all",dir,sizeof dir);
        sc_latest_content_file(dir,title,latest,path,sizeof path);
    }
    if(sc_disk_connected(cfg)){
        cloud_backup_file_dir(cfg->targets.usb.path,title,"all",dir,sizeof dir);
        sc_latest_content_file(dir,title,latest,path,sizeof path);
    }
    if(cfg->targets.drive_enabled){
        sc_latest_content_file(SC_OUTBOX,title,latest,path,sizeof path);
        char stamp[128];snprintf(stamp,sizeof stamp,"%s/%s",SC_DIGEST_DIR,title);
        sc_remote_stamp r;int fd=open(stamp,O_RDONLY|O_NOFOLLOW);
        if(fd>=0){
            int valid=read(fd,&r,sizeof r)==sizeof r && !r.name[255]&&!r.drive[255];close(fd);
            if(valid&&strcmp(r.name,latest)>0&&!sc_id_cmp(now,&r.digest)&&sc_drive_has_archive(r.drive,r.name,r.size))return 1;
        }
    }
    return path[0]&&sc_content_digest(title,NULL,0,path,&prev)&&!sc_id_cmp(now,&prev);
}
