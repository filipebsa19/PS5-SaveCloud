/* Direct Drive transport. Credentials remain on the console; HTTPS verifies its CA chain and host. */
#include "savecloud_drive.h"
#include "savecloud_identity.h"
#include "json_escape.h"
#include "savecloud_ca.h"
#include <curl/curl.h>
#include <openssl/evp.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#ifndef AUTH_PATH
#define AUTH_PATH "/data/savecloud/google.json"
#endif
#define DRIVE_SCOPE "https://www.googleapis.com/auth/drive.file"
typedef struct {
    char client[512],secret[512],access[4096],refresh[4096],folder[256];
    time_t expires;
} authorization;
static authorization auth;
static int loaded;
static atomic_int configured_state,authorized_state;
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t curl_once=PTHREAD_ONCE_INIT;
static char device_code[4096];
static time_t device_expires,next_poll;
static int poll_seconds=5;

static void init_curl(void) {curl_global_init(CURL_GLOBAL_DEFAULT);}
static int js(const char *json,const char *key,char *out,size_t cap) {
    if (!json || !cap) return -1;
    char pattern[80];snprintf(pattern,sizeof pattern,"\"%s\"",key);
    const char *p=strstr(json,pattern);out[0]=0;
    if (!p || !(p=strchr(p+strlen(pattern),':'))) return -1;
    do {p++;} while (*p==' ' || *p=='\t' || *p=='\n' || *p=='\r');
    if (*p++!='"') return -1;
    size_t n=0;
    while (*p && *p!='"') {
        unsigned char ch=(unsigned char)*p++;
        if (ch=='\\') {
            ch=(unsigned char)*p++;
            if (ch!='"' && ch!='\\' && ch!='/') return -1;
        }
        if (ch<32 || n+1>=cap) return -1;
        out[n++]=(char)ch;
    }
    out[n]=0;return *p=='"' ? 0 : -1;
}
static long ji(const char *json,const char *key,long fallback) {
    char pattern[80];snprintf(pattern,sizeof pattern,"\"%s\"",key);
    const char *p=strstr(json,pattern);
    if (!p || !(p=strchr(p+strlen(pattern),':'))) return fallback;
    return strtol(p+1,NULL,10);
}
static void load(void) {
    if (loaded) return;
    loaded=1;
    FILE *file=fopen(AUTH_PATH,"r");
    if (!file) return;
    char data[16384];size_t n=fread(data,1,sizeof data-1,file);fclose(file);data[n]=0;
    js(data,"client_id",auth.client,sizeof auth.client);
    js(data,"client_secret",auth.secret,sizeof auth.secret);
    js(data,"access_token",auth.access,sizeof auth.access);
    js(data,"refresh_token",auth.refresh,sizeof auth.refresh);
    js(data,"folder_id",auth.folder,sizeof auth.folder);
    auth.expires=(time_t)ji(data,"expires_at",0);
    atomic_store(&configured_state,!!auth.client[0]);atomic_store(&authorized_state,!!auth.refresh[0]);
}
static int save(void) {
    atomic_store(&configured_state,!!auth.client[0]);atomic_store(&authorized_state,!!auth.refresh[0]);
    mkdir("/data/savecloud",0700);
    const char *tmp=AUTH_PATH ".new";
    FILE *file=fopen(tmp,"w");
    if (!file) return -1;
    fchmod(fileno(file),0600);
    const char *keys[]={"client_id","client_secret","access_token","refresh_token","folder_id"};
    const char *values[]={auth.client,auth.secret,auth.access,auth.refresh,auth.folder};
    fputc('{',file);
    for (size_t i=0;i<5;i++) {
        char escaped[24577];json_escape(values[i],escaped,sizeof escaped);
        fprintf(file,"%s\"%s\":\"%s\"",i ? "," : "",keys[i],escaped);
    }
    fprintf(file,",\"expires_at\":%lld}\n",(long long)auth.expires);
    int error=fflush(file) || fsync(fileno(file));
    if (fclose(file)) error=1;
    if (!error && !rename(tmp,AUTH_PATH)) return 0;
    unlink(tmp);return -1;
}

