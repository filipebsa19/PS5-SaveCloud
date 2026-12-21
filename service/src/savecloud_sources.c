/* SaveCloud folder adapters. Original save files are only opened for reading. */
#include "savecloud_sources.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const sc_source defaults[] = {
    {"PPSA99199", "The Legend of Zelda: Tears of the Kingdom", "/data/totk-ps5/saves"},
    {"PPSA99310", "Super Mario Bros. Wonder", "/data/mario-wonder-ps5/saves"},
    {"PPSA99200", "Donkey Kong Bananza", "/data/dkb-ps5/saves"},
    {"PPSA93339", "The Legend of Zelda: Ocarina of Time", "/data/homebrew/PPSA93339/user/save"},
    {"PPSA99180", "Port World", "/data/mkwps5/profile"},
    {"PPSA99180", "Port World", "/data/homebrew/PPSA99180/mkwps5/profile"},
    {"PPSA99199", "The Legend of Zelda: Tears of the Kingdom", "/data/homebrew/PPSA99199/data/saves"},
    {"PPSA99310", "Super Mario Bros. Wonder", "/data/homebrew/PPSA99310/data/saves"},
    {"PPSA99200", "Donkey Kong Bananza", "/data/homebrew/PPSA99200/data/saves"}
};

static const char *usb_suffix(const char *path) {
    return strlen(path)>10 && !strncmp(path,"/mnt/usb",8) &&
           path[8]>='0' && path[8]<='7' && path[9]=='/' ? path+10 : NULL;
}

static int beneath(const char *path, const char *root) {
    size_t n = strlen(root);
    return !strncmp(path, root, n) && (!path[n] || path[n] == '/');
}

int sc_validate_source(const sc_source *s) {
    if (!s || strlen(s->title_id) != 9 ||
        (strncmp(s->title_id,"PPSA",4) && strncmp(s->title_id,"CUSA",4))) return -1;
    for (int i=4;i<9;i++) if (!isdigit((unsigned char)s->title_id[i])) return -1;
    if (!s->name[0] || !s->path[0]) return -1;
    for (const char *p=s->name;*p;p++) if ((unsigned char)*p<32) return -1;
    if (strncmp(s->path,"/data/",6) && strncmp(s->path,"/mnt/ext0/",10) && strncmp(s->path,"/mnt/ext1/",10) && !usb_suffix(s->path)) return -1;
    if (beneath(s->path,"/data/savecloud") || beneath(s->path,"/data/garlic")) return -1;
    const char *suffix=usb_suffix(s->path);
    if (suffix && (beneath(suffix,"PS5-SaveCloud") || beneath(suffix,"savecloud") || beneath(suffix,"garlic"))) return -1;
    const char *p=s->path;
    while (*p) {
        if ((unsigned char)*p<32 || *p=='\\') return -1;
        if (*p++!='/') continue;
        const char *part=p;
        while (*p && *p!='/') p++;
        size_t n=(size_t)(p-part);
        if (!n || (n==1 && part[0]=='.') || (n==2 && part[0]=='.' && part[1]=='.')) return -1;
    }
    return 0;
}

static void append(sc_source *out, size_t *count, size_t cap, const sc_source *source) {
    if (*count>=cap || sc_validate_source(source)) return;
    for (size_t i=0;i<*count;i++)
        if (!strcmp(out[i].title_id,source->title_id) && !strcmp(out[i].path,source->path)) return;
    out[(*count)++]=*source;
}

size_t sc_load_sources(const char *config, sc_source *out, size_t cap) {
    size_t count=0;
    for (size_t i=0;i<sizeof defaults/sizeof defaults[0];i++) {
        append(out,&count,cap,&defaults[i]);
        for (int ext=0;ext<2;ext++) {
            sc_source item=defaults[i];
            snprintf(item.path,sizeof item.path,"/mnt/ext%d/%s",ext,defaults[i].path+6);
            append(out,&count,cap,&item);
        }
    }
    /* Keep the previous /data, ext0 and ext1 source indices stable. The USB
       aliases follow them, so older recovery-map archive prefixes still work. */
    for (size_t i=0;i<sizeof defaults/sizeof defaults[0];i++) for (int usb=0;usb<8;usb++) {
        sc_source item=defaults[i];
        snprintf(item.path,sizeof item.path,"/mnt/usb%d/%s",usb,defaults[i].path+6);
        append(out,&count,cap,&item);
    }
    FILE *file=config ? fopen(config,"r") : NULL;
    if (!file) return count;
    char line[2048];
    while (fgets(line,sizeof line,file)) {
        if (line[0]=='#' || line[0]=='\n') continue;
        char *tab=strchr(line,'\t');
        if (!tab) continue;
        *tab++=0;
        char *path=strchr(tab,'\t');
        if (!path) continue;
        *path++=0;
        path[strcspn(path,"\r\n")]=0;
        if (strlen(line)>=16 || strlen(tab)>=128 || strlen(path)>=1024) continue;
        sc_source item={0};
        strcpy(item.title_id,line);strcpy(item.name,tab);strcpy(item.path,path);
        append(out,&count,cap,&item);
    }
    fclose(file);
    return count;
}

int sc_source_exists(const sc_source *s) {
    struct stat st;
    return !lstat(s->path,&st) && S_ISDIR(st.st_mode);
}

