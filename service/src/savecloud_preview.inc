/* Read only selected archive members. No live save mount, extraction or writes. */
#include <minizip/unzip.h>
#define SC_SHOT_MAX (3u*1024u*1024u)
static unsigned char *sc_member(unzFile zip,unsigned limit,unsigned *size) {
    unz_file_info64 fi;
    if(unzGetCurrentFileInfo64(zip,&fi,NULL,0,NULL,0,NULL,0)!=UNZ_OK ||
       !fi.uncompressed_size || fi.uncompressed_size>limit || fi.compressed_size>limit+65536u ||
       (fi.flag&1) || unzOpenCurrentFile(zip)!=UNZ_OK)return NULL;
    unsigned n=(unsigned)fi.uncompressed_size,used=0;
    unsigned char *data=malloc(n);
    while(data && used<n) {
        int r=unzReadCurrentFile(zip,data+used,n-used);
        if(r<=0)break;
        used+=(unsigned)r;
    }
    if(unzCloseCurrentFile(zip)!=UNZ_OK||used!=n){free(data);return NULL;}
    *size=n;return data;
}
static void sc_clean_line(char *text) {
    for(;*text;text++)if((unsigned char)*text<32)*text=' ';
}
static int sc_picture_type(const unsigned char *data,unsigned len) {
    return len>12 && (!memcmp(data,"\x89PNG\r\n\x1a\n",8)||!memcmp(data,"\xff\xd8\xff",3));
}
static void sc_preview(int sock,const char *body) {
    char path[1600]={0},title[16]={0},folder[40],canonical[2048];
    struct sockaddr_in peer={0};socklen_t plen=sizeof peer;
    int index=json_get_int_default(body,"index",0);
    if(getpeername(sock,(struct sockaddr*)&peer,&plen)||peer.sin_family!=AF_INET||
       ntohl(peer.sin_addr.s_addr)!=0x7f000001u||index<0||index>=32||
       json_get_string(body,"path",path,sizeof path)||!path[0]||
       json_get_string(body,"title_id",title,sizeof title)||strlen(title)!=9||
       (strncmp(title,"PPSA",4)&&strncmp(title,"CUSA",4))||strspn(title+4,"0123456789")!=5||
       !sc_backup_path(path)||!realpath(path,canonical)||strcmp(canonical,path)){
        sc_restore_error(sock,"Arquivo indisponível");return;
    }
    snprintf(folder,sizeof folder,"/backups/%s/",title);
    if(!strstr(path,folder)){sc_restore_error(sock,"Arquivo inválido");return;}
    unzFile z=unzOpen64(path);
    if(!z){sc_restore_error(sock,"ZIP indisponível");return;}
    char descriptions[3][420]={{0}},label[100]="";
    int notes=0,shots=0;
    unsigned char *pic=NULL;unsigned length=0,offset=0;
    int rc=unzGoToFirstFile(z);
    for(int i=0;i<16000 && rc==UNZ_OK;i++,rc=unzGoToNextFile(z)){
        char name[1024]={0};unz_file_info64 fi;
        if(unzGetCurrentFileInfo64(z,&fi,name,sizeof name,NULL,0,NULL,0)!=UNZ_OK||
           fi.size_filename>=sizeof name||strncmp(name,title,9)||name[9]!='/'||
           strstr(name,"/save-backup/")||strstr(name,"/album/")||strstr(name,"/picturebook/")||
           strstr(name,"sce_bu_"))continue;
        const char *base=strrchr(name,'/')+1;
        if(notes<3&&!strcmp(base,"param.sfo")&&strstr(name,"/sce_sys/")){
            unsigned size=0;unsigned char *buf=sc_member(z,65536,&size);
            sfo_info_t v={0};
            if(buf&&!parse_sfo_mem(buf,size,&v)&&v.main_title[0]&&v.sub_title[0]){
                sc_clean_line(v.main_title);sc_clean_line(v.sub_title);
                snprintf(descriptions[notes],420,"%s\n%s",v.main_title,v.sub_title);
                int dupe=0;for(int k=0;k<notes;k++)if(!strcmp(descriptions[notes],descriptions[k]))dupe=1;
                if(!dupe)notes++;
            }
            free(buf);continue;
        }
        int caption=!strcmp(base,"caption.sav")&&strstr(name,"/slot_");
        if(!caption&&strcasecmp(base,"thumbnail.jpg")&&strcasecmp(base,"thumbnail.png")&&
           strcasecmp(base,"screenshot.jpg")&&strcasecmp(base,"screenshot.png")&&
           strcasecmp(base,"preview.jpg")&&strcasecmp(base,"preview.png")) continue;
        if(shots>=32||fi.uncompressed_size>SC_SHOT_MAX)continue;
        if(shots++!=index)continue;
        pic=sc_member(z,SC_SHOT_MAX,&length);
        if(!pic)continue;
        if(caption){
            while(offset+12<length && offset<4096 && !sc_picture_type(pic+offset,length-offset))offset++;
            const char *slot=strstr(name,"/slot_")+6;
            if(strspn(slot,"0123456789")==2)snprintf(label,sizeof label,"Imagem do save  ·  Slot %.2s",slot);
        }
        if(!sc_picture_type(pic+offset,length-offset)){free(pic);pic=NULL;length=offset=0;label[0]=0;}
        else if(!label[0])strcpy(label,"Imagem incluída no backup");
    }
    unzClose(z);
    /* Optional same-game gallery reference is handled separately. */
    char header[1800];
    int h=snprintf(header,sizeof header,"SC7\n%d\n%s\n%s%s%s%s%s",shots,label,descriptions[0],
        notes>1?"\n":"",descriptions[1],notes>2?"\n":"",descriptions[2]);
    unsigned char *reply=malloc((size_t)h+1+length-offset);
    if(!reply){free(pic);sc_restore_error(sock,"Memória insuficiente");return;}
    memcpy(reply,header,h+1);
    if(pic)memcpy(reply+h+1,pic+offset,length-offset);
    http_send(sock,"200 OK","application/octet-stream",(const char*)reply,h+1+(int)(length-offset));
    free(reply);free(pic);
}