typedef struct {char *body;size_t size;FILE *output;char location[4096],connected_ip[64];int curl_code;long os_error;char diagnostic[CURL_ERROR_SIZE];} response;
static size_t receive(void *data,size_t size,size_t count,void *context) {
    response *r=context;
    if (size && count>SIZE_MAX/size) return 0;
    size_t n=size*count;
    if (r->output) {
        if ((uint64_t)r->size+n>UINT64_C(4294967296)) return 0;
        size_t written=fwrite(data,1,n,r->output);r->size+=written;return written;
    }
    if (n>(2u<<20) || r->size>(2u<<20)-n) return 0;
    char *next=realloc(r->body,r->size+n+1);
    if (!next) return 0;
    r->body=next;memcpy(next+r->size,data,n);r->size+=n;next[r->size]=0;return n;
}
static size_t header(void *data,size_t size,size_t count,void *context) {
    response *r=context;size_t n=size*count;
    if (n>10 && !strncasecmp(data,"Location:",9)) {
        const char *p=(const char*)data+9,*end=(const char*)data+n;
        while (p<end && (*p==' ' || *p=='\t')) p++;
        while (end>p && (end[-1]=='\r' || end[-1]=='\n')) end--;
        size_t length=(size_t)(end-p);
        if (length>=sizeof r->location) return 0;
        memcpy(r->location,p,length);r->location[length]=0;
    }
    return n;
}
static int allowed(const char *url) {
    return !strncmp(url,"https://oauth2.googleapis.com/",29) ||
           !strncmp(url,"https://www.googleapis.com/",27) ||
           !strncmp(url,"https://dns.google/resolve?",26);
}
static int request(const char *,const char *,const char *,const char *,const char *,FILE *,curl_off_t,response *);
static int public_ipv4(const char *text) {
    struct in_addr addr;
    if (inet_pton(AF_INET,text,&addr)!=1) return 0;
    uint32_t ip=ntohl(addr.s_addr),a=ip>>24,b=(ip>>16)&255;
    return a && a!=10 && a!=127 && a<224 && !(a==169 && b==254) &&
           !(a==172 && b>=16 && b<=31) && !(a==192 && b==168) && !(a==100 && b>=64 && b<=127);
}
/* Console DNS blocklists can intentionally answer 0.0.0.0 for Google APIs.
 * Resolve only the two Google service hosts over certificate-verified HTTPS.
 * This never changes console DNS and cannot resolve a PSN or arbitrary host. */