static int parent_present(const char *root,void *context) {
    (void)context;char parent[1024];struct stat st;
    if(strlen(root)>=sizeof parent)return 0;strcpy(parent,root);
    char *slash=strrchr(parent,'/');if(!slash)return 0;*slash=0;
    return !lstat(parent,&st) && S_ISDIR(st.st_mode);
}
static const char *storage_suffix(const char *path) {
    if(!strncmp(path,"/data/",6))return path+6;
    if(!strncmp(path,"/mnt/ext0/",10)||!strncmp(path,"/mnt/ext1/",10))return path+10;
    return usb_suffix(path);
}
static int known_layout(const char *title,const char *path) {
    const char *suffix=storage_suffix(path);if(!suffix)return 0;
    for(size_t i=0;i<sizeof defaults/sizeof defaults[0];i++)
        if(!strcmp(title,defaults[i].title_id) && !strcmp(suffix,defaults[i].path+6))return 1;
    return 0;
}
int sc_resolve_port_destination(const sc_source *sources,size_t count,
    const char *title,const char *original,char *resolved,size_t capacity,
    sc_destination_present_fn present,void *context) {
    if(!sources || !title || !original || !resolved || !capacity)return -1;
    resolved[0]=0;int registered=0;
    for(size_t i=0;i<count;i++) if(!strcmp(title,sources[i].title_id) && !strcmp(original,sources[i].path) && !sc_validate_source(&sources[i]))registered=1;
    if(!registered)return -1;
    /* Archives made before moving a game must follow the registered save root
       to USB, too. Never recreate an obsolete /data location silently. */
    const char *suffix=storage_suffix(original);
    if(!suffix)return -1;
    if(!present)present=parent_present;
    int standard_layout=known_layout(title,original);
    const char *match=NULL;
    for(size_t i=0;i<count;i++) {
        const char *candidate=storage_suffix(sources[i].path);
        if(strcmp(title,sources[i].title_id) || !candidate ||
           (strcmp(suffix,candidate) && !(standard_layout && known_layout(title,sources[i].path))) ||
           sc_validate_source(&sources[i]) || !present(sources[i].path,context))continue;
        if(match && strcmp(match,sources[i].path))return -2;
        match=sources[i].path;
    }
    if(!match)return -3;
    if(strlen(match)>=capacity)return -1;
    strcpy(resolved,match);return 0;
}

static int excluded(const char *name, const char *parent) {
    if (!strcmp(name,".") || !strcmp(name,"..")) return 1;
    if (!strcmp(name,"instance.lock")) return 1;
    if (strstr(name,".savecloud-new-")) return 1;
    if (!strcmp(name,"cache") || !strcmp(name,"temp") || !strcmp(name,"shader-cache") ||
        !strcmp(name,"mesa-cache") || !strcmp(name,"radv-shader-cache")) return 1;
    size_t n=strlen(parent);
    return !strcmp(name,"work") && n>=7 && !strcmp(parent+n-7,"save-tx");
}

static int walk(const sc_source *s, const char *relative, unsigned depth, int filtered, sc_file_fn fn, void *ctx) {
    if (depth>32) {errno=ELOOP;return -1;}
    char full[2048];
    int n=relative[0] ? snprintf(full,sizeof full,"%s/%s",s->path,relative) : snprintf(full,sizeof full,"%s",s->path);
    if (n<0 || (size_t)n>=sizeof full) {errno=ENAMETOOLONG;return -1;}
    struct stat st;
    if (lstat(full,&st)) return -1;
    if (S_ISLNK(st.st_mode)) {errno=ELOOP;return -1;}
    if (S_ISREG(st.st_mode)) return fn(s,full,relative,ctx);
    if (!S_ISDIR(st.st_mode)) {errno=EINVAL;return -1;}
    DIR *dir=opendir(full);
    if (!dir) return -1;
    int result=0;
    struct dirent *entry;
    while ((entry=readdir(dir))) {
        if (!strcmp(entry->d_name,".") || !strcmp(entry->d_name,"..") || (filtered && excluded(entry->d_name,relative))) continue;
        char next[1024];
        n=relative[0] ? snprintf(next,sizeof next,"%s/%s",relative,entry->d_name) : snprintf(next,sizeof next,"%s",entry->d_name);
        if (n<0 || (size_t)n>=sizeof next || walk(s,next,depth+1,filtered,fn,ctx)) {result=-1;break;}
    }
    int saved=errno;closedir(dir);errno=saved;
    return result;
}

int sc_walk_source(const sc_source *source, sc_file_fn fn, void *context) {
    if (!source || !fn) {errno=EINVAL;return -1;}
    return walk(source,"",0,1,fn,context);
}

int sc_walk_all_files(const sc_source *source, sc_file_fn fn, void *context) {
    return walk(source,"",0,0,fn,context);
}

static int signature_file(const sc_source *s, const char *path, const char *rel, void *context) {
    (void)s;
    struct stat st;
    if (lstat(path,&st)) return -1;
    uint64_t value=UINT64_C(1469598103934665603);
    for (const unsigned char *p=(const unsigned char*)rel;*p;p++) value=(value^*p)*UINT64_C(1099511628211);
    value=(value^(uint64_t)st.st_size)*UINT64_C(1099511628211);
    value=(value^(uint64_t)st.st_mtime)*UINT64_C(1099511628211);
    value=(value^(uint64_t)st.st_mtim.tv_nsec)*UINT64_C(1099511628211);
    /* Addition is independent of directory enumeration order. */
    *(uint64_t*)context+=value;
    return 0;
}

int sc_source_signature(const sc_source *source, uint64_t *signature) {
    *signature=0;
    return sc_walk_source(source,signature_file,signature);
}
