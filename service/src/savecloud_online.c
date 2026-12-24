/* Read-only public catalogue lookup. Catalogue identity never proves that
 * different game versions understand the same save format. No PSN requests,
 * account headers, cookies or executable content are used. */
#define _GNU_SOURCE
#include "savecloud_online.h"
#include "savecloud_ca.h"
#include <curl/curl.h>
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
typedef struct {char *data;size_t used;} page_buffer;
static size_t receive_page(char *data,size_t width,size_t count,void *opaque) {
    page_buffer *page=opaque;
    if (width && count>1048576/width) return 0;
    size_t n=width*count;if (n>1048576-page->used) return 0;
    char *next=realloc(page->data,page->used+n+1);if (!next) return 0;
    page->data=next;memcpy(next+page->used,data,n);page->used+=n;next[page->used]=0;return n;
}
int sc_online_extract_title(const char *html,char *name,size_t cap) {
    if (!html || cap<2) return -1;name[0]=0;
    const char *start=strcasestr(html,"<h1");if (!start || !(start=strchr(start,'>'))) return -1;
    const char *end=strcasestr(++start,"</h1>");if (!end) return -1;
    size_t n=0;int space=0;
    for (const char *p=start;p<end && n+1<cap;p++) {
        unsigned char ch=(unsigned char)*p;
        if (ch=='<') {const char *close=strchr(p,'>');if (!close || close>=end) return -1;p=close;continue;}
        if (ch=='&') {
            const char *tail=strchr(p,';');
            if (!tail || tail>=end || tail-p>10) return -1;
            if (!strncmp(p,"&amp;",5)) ch='&';
            else if (!strncmp(p,"&quot;",6)) ch='"';
            else if (!strncmp(p,"&apos;",6) || !strncmp(p,"&#39;",5) || !strncmp(p,"&#039;",6)) ch='\'';
            else if (!strncmp(p,"&nbsp;",6)) ch=' ';
            else return -1;
            p=tail;
        }
        if (isspace(ch)) {space=n>0;continue;}
        if (ch<32) return -1;
        if (space && n+2<cap) name[n++]=' ';space=0;name[n++]=(char)ch;
    }
    name[n]=0;
    if (!n || strstr(name,"404") || strcasestr(name,"not found") || strcasestr(name,"game update database") || strcasestr(name,"just a moment")) {name[0]=0;return -1;}
    /* An incomplete title is not useful as identity evidence. */
    if (n+1>=cap) {name[0]=0;return -1;}
    return 0;
}
static pthread_once_t initialized=PTHREAD_ONCE_INIT;
static void initialize_curl(void) {curl_global_init(CURL_GLOBAL_DEFAULT);}
static int sc_lookup_serial(const char *title,sc_online_result *result) {
    typedef struct {char title[16];time_t when;sc_online_result result;} entry;
    static entry cache[64];static unsigned next;
    memset(result,0,sizeof *result);
    if (!title || strlen(title)!=9 || strspn(title+4,"0123456789")!=5 || (strncmp(title,"PPSA",4) && strncmp(title,"CUSA",4))) return -1;
    time_t now=time(NULL);
    for (unsigned i=0;i<64;i++) if (!strcmp(cache[i].title,title) && now-cache[i].when<(cache[i].result.found ? 86400 : 300)) {*result=cache[i].result;return result->found ? 0 : -1;}
    snprintf(result->url,sizeof result->url,"https://%s/%s",!strncmp(title,"PPSA",4) ? "prosperopatches.com" : "orbispatches.com",title);
    pthread_once(&initialized,initialize_curl);
    CURL *curl=curl_easy_init();page_buffer page={0};
    if (curl) {
        struct curl_blob ca={(void*)savecloud_ca_pem,savecloud_ca_pem_len,CURL_BLOB_COPY};
        curl_easy_setopt(curl,CURLOPT_URL,result->url);
        curl_easy_setopt(curl,CURLOPT_USERAGENT,"PS5-SaveCloud/0.6.0 (read-only game catalogue lookup)");
        curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
        curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&ca);curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,2L);
        curl_easy_setopt(curl,CURLOPT_TIMEOUT,4L);curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
        curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive_page);curl_easy_setopt(curl,CURLOPT_WRITEDATA,&page);
        CURLcode status=curl_easy_perform(curl);curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&result->http_status);
        if (status==CURLE_OK && result->http_status==200 && !sc_online_extract_title(page.data,result->name,sizeof result->name)) result->found=1;
        curl_easy_cleanup(curl);
    }
    free(page.data);entry *item=&cache[next++%64];snprintf(item->title,sizeof item->title,"%s",title);item->when=now;item->result=*result;
    return result->found ? 0 : -1;
}

int sc_online_lookup(const char *title,sc_online_result *result) {
    static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    int status=sc_lookup_serial(title,result);
    pthread_mutex_unlock(&lock);
    return status;
}