static int google_address(const char *host,char *out,size_t cap) {
    if (strcmp(host,"www.googleapis.com") && strcmp(host,"oauth2.googleapis.com")) return -1;
    struct addrinfo hints={0},*addresses=NULL;
    hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
    if (!getaddrinfo(host,"443",&hints,&addresses)) {
        for (struct addrinfo *p=addresses;p;p=p->ai_next) {
            if (p->ai_family!=AF_INET) continue;
            inet_ntop(AF_INET,&((struct sockaddr_in*)p->ai_addr)->sin_addr,out,(socklen_t)cap);
            if (public_ipv4(out)) {freeaddrinfo(addresses);return 0;}
        }
        freeaddrinfo(addresses);
    }
    char url[256];snprintf(url,sizeof url,"https://dns.google/resolve?name=%s&type=A",host);
    response dns;int status=request(url,"GET",NULL,NULL,NULL,NULL,0,&dns);
    int okay=0;
    if (status==200 && ji(dns.body,"Status",-1)==0) {
        const char *p=dns.body;
        while ((p=strstr(p,"\"data\""))) {
            char candidate[128];
            if (!js(p,"data",candidate,sizeof candidate) && public_ipv4(candidate)) {
                snprintf(out,cap,"%s",candidate);okay=1;break;
            }
            p+=6;
        }
    }
    free(dns.body);return okay ? 0 : -1;
}
static int request_impl(const char *url,const char *method,const char *body,const char *type,
                   const char *token,FILE *file,curl_off_t bytes,FILE *download,response *r) {
    memset(r,0,sizeof *r);r->output=download;
    if (!allowed(url)) return -1;
    pthread_once(&curl_once,init_curl);
    char host[64],ip[64],resolve_entry[160];
    int dns=!strncmp(url,"https://dns.google/",19);
    snprintf(host,sizeof host,"%s",dns ? "dns.google" : !strncmp(url,"https://oauth2.",15) ? "oauth2.googleapis.com" : "www.googleapis.com");
    if (dns) snprintf(ip,sizeof ip,"8.8.8.8");
    else if (google_address(host,ip,sizeof ip)) {
        r->curl_code=CURLE_COULDNT_RESOLVE_HOST;snprintf(r->diagnostic,sizeof r->diagnostic,"Cannot resolve the Google service over DNS or verified HTTPS");
        r->body=strdup("");return -1;
    }
    CURL *curl=curl_easy_init();
    if (!curl) return -1;
    struct curl_slist *headers=NULL;
    snprintf(resolve_entry,sizeof resolve_entry,"%s:443:%s",host,ip);
    struct curl_slist *resolved=curl_slist_append(NULL,resolve_entry);
    char authorization_header[4200],content_type[160];
    if (token && *token) {
        snprintf(authorization_header,sizeof authorization_header,"Authorization: Bearer %s",token);
        headers=curl_slist_append(headers,authorization_header);
    }
    if (type) {snprintf(content_type,sizeof content_type,"Content-Type: %s",type);headers=curl_slist_append(headers,content_type);}
    headers=curl_slist_append(headers,"Expect:");
    struct curl_blob ca={.data=savecloud_ca_pem,.len=savecloud_ca_pem_len,.flags=CURL_BLOB_NOCOPY};
    curl_easy_setopt(curl,CURLOPT_URL,url);
    curl_easy_setopt(curl,CURLOPT_RESOLVE,resolved);
    curl_easy_setopt(curl,CURLOPT_ERRORBUFFER,r->diagnostic);
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(curl,CURLOPT_IPRESOLVE,CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&ca);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,15L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,(file || download) ? 1800L : 90L);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,r);
    curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,header);
    curl_easy_setopt(curl,CURLOPT_HEADERDATA,r);
    if (file) {
        curl_easy_setopt(curl,CURLOPT_UPLOAD,1L);
        curl_easy_setopt(curl,CURLOPT_READDATA,file);
        curl_easy_setopt(curl,CURLOPT_INFILESIZE_LARGE,bytes);
    } else if (body) {
        curl_easy_setopt(curl,CURLOPT_POSTFIELDS,body);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE_LARGE,(curl_off_t)strlen(body));
    }
    curl_easy_setopt(curl,CURLOPT_CUSTOMREQUEST,method);
    CURLcode code=curl_easy_perform(curl);
    r->curl_code=(int)code;
    long status=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
    curl_easy_getinfo(curl,CURLINFO_OS_ERRNO,&r->os_error);
    char *connected=NULL;curl_easy_getinfo(curl,CURLINFO_PRIMARY_IP,&connected);
    if (connected) snprintf(r->connected_ip,sizeof r->connected_ip,"%s",connected);
    curl_slist_free_all(headers);curl_slist_free_all(resolved);curl_easy_cleanup(curl);
    if (!r->body) r->body=strdup("");
    return code==CURLE_OK ? (int)status : -1;
}

static int request(const char *url,const char *method,const char *body,const char *type,
                   const char *token,FILE *file,curl_off_t bytes,response *r) {
    return request_impl(url,method,body,type,token,file,bytes,NULL,r);
}

static int form(char *out,size_t cap,const char *const *keys,const char *const *values,size_t count) {
    pthread_once(&curl_once,init_curl);
    out[0]=0;size_t used=0;
    for (size_t i=0;i<count;i++) {
        char *escaped=curl_easy_escape(NULL,values[i],0);
        if (!escaped) return -1;
        int n=snprintf(out+used,cap-used,"%s%s=%s",i ? "&" : "",keys[i],escaped);
        curl_free(escaped);
        if (n<0 || (size_t)n>=cap-used) return -1;
        used+=(size_t)n;
    }
    return 0;
}
static int token_response(response *r) {
    char access[4096],refresh[4096];
    if (js(r->body,"access_token",access,sizeof access)) return -1;
    strcpy(auth.access,access);
    if (!js(r->body,"refresh_token",refresh,sizeof refresh)) strcpy(auth.refresh,refresh);
    auth.expires=time(NULL)+(time_t)ji(r->body,"expires_in",3600)-60;
    return save();
}
static int refresh(void) {
    if (auth.access[0] && time(NULL)<auth.expires) return 0;
    if (!auth.refresh[0]) return -1;
    const char *keys[]={"client_id","client_secret","refresh_token","grant_type"};
    const char *values[]={auth.client,auth.secret,auth.refresh,"refresh_token"};
    char body[16384];
    if (form(body,sizeof body,keys,values,4)) return -1;
    response r;int status=request("https://oauth2.googleapis.com/token","POST",body,
                                 "application/x-www-form-urlencoded",NULL,NULL,0,&r);
    int error=status!=200 || token_response(&r);
    free(r.body);return error ? -1 : 0;
}

