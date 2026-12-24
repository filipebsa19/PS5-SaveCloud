/* LAN frontend. The legacy API remains loopback-only. */
#include <openssl/ssl.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include "qrcodegen.inc"
#ifndef SC_MOBILE_BASE
#define SC_MOBILE_BASE "/data/savecloud"
#endif
#define MC_FILE SC_MOBILE_BASE "/mobile-v1.dat"
#define MC_PEM SC_MOBILE_BASE "/mobile-local.pem"
typedef struct {unsigned magic,mode,rights;char user[41];unsigned char salt[16],hash[32];} mc_config;
static mc_config mc;
static pthread_mutex_t mc_lock=PTHREAD_MUTEX_INITIALIZER;
static int mc_loaded,mc_failed;
static uint64_t mc_until,mc_blocked;
static char mc_pin[10];
static struct {char key[49];uint64_t until;} mc_sessions[8];
static unsigned mc_next;
static SSL_CTX *mc_tls;
static char mc_fingerprint[65];
static void mc_hex(char *s,const unsigned char *buf,size_t n){
    for(size_t i=0;i<n;i++)snprintf(s+i*2,3,"%02x",buf[i]);
}
static void mc_load(void){
    if(mc_loaded)return;
    mc_loaded=1;
    int f=open(MC_FILE,O_RDONLY|O_NOFOLLOW);
    if(f<0)return;
    mc_config c={0};
    if(read(f,&c,sizeof c)==sizeof c && c.magic==0x53433130 && c.mode<=2 && c.rights<=2 && !c.user[40])mc=c;
    close(f);
}
static int mc_store(mc_config c){
    c.magic=0x53433130;
    int f=open(MC_FILE ".tmp",O_CREAT|O_WRONLY|O_TRUNC|O_NOFOLLOW,0600);
    if(f<0)return 0;
    int ok=write(f,&c,sizeof c)==sizeof c && !fsync(f);
    close(f);
    if(!ok||rename(MC_FILE ".tmp",MC_FILE))return 0;
    mc=c;mc_pin[0]=0;mc_until=0;memset(mc_sessions,0,sizeof mc_sessions);return 1;
}
static int mc_network(char ip[32]){
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0)return 0;
    struct sockaddr_in dst={0},src={0};socklen_t n=sizeof src;
    dst.sin_family=AF_INET;dst.sin_port=htons(9);dst.sin_addr.s_addr=htonl(0xc0000201);
    int ok=!connect(fd,(struct sockaddr*)&dst,sizeof dst)&&!getsockname(fd,(struct sockaddr*)&src,&n)
        && inet_ntop(AF_INET,&src.sin_addr,ip,32);
    close(fd);return ok;
}
static int mc_init_tls(const char *ip){
    if(mc_tls)return 1;
    SSL_CTX *ctx=SSL_CTX_new(TLS_server_method());
    if(!ctx)return 0;
    SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION);
    EVP_PKEY *k=NULL;X509 *x=NULL;int ok=0;
    FILE *fp=fopen(MC_PEM,"rb");
    if(fp){
        k=PEM_read_PrivateKey(fp,NULL,NULL,NULL);x=PEM_read_X509(fp,NULL,NULL,NULL);fclose(fp);
        if(!k||!x)goto end;
    }else{
        k=EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1");x=X509_new();
        if(!k||!x||!X509_set_version(x,2)||!ASN1_INTEGER_set(X509_get_serialNumber(x),1)||
           !X509_gmtime_adj(X509_getm_notBefore(x),-86400)||!X509_gmtime_adj(X509_getm_notAfter(x),31536000L)||
           !X509_set_pubkey(x,k))goto end;
        X509_NAME *name=X509_get_subject_name(x);
        if(!X509_NAME_add_entry_by_txt(name,"CN",MBSTRING_ASC,(unsigned char*)"PS5 SaveCloud",-1,-1,0)||!X509_set_issuer_name(x,name))goto end;
        char san[64];snprintf(san,sizeof san,"IP:%s",ip);
        X509_EXTENSION *ext=X509V3_EXT_conf_nid(NULL,NULL,NID_subject_alt_name,san);
        if(!ext)goto end;
        int added=X509_add_ext(x,ext,-1);X509_EXTENSION_free(ext);
        if(!added||!X509_sign(x,k,EVP_sha256()))goto end;
        int fd=open(MC_PEM ".tmp",O_CREAT|O_WRONLY|O_TRUNC|O_NOFOLLOW,0600);
        if(fd<0)goto end;
        fp=fdopen(fd,"wb");if(!fp){close(fd);goto end;}
        int saved=PEM_write_PrivateKey(fp,k,NULL,NULL,0,NULL,NULL)&&PEM_write_X509(fp,x);
        if(fclose(fp)||!saved||rename(MC_PEM ".tmp",MC_PEM))goto end;
    }
    unsigned char digest[32];unsigned n=0;
    if(SSL_CTX_use_certificate(ctx,x)!=1||SSL_CTX_use_PrivateKey(ctx,k)!=1||!SSL_CTX_check_private_key(ctx)||
       !X509_digest(x,EVP_sha256(),digest,&n)||n!=32)goto end;
    mc_hex(mc_fingerprint,digest,32);mc_tls=ctx;ok=1;
