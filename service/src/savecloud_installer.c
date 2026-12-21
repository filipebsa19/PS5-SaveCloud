/* PS5 SaveCloud - native-app installer. Saves are never touched.
 * Copyright (C) 2026 PS5 SaveCloud contributors
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <minizip/unzip.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include "savecloud_bootstrap.h"
#ifndef INSTALL_DATA
#define INSTALL_DATA "/data"
#endif
#ifndef SC_INSTALL_HOST
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#endif
#ifndef INSTALL_BASE
#define INSTALL_BASE "/data/homebrew"
#endif
#define TITLE "PPSA99370"
extern const unsigned char sc_app_archive_start[],sc_app_archive_end[];
#ifndef SC_INSTALL_HOST
typedef struct {char reserved[45];char message[3075];} sc_notification;
int sceKernelSendNotificationRequest(int,sc_notification*,size_t,int);
int sceNetInit(void);
int sceNetPoolCreate(const char*,int,int);
int sceNetPoolDestroy(int);
#else
int sc_installer_test_request(int,const char*,const char*,const char*,char*,size_t);
#endif
static void report(const char *message) {
    printf("PS5 SaveCloud: %s\n",message);
#ifndef SC_INSTALL_HOST
    sc_notification n={0};snprintf(n.message,sizeof n.message,"PS5 SaveCloud: %s",message);
    sceKernelSendNotificationRequest(0,&n,sizeof n,0);
#endif
}
static int directory(const char *path) {
    struct stat s;
    if (!lstat(path,&s)) return S_ISDIR(s.st_mode) ? 0 : -1;
    return mkdir(path,0755);
}
static int parents(const char *path) {
    char copy[1600];if(strlen(path)>=sizeof copy)return -1;strcpy(copy,path);
    for(char *p=copy+1;*p;p++)if(*p=='/'){
        *p=0;if(directory(copy))return -1;*p='/';
    }
    return 0;
}
static int safe_name(const char *name) {
    if(strncmp(name,TITLE "/",10) || strlen(name)>1000 || strstr(name,"..") || strchr(name,'\\') || strchr(name,':'))return 0;
    for(const unsigned char *p=(const unsigned char*)name;*p;p++)if(*p<32)return 0;
    return 1;
}
static int unpack(const char *archive,const char *stage) {
    unzFile zip=unzOpen64(archive);if(!zip)return -1;
    int status=unzGoToFirstFile(zip),okay=0;unsigned count=0;uint64_t bytes=0;
    while(status==UNZ_OK) {
        unz_file_info64 info;char name[1024],path[1600];memset(name,0,sizeof name);
        if(unzGetCurrentFileInfo64(zip,&info,name,sizeof name,NULL,0,NULL,0)!=UNZ_OK || info.size_filename>=sizeof name || !safe_name(name))goto done;
        unsigned mode=(unsigned)(info.external_fa>>16)&0170000;
        if(mode && mode!=0100000 && mode!=0040000)goto done;
        if(++count>10000 || info.uncompressed_size>UINT64_C(1073741824) || bytes>UINT64_C(1073741824)-info.uncompressed_size)goto done;
        bytes+=info.uncompressed_size;
        if(snprintf(path,sizeof path,"%s/%s",stage,name)>=(int)sizeof path || parents(path))goto done;
        if(name[strlen(name)-1]=='/') {
            if(directory(path))goto done;
        } else {
            size_t name_length=strlen(name);
            mode_t permissions=(!strcmp(name,TITLE "/eboot.bin") || (name_length>4 && !strcmp(name+name_length-4,".prx"))) ? 0755 : 0644;
            int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,permissions);if(fd<0)goto done;
            if(unzOpenCurrentFile(zip)!=UNZ_OK){close(fd);goto done;}
            unsigned char data[65536];uint64_t copied=0;int n;
            while((n=unzReadCurrentFile(zip,data,sizeof data))>0){
                size_t offset=0;
                while(offset<(size_t)n){ssize_t written=write(fd,data+offset,(size_t)n-offset);if(written<0 && errno==EINTR)continue;if(written<=0){n=-1;break;}offset+=(size_t)written;}
                if(n<0)break;copied+=(unsigned)n;
            }
            int synced=fsync(fd),closed=close(fd),crc=unzCloseCurrentFile(zip);
            if(n<0 || synced || closed || crc!=UNZ_OK || copied!=info.uncompressed_size)goto done;
        }
        status=unzGoToNextFile(zip);
    }
    okay=status==UNZ_END_OF_LIST_OF_FILE && count>0;
done:
    unzClose(zip);return okay ? 0 : -1;
}
#ifndef SC_INSTALL_HOST
static int runtime_request(int port,const char *method,const char *path,const char *body,char *out,size_t cap) {
    int fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)return -1;
    struct timeval timeout={10,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_port=htons((uint16_t)port);address.sin_addr.s_addr=htonl(0x7f000001);
    if(connect(fd,(struct sockaddr*)&address,sizeof address)){close(fd);return -1;}
    char header[1024];int n=snprintf(header,sizeof header,"%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n",method,path,body?strlen(body):0);
    const char *parts[]={header,body?body:""};size_t sizes[]={(size_t)n,body?strlen(body):0};
    for(int part=0;part<2;part++)for(size_t at=0;at<sizes[part];){ssize_t sent=send(fd,parts[part]+at,sizes[part]-at,0);if(sent<0 && errno==EINTR)continue;if(sent<=0){close(fd);return -1;}at+=(size_t)sent;}
    char response[32768];size_t used=0;ssize_t count;
    while(used+1<sizeof response && (count=recv(fd,response+used,sizeof response-used-1,0))>0)used+=(size_t)count;
    close(fd);response[used]=0;int status=0;if(sscanf(response,"HTTP/%*s %d",&status)!=1)return -1;
    char *content=strstr(response,"\r\n\r\n");if(!content || strlen(content+4)>=cap)return -1;
    strcpy(out,content+4);return status;
}
#endif
static int install(sc_runtime_request request) {
    char destination[1600],stage[1600],archive[1600],app[1600];struct stat s;
    snprintf(destination,sizeof destination,"%s/" TITLE,INSTALL_BASE);
    if(!lstat(destination,&s)){report("O aplicativo ja esta instalado. Abra PS5 SaveCloud no menu.");return 1;}
#ifdef SC_EXTERNAL_PACKAGE
    snprintf(archive,sizeof archive,"%s/PS5-SaveCloud-App.zip",INSTALL_DATA);
    if(lstat(archive,&s) || !S_ISREG(s.st_mode) || s.st_size<1 || s.st_size>536870912) {
        report("Pacote ausente ou invalido. Copie PS5-SaveCloud-App.zip para /data/ antes de instalar.");
        return 3;
    }
#endif
    char config[16384], preview[16500];
    if(request(7070,"GET","/api/autoloader/config",NULL,config,sizeof config)!=200 ||
       sc_autoload_add(config,preview,sizeof preview)) {
        report("Abra o Prospero Manager e verifique o autoloader na porta 7070 antes de instalar.");
        return 6;
    }
    snprintf(stage,sizeof stage,"%s/.savecloud-install-XXXXXX",INSTALL_BASE);
    if(parents(destination) || directory(INSTALL_BASE) || !mkdtemp(stage)){report("Nao foi possivel preparar a instalacao. Saves preservados.");return 2;}
#ifdef SC_EXTERNAL_PACKAGE
    int okay=1;
#else
    snprintf(archive,sizeof archive,"%s/app.zip",stage);
    FILE *file=fopen(archive,"wb");if(!file){report("Falha ao preparar pacote.");return 3;}
    size_t size=(size_t)(sc_app_archive_end-sc_app_archive_start);
    int okay=fwrite(sc_app_archive_start,1,size,file)==size;
    if(fflush(file) || fsync(fileno(file)))okay=0;
    if(fclose(file))okay=0;
#endif
    if(!okay || unpack(archive,stage)){report("Falha na verificacao do pacote. Instalacao interrompida; saves preservados.");return 4;}
    snprintf(app,sizeof app,"%s/" TITLE,stage);
    char required[1800];
    snprintf(required,sizeof required,"%s/strings/payloads/ps5-savecloud.elf",app);
    if(stat(required,&s) || !S_ISREG(s.st_mode) || s.st_size<4 || s.st_size>33554432) {
        report("Servico ausente ou invalido no pacote.");return 5;
    }
    snprintf(required,sizeof required,"%s/eboot.bin",app);
    if(stat(required,&s) || !S_ISREG(s.st_mode) || !s.st_size || rename(app,destination)) {report("Nao foi possivel concluir a instalacao. Saves preservados.");return 5;}
#ifndef SC_EXTERNAL_PACKAGE
    unlink(archive);
#endif
    rmdir(stage);
    char error[512]={0};
    int boot=sc_bootstrap_install(INSTALL_DATA,destination,request,error,sizeof error);
    if(boot){report(error);report("A interface foi instalada; a configuracao do servico precisa ser concluida.");return 7;}
    report("Interface e servico instalados. Mantenha o Prospero Manager ativo. O SaveCloud pode ficar fechado.");
    return 0;
}

int main(void) {
#ifdef SC_INSTALL_HOST
    return install(sc_installer_test_request);
#else
    int net=sceNetInit();
    int pool=net==0 ? sceNetPoolCreate("savecloud_installer",128*1024,0) : -1;
    if(pool<0){report("Falha ao iniciar a rede. Instalacao cancelada.");return 6;}
    int result=install(runtime_request);
    sceNetPoolDestroy(pool);
    return result;
#endif
}