int sc_drive_status(char *json,size_t cap) {
    if (pthread_mutex_trylock(&mutex)) {
        snprintf(json,cap,"{\"configured\":%s,\"authorized\":%s,\"direct\":true,\"busy\":true}",atomic_load(&configured_state) ? "true" : "false",atomic_load(&authorized_state) ? "true" : "false");return 0;
    }
    load();
    snprintf(json,cap,"{\"configured\":%s,\"authorized\":%s,\"direct\":true}",
             auth.client[0] ? "true" : "false",auth.refresh[0] ? "true" : "false");
    pthread_mutex_unlock(&mutex);return 0;
}
static int credential(const char *text,size_t max) {
    if (!text || !*text || strlen(text)>=max) return 0;
    for (const char *p=text;*p;p++) if (!((*p>='a' && *p<='z') || (*p>='A' && *p<='Z') ||
        (*p>='0' && *p<='9') || *p=='.' || *p=='_' || *p=='-')) return 0;
    return 1;
}
int sc_drive_configure(const char *client,const char *secret,char *error,size_t cap) {
    if (!credential(client,sizeof auth.client) || !credential(secret,sizeof auth.secret)) {
        snprintf(error,cap,"Invalid Google OAuth client credentials");return -1;
    }
    pthread_mutex_lock(&mutex);load();
    if (strcmp(auth.client,client) || strcmp(auth.secret,secret)) memset(&auth,0,sizeof auth);
    strcpy(auth.client,client);strcpy(auth.secret,secret);
    int result=save();pthread_mutex_unlock(&mutex);
    if (result) snprintf(error,cap,"Cannot save private Google configuration");
    return result;
}
int sc_drive_begin(char *json,size_t cap) {
    pthread_mutex_lock(&mutex);load();pthread_once(&curl_once,init_curl);
    if (!auth.client[0]) {snprintf(json,cap,"{\"error\":\"Configure a Google TV/device OAuth client first\"}");pthread_mutex_unlock(&mutex);return -1;}
    const char *keys[]={"client_id","scope"},*values[]={auth.client,DRIVE_SCOPE};
    char body[4096];form(body,sizeof body,keys,values,2);
    response r;int status=request("https://oauth2.googleapis.com/device/code","POST",body,
                                 "application/x-www-form-urlencoded",NULL,NULL,0,&r);
    char code[128],url[1024];
    int error=status!=200 || js(r.body,"device_code",device_code,sizeof device_code) ||
              js(r.body,"user_code",code,sizeof code) || js(r.body,"verification_url",url,sizeof url);
    if (!error) {
        poll_seconds=(int)ji(r.body,"interval",5);
        if (poll_seconds<5) poll_seconds=5;
        device_expires=time(NULL)+(time_t)ji(r.body,"expires_in",1800);next_poll=0;
        char safe_url[6145],safe_code[769];json_escape(url,safe_url,sizeof safe_url);json_escape(code,safe_code,sizeof safe_code);
        snprintf(json,cap,"{\"user_code\":\"%s\",\"verification_url\":\"%s\",\"interval\":%d}",safe_code,safe_url,poll_seconds);
    } else snprintf(json,cap,"{\"error\":\"Google device authorization failed; verify the OAuth client type and HTTPS connectivity\"}");
    free(r.body);pthread_mutex_unlock(&mutex);return error ? -1 : 0;
}
int sc_drive_poll(char *json,size_t cap) {
    pthread_mutex_lock(&mutex);load();
    if (!device_code[0] || time(NULL)>=device_expires) {snprintf(json,cap,"{\"error\":\"Authorization code expired; start again\"}");pthread_mutex_unlock(&mutex);return -1;}
    if (time(NULL)<next_poll) {snprintf(json,cap,"{\"state\":\"pending\"}");pthread_mutex_unlock(&mutex);return 0;}
    next_poll=time(NULL)+poll_seconds;
    const char *keys[]={"client_id","client_secret","device_code","grant_type"};
    const char *values[]={auth.client,auth.secret,device_code,"urn:ietf:params:oauth:grant-type:device_code"};
    char body[16384];form(body,sizeof body,keys,values,4);
    response r;int status=request("https://oauth2.googleapis.com/token","POST",body,
                                 "application/x-www-form-urlencoded",NULL,NULL,0,&r);
    char error[128]={0};js(r.body,"error",error,sizeof error);
    int result=0;
    if (status==200 && !token_response(&r) && auth.refresh[0]) {
        device_code[0]=0;snprintf(json,cap,"{\"state\":\"connected\"}");
    } else if (!strcmp(error,"authorization_pending") || !strcmp(error,"slow_down")) {
        if (!strcmp(error,"slow_down")) poll_seconds+=5;
        snprintf(json,cap,"{\"state\":\"pending\"}");
    } else {snprintf(json,cap,"{\"error\":\"Google authorization was denied or could not be saved; start again\"}");result=-1;}
    free(r.body);pthread_mutex_unlock(&mutex);return result;
}