end:
    EVP_PKEY_free(k);X509_free(x);if(!ok)SSL_CTX_free(ctx);return ok;
}
/* The PS5 controller alone can switch modes or grant deletion. */
static void mc_control(int sock,const char *action){
    char ip[32]={0},url[128],reply[4096],bits[2048]={0};
    if(!mc_network(ip)){http_json(sock,"{\"error\":\"Confira a rede do PS5.\"}");return;}
    pthread_mutex_lock(&mc_lock);mc_load();
    mc_config c=mc;int save=0,ok=1;
    if(!strcmp(action,"off")){c.mode=0;save=1;}
    if(!strcmp(action,"open")){c.mode=1;c.rights=1;save=1;}
    if(!strcmp(action,"rights")){c.rights=c.rights==2?1:2;save=1;}
    if(!strcmp(action,"private")||!strcmp(action,"setup")){
        c.mode=2;save=1;
        if(mc.mode!=2)c.rights=1;
    }
    if(c.mode==2 && !mc_init_tls(ip))ok=0;
    if(save&&ok)ok=mc_store(c);
    if(ok&&(!strcmp(action,"setup")||(!strcmp(action,"private")&&!mc.user[0]))){
        unsigned r;arc4random_buf(&r,sizeof r);
        snprintf(mc_pin,sizeof mc_pin,"%08u",r%100000000);mc_until=mono_ms()+300000;
        mc_failed=0;mc_blocked=0;
    }
    snprintf(url,sizeof url,"%s://%s:%d/",mc.mode==2?"https":"http",ip,PORT);
    uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(4)],qr[sizeof tmp];
    if(mc.mode&&qrcodegen_encodeText(url,tmp,qr,qrcodegen_Ecc_MEDIUM,4,4,qrcodegen_Mask_AUTO,true)){
        for(int y=0;y<33;y++)for(int i=0;i<33;i++)bits[33*y+i]=qrcodegen_getModule(qr,i,y)?'1':'0';
    }
    snprintf(reply,sizeof reply,"{\"mode\":\"%u\",\"rights\":\"%u\",\"url\":\"%s\",\"qr\":\"%s\",\"pin\":\"%s\",\"account\":\"%s\",\"fingerprint\":\"%s\"}",mc.mode,mc.rights,url,bits,mc_until>mono_ms()?mc_pin:"",mc.user,mc_fingerprint);
    pthread_mutex_unlock(&mc_lock);
    http_json(sock,ok?reply:"{\"error\":\"Não foi possível gravar as configurações ou preparar o certificado local.\"}");
}
static int mc_send(int fd,SSL *tls,const void *data,int len){
    const char *p=data;
    while(len>0){int n=tls?SSL_write(tls,p,len):send(fd,p,len,0);if(n<=0)return 0;p+=n;len-=n;}return 1;
}
static void mc_reply(int fd,SSL *tls,const char *data,int html){
    char h[768];int n=snprintf(h,sizeof h,"HTTP/1.1 200 OK\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\nX-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self' blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\nConnection: close\r\n\r\n",html?"text/html":"application/json",strlen(data));
    if(mc_send(fd,tls,h,n))mc_send(fd,tls,data,(int)strlen(data));
}
static int mc_allowed(const char *m,const char *p,int rights){
    if(!strcmp(m,"GET")){
        static const char *list[]={"/api/savecloud/backups","/api/savecloud/drive/status","/api/savecloud/settings","/api/savecloud/drive/backups","/api/savecloud/sources","/api/cloud/status","/api/users",NULL};
        for(int i=0;list[i];i++)if(!strcmp(p,list[i]))return 1;
        if(!strncmp(p,"/api/savecloud/drive/backups?page_token=",40))return 1;
        const char *base="/api/cloud/upload_title?id=";
        if(!strncmp(p,base,strlen(base))){
            const char *id=p+strlen(base);
            return strlen(id)==18 && strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZ")==4 && strspn(id+4,"0123456789")==5 && !strcmp(id+9,"&mode=enc");
        }
    }
    if(strcmp(m,"POST"))return 0;
    if(!strcmp(p,"/api/savecloud/preview"))return 1;
    if(rights>=1&&(!strcmp(p,"/api/savecloud/restore/prepare")||!strcmp(p,"/api/savecloud/restore/validate_native")||!strcmp(p,"/api/savecloud/restore/commit")))return 1;
    return rights==2&&!strcmp(p,"/api/savecloud/trash");
}
static void mc_bridge(int fd,SSL *tls,const char *method,const char *url,const char *body,int len){
    struct sockaddr_in dst={0};dst.sin_family=AF_INET;dst.sin_addr.s_addr=htonl(INADDR_LOOPBACK);dst.sin_port=htons(PORT);
    int s=socket(AF_INET,SOCK_STREAM,0);if(s<0)return;
    struct timeval tv={600,0};setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    if(!connect(s,(struct sockaddr*)&dst,sizeof dst)){
        char h[4096],buf[16384];int n=snprintf(h,sizeof h,"%s %s HTTP/1.0\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n",method,url,len);
        if(mc_send(s,NULL,h,n)&&mc_send(s,NULL,body,len)){
            while((n=recv(s,buf,sizeof buf,0))>0)if(!mc_send(fd,tls,buf,n))break;
        }
    }
    close(s);
}
static int mc_auth(const char *body,int setup,char *out,size_t size){
    char user[64]={0},pw[264]={0},code[32]={0};
    unsigned char hash[32]={0};uint64_t now=mono_ms();
    if(now<mc_blocked)return 0;
    mc_config c=mc;
    int valid=!json_get_string(body,"user",user,sizeof user)&&!json_get_string(body,"pw",pw,sizeof pw)
        &&strlen(user)>=1&&strlen(user)<=40&&strspn(user,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==strlen(user)
        &&strlen(pw)>=20&&strlen(pw)<=256&&strlen(pw)%2==0&&strspn(pw,"0123456789abcdef")==strlen(pw);
    if(setup){
        valid=valid&&mc_until>now&&mc_pin[0]&&!json_get_string(body,"code",code,sizeof code)&&!strcmp(code,mc_pin);
        if(valid){arc4random_buf(c.salt,sizeof c.salt);strcpy(c.user,user);}
    }
    valid=valid&&PKCS5_PBKDF2_HMAC(pw,(int)strlen(pw),c.salt,sizeof c.salt,600000,EVP_sha256(),32,hash)==1;
    OPENSSL_cleanse(pw,sizeof pw);
    if(valid&&setup){memcpy(c.hash,hash,32);valid=mc_store(c);}
    if(!valid||strcmp(user,mc.user)||CRYPTO_memcmp(hash,mc.hash,32)){
        if(++mc_failed>=5){mc_blocked=mono_ms()+60000;mc_failed=0;}return 0;
    }
    mc_failed=0;
    unsigned char r[24];arc4random_buf(r,sizeof r);unsigned i=mc_next++%8;
    mc_hex(mc_sessions[i].key,r,sizeof r);mc_sessions[i].until=mono_ms()+3600000;
    snprintf(out,size,"{\"key\":\"%s\",\"rights\":%u}",mc_sessions[i].key,mc.rights);
    return 1;
}
static void mc_web(int fd,SSL *tls){
    char req[16384]={0},method[8]={0},url[2048]={0},key[64]={0},response[512]={0};
    int used=0,len=0;char *end=NULL;
    while(used<(int)sizeof(req)-1){
        int n=tls?SSL_read(tls,req+used,sizeof(req)-1-used):recv(fd,req+used,sizeof(req)-1-used,0);
        if(n<=0||memchr(req+used,0,n))return;
        used+=n;req[used]=0;
        if(!end&&(end=strstr(req,"\r\n\r\n"))){
            *end=0;end+=4;char *cl=strcasestr(req,"\r\nContent-Length:");
            if(cl)len=atoi(cl+17);
            if(len<0||len>8192||strcasestr(req,"\r\nTransfer-Encoding:"))return;
        }
        if(end&&used>=(int)(end-req)+len)break;
    }
    if(!end||used!=(int)(end-req)+len||sscanf(req,"%7s %2047s",method,url)!=2||strpbrk(url,"\r\n"))return;
    if(!strcmp(url,"/")&&!strcmp(method,"GET")){mc_reply(fd,tls,(const char*)savecloud_phone_html,1);return;}
    char *kh=strcasestr(req,"\r\nX-SaveCloud:");if(kh)sscanf(kh+14,"%63s",key);
    pthread_mutex_lock(&mc_lock);
    int mode=mc.mode,rights=mc.rights,allowed=0;
    if(mode==2&&!tls)mode=0;
    if(!strcmp(url,"/session")){
        snprintf(response,sizeof response,"{\"mode\":%d,\"rights\":%d,\"setup\":%s}",mode,rights,mc_until>mono_ms()?"true":"false");
    }else if(mode==2&&tls&&!strcmp(method,"POST")&&!strcmp(key,"login")&&(!strcmp(url,"/login")||!strcmp(url,"/setup"))){
        if(!mc_auth(end,!strcmp(url,"/setup"),response,sizeof response))strcpy(response,"{\"error\":\"Confira os dados ou aguarde um minuto após cinco tentativas.\"}");
    }else{
        if(mode==1&&!strcmp(key,"open"))allowed=1;
        if(mode==2&&strlen(key)==48)for(int i=0;i<8;i++)if(mc_sessions[i].until>mono_ms()&&!CRYPTO_memcmp(mc_sessions[i].key,key,48)){
            if(!strcmp(url,"/logout"))mc_sessions[i].until=0;
            else allowed=1;
        }
        if(!strcmp(url,"/logout"))strcpy(response,"{\"ok\":true}");
    }
    pthread_mutex_unlock(&mc_lock);
    if(response[0])mc_reply(fd,tls,response,0);
    else if(allowed&&mc_allowed(method,url,rights))mc_bridge(fd,tls,method,url,end,len);
    else mc_reply(fd,tls,"{\"error\":\"Acesso não autorizado. Confira a permissão ou entre novamente.\"}",0);
}
/* Refuse access to native administrative endpoints from LAN clients. */
static int mc_remote(int fd){
    struct sockaddr_in peer={0};socklen_t n=sizeof peer;
    if(getpeername(fd,(struct sockaddr*)&peer,&n))return 1;
    if(peer.sin_family==AF_INET&&ntohl(peer.sin_addr.s_addr)==INADDR_LOOPBACK)return 0;
    unsigned char first=0;if(recv(fd,&first,1,MSG_PEEK)!=1)return 1;
    pthread_mutex_lock(&mc_lock);mc_load();
    char ip[32];int mode=mc.mode;
    SSL *tls=first==22&&mode==2&&mc_network(ip)&&mc_init_tls(ip)?SSL_new(mc_tls):NULL;
    pthread_mutex_unlock(&mc_lock);
    if(tls){
        if(SSL_set_fd(tls,fd)==1&&SSL_accept(tls)==1){mc_web(fd,tls);SSL_shutdown(tls);}
        SSL_free(tls);
    }else if(first!=22){
        if(mode==1)mc_web(fd,NULL);
        else mc_reply(fd,NULL,mode==2?"{\"mode\":2,\"message\":\"Use HTTPS e o QR Code do SaveCloud.\"}":"{\"mode\":0,\"message\":\"Ative o acesso nas configurações do SaveCloud no PS5.\"}",0);
    }
    return 1;
}