static int folder(void) {
    if (auth.folder[0]) return 0;
    response r;
    /* A reset loses folder_id, not the user's existing Drive backups. */
    int status=request("https://www.googleapis.com/drive/v3/files?q=mimeType%3D%27application%2Fvnd.google-apps.folder%27%20and%20name%3D%27PS5%20SaveCloud%27%20and%20trashed%3Dfalse&orderBy=createdTime&pageSize=100&fields=files(id)",
                       "GET",NULL,NULL,auth.access,NULL,0,&r);
    if (status!=200 || !r.body || !strstr(r.body,"\"files\"")) {free(r.body);return -1;}
    int found=!js(r.body,"id",auth.folder,sizeof auth.folder);
    free(r.body);
    if (found) return save();
    const char *metadata="{\"name\":\"PS5 SaveCloud\",\"mimeType\":\"application/vnd.google-apps.folder\"}";
    status=request("https://www.googleapis.com/drive/v3/files?fields=id","POST",metadata,
                       "application/json",auth.access,NULL,0,&r);
    int error=status!=200 || js(r.body,"id",auth.folder,sizeof auth.folder);
    free(r.body);return error ? -1 : save();
}
static int md5_file(FILE *file,char output[33]) {
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    if (!ctx) return -1;
    unsigned char data[65536],digest[EVP_MAX_MD_SIZE];unsigned length=0;size_t count;
    int okay=EVP_DigestInit_ex(ctx,EVP_md5(),NULL)==1;
    while (okay && (count=fread(data,1,sizeof data,file))) okay=EVP_DigestUpdate(ctx,data,count)==1;
    okay=okay && !ferror(file) && EVP_DigestFinal_ex(ctx,digest,&length)==1 && length==16;
    EVP_MD_CTX_free(ctx);rewind(file);
    if (!okay) return -1;
    for (unsigned i=0;i<16;i++) snprintf(output+i*2,3,"%02x",digest[i]);
    return 0;
}
int sc_drive_upload(const char *path,const char *name,const char *title,char *result,size_t cap) {
    pthread_mutex_lock(&mutex);load();
    FILE *file=NULL;int okay=0;
    if (refresh()) {snprintf(result,cap,"Google authorization missing or expired; reconnect Drive");goto done;}
    if (folder()) {snprintf(result,cap,"Cannot create or access the Drive backup folder");goto done;}
    file=fopen(path,"rb");struct stat info;char digest[33];
    if (!file || fstat(fileno(file),&info) || !S_ISREG(info.st_mode) || md5_file(file,digest)) {
        snprintf(result,cap,"Cannot read or checksum the backup ZIP");goto done;
    }
    char escaped[2048],metadata[4096];json_escape(name,escaped,sizeof escaped);
    sc_game_identity identity={0};sc_identity_read_zip(path,title,&identity);
    char display[125],game_name[751];size_t n=strlen(identity.name);if (n>120) {n=120;while (n && ((unsigned char)identity.name[n]&0xc0)==0x80) n--;}
    memcpy(display,identity.name,n);display[n]=0;json_escape(display,game_name,sizeof game_name);
    snprintf(metadata,sizeof metadata,"{\"name\":\"%s\",\"parents\":[\"%s\"],\"appProperties\":{\"title_id\":\"%.9s\",\"format\":\"ps5-savecloud-v2\",\"game_key\":\"%s\",\"game_name\":\"%s\",\"game_version\":\"%s\"}}",escaped,auth.folder,title,identity.key,game_name,identity.version);
    response r;int status=request("https://www.googleapis.com/upload/drive/v3/files?uploadType=resumable&fields=id,name,md5Checksum,size",
                                 "POST",metadata,"application/json",auth.access,NULL,0,&r);
    char location[4096];snprintf(location,sizeof location,"%s",r.location);free(r.body);
    if (status!=200 || !allowed(location)) {snprintf(result,cap,"Cannot start a verified Google Drive upload");goto done;}
    status=request(location,"PUT",NULL,"application/zip",auth.access,file,(curl_off_t)info.st_size,&r);
    char remote_md5[128],id[256],size[64];
    okay=(status==200 || status==201) && !js(r.body,"md5Checksum",remote_md5,sizeof remote_md5) &&
         !js(r.body,"id",id,sizeof id) && !js(r.body,"size",size,sizeof size) &&
         !strcmp(remote_md5,digest) && strtoll(size,NULL,10)==info.st_size;
    if (okay) snprintf(result,cap,"drive:%s",id);
    else snprintf(result,cap,"Drive upload failed or its remote size/checksum did not match");
    free(r.body);
done:
    if (file) fclose(file);
    pthread_mutex_unlock(&mutex);return okay ? 0 : -1;
}
int sc_drive_probe(char *result,size_t cap) {
    response r;pthread_once(&curl_once,init_curl);
    int code=request("https://www.googleapis.com/discovery/v1/apis/drive/v3/rest","GET",NULL,NULL,NULL,NULL,0,&r);
    int okay=code==200 && r.body && strstr(r.body,"\"drive\"");
    char diagnostic[CURL_ERROR_SIZE*6+1];json_escape(r.diagnostic,diagnostic,sizeof diagnostic);
    char resolved[64]="";struct addrinfo hints={0},*addresses=NULL;hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
    if (!getaddrinfo("www.googleapis.com","443",&hints,&addresses)) {
        if (addresses) inet_ntop(AF_INET,&((struct sockaddr_in*)addresses->ai_addr)->sin_addr,resolved,sizeof resolved);
        freeaddrinfo(addresses);
    }
    snprintf(result,cap,"{\"https_verified\":%s,\"http_status\":%d,\"curl_code\":%d,\"os_error\":%ld,\"system_dns_ipv4\":\"%s\",\"connected_ipv4\":\"%s\",\"diagnostic\":\"%s\"}",okay ? "true" : "false",code,r.curl_code,r.os_error,resolved,r.connected_ip,diagnostic);
    free(r.body);return okay ? 0 : -1;
}

int sc_drive_list_page(char *result,size_t cap,const char *page_token) {
    if (pthread_mutex_trylock(&mutex)) {snprintf(result,cap,"{\"error\":\"Drive busy\"}");return -1;}
    load();int okay=0;
    if (refresh()) goto done;
    /* Search app-owned recovery metadata, including archives in an older or moved folder. */
    char url[8192];char *encoded=curl_easy_escape(NULL,page_token ? page_token : "",0);
    if (!encoded) goto done;
    int count=snprintf(url,sizeof url,"https://www.googleapis.com/drive/v3/files?q=trashed%%3Dfalse%%20and%%20appProperties%%20has%%20%%7B%%20key%%3D%%27format%%27%%20and%%20value%%3D%%27ps5-savecloud-v2%%27%%20%%7D&orderBy=modifiedTime%%20desc&pageSize=100&fields=nextPageToken,files(id,name,size,md5Checksum,appProperties)%s%s",*encoded ? "&pageToken=" : "",encoded);
    curl_free(encoded);
    if (count<0 || (size_t)count>=sizeof url) goto done;
    response r;int status=request(url,"GET",NULL,NULL,auth.access,NULL,0,&r);
    if (status==200 && r.size<cap) {memcpy(result,r.body,r.size+1);okay=1;}
    free(r.body);
done:
    if (!okay) snprintf(result,cap,"{\"error\":\"Connect Google Drive before listing cloud backups\"}");
    pthread_mutex_unlock(&mutex);return okay ? 0 : -1;
}
int sc_drive_list(char *result,size_t cap) {return sc_drive_list_page(result,cap,NULL);}
int sc_drive_download(const char *id,const char *destination,char title[16],char name[256],char *error,size_t cap) {
    if (!credential(id,256)) {snprintf(error,cap,"Invalid Drive file ID");return -1;}
    pthread_mutex_lock(&mutex);load();int okay=0;FILE *file=NULL;
    if (refresh()) {snprintf(error,cap,"Reconnect Google Drive before recovering a cloud backup");goto done;}
    char url[512],checksum[64],size[64],format[64];
    snprintf(url,sizeof url,"https://www.googleapis.com/drive/v3/files/%s?fields=id,name,size,md5Checksum,appProperties",id);
    response metadata;int status=request(url,"GET",NULL,NULL,auth.access,NULL,0,&metadata);
    int valid=status==200 && !js(metadata.body,"md5Checksum",checksum,sizeof checksum) &&
        !js(metadata.body,"size",size,sizeof size) && !js(metadata.body,"name",name,256) && !js(metadata.body,"title_id",title,16) &&
        !js(metadata.body,"format",format,sizeof format) && !strcmp(format,"ps5-savecloud-v2") &&
        strtoull(size,NULL,10)>0 && strtoull(size,NULL,10)<=UINT64_C(4294967296);
    free(metadata.body);
    if (!valid) {snprintf(error,cap,"This Drive file is not a supported recovery backup");goto done;}
    file=fopen(destination,"wb");if (!file) {snprintf(error,cap,"Cannot stage the cloud backup");goto done;}fchmod(fileno(file),0600);
    snprintf(url,sizeof url,"https://www.googleapis.com/drive/v3/files/%s?alt=media",id);
    response data;status=request_impl(url,"GET",NULL,NULL,auth.access,NULL,0,file,&data);
    valid=status==200 && data.size==strtoull(size,NULL,10) && !ferror(file);
    free(data.body);if (fflush(file) || fsync(fileno(file))) valid=0;
    if (fclose(file)) valid=0;file=NULL;
    char digest[33];file=fopen(destination,"rb");
    okay=valid && file && !md5_file(file,digest) && !strcmp(digest,checksum);
    if (!okay) snprintf(error,cap,"Cloud download failed its size/checksum verification");
done:
    if (file) fclose(file);
    if (!okay) unlink(destination);
    pthread_mutex_unlock(&mutex);return okay ? 0 : -1;
}

int sc_drive_trash(const char *id,const char *title,const char *name){
    if(!id||!*id||strlen(id)>255||strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=strlen(id)||pthread_mutex_trylock(&mutex))return -1;
    int rc=-1;load();
    if(!refresh()){
        char url[512],format[64],tid[16],filename[300];response meta={0};
        snprintf(url,sizeof url,"https://www.googleapis.com/drive/v3/files/%s?fields=id,name,appProperties",id);
        int status=request(url,"GET",NULL,NULL,auth.access,NULL,0,&meta);
        int valid=status==200&&meta.body&&!js(meta.body,"format",format,sizeof format)&&!strcmp(format,"ps5-savecloud-v2")&&
            !js(meta.body,"title_id",tid,sizeof tid)&&!strcmp(tid,title)&&!js(meta.body,"name",filename,sizeof filename)&&!strcmp(filename,name);
        free(meta.body);
        if(valid){
            response reply={0};
            snprintf(url,sizeof url,"https://www.googleapis.com/drive/v3/files/%s?fields=trashed",id);
            status=request(url,"PATCH","{\"trashed\":true}","application/json",auth.access,NULL,0,&reply);
            if(status==200&&reply.body&&strstr(reply.body,"\"trashed\"")&&strstr(reply.body,"true"))rc=0;
            free(reply.body);
        }
    }
    pthread_mutex_unlock(&mutex);return rc;
}

/* A local fingerprint alone never proves that the Drive copy still exists. */
int sc_drive_has_archive(const char *id,const char *name,unsigned long long size){
    if(!*id||strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=strlen(id))return 0;
    pthread_mutex_lock(&mutex);load();int ok=0;
    if(!refresh()){
        char url[512],filename[300],bytes[40];response r={0};
        snprintf(url,sizeof url,"https://www.googleapis.com/drive/v3/files/%s?fields=name,size,trashed",id);
        int status=request(url,"GET",NULL,NULL,auth.access,NULL,0,&r);
        if(status==200&&r.body&&!js(r.body,"name",filename,sizeof filename)&&!strcmp(name,filename)&&
           !js(r.body,"size",bytes,sizeof bytes)&&strtoull(bytes,NULL,10)==size){
            const char *p=strstr(r.body,"\"trashed\"");
            if(p&&(p=strchr(p,':'))){++p;while(*p==' '||*p=='\n'||*p=='\t')++p;ok=!strncmp(p,"false",5);}
        }
        free(r.body);
    }
    pthread_mutex_unlock(&mutex);return ok;
}
