/* Recovery UI/API. All paths come from validated archives and registered save roots. */
#include "savecloud_title_identity.h"
typedef struct {char kind;char prefix[512],destination[1024],uid[16],name[256];int ps4;} sc_restore_item;
typedef struct {char token[33],root[1024],title[16],target_title[16],game_name[256],game_version[32],online_status[24];sc_online_result online_source,online_target;sc_restore_item items[256];unsigned count;uint64_t bytes;unsigned files;int confirmed,source_installed,native_count;} sc_restore_plan;
static sc_restore_plan recovery;
static void sc_retarget_native(int sock,const char *body,const char *uid,const char *source,int commit,char *iobuf);
static int sc_title_matches_recovery_name(const char *title) {
    if (sc_identity_same_name(recovery.game_name,lookup_title(title))) return 1;
    if (!recovery.native_count) for (size_t i=0;i<g_sc_source_count;i++)
        if (!strcmp(g_sc_sources[i].title_id,title) && sc_source_exists(&g_sc_sources[i]) && sc_identity_same_name(recovery.game_name,g_sc_sources[i].name)) return 1;
    return 0;
}
static int sc_retarget_pair_allowed(void) {
    if (sc_title_data_compatible(recovery.title,recovery.target_title)) return 1;
    if (strncmp(recovery.title,recovery.target_title,4)) return 0;
    return sc_title_matches_recovery_name(recovery.target_title);
}
static unsigned sc_edition_candidates(char ids[32][16]) {
    unsigned count=0;recovery.source_installed=sc_owner(recovery.title)!=NULL;
    for (int i=0;i<g_title_count;i++) {
        if (!strcmp(g_titles[i].title_id,recovery.title)) {recovery.source_installed=1;continue;}
        if (strncmp(g_titles[i].title_id,recovery.title,4)) continue;
        if (!sc_title_data_compatible(recovery.title,g_titles[i].title_id) &&
            !sc_title_matches_recovery_name(g_titles[i].title_id)) continue;
        int duplicate=0;for (unsigned j=0;j<count;j++) if (!strcmp(ids[j],g_titles[i].title_id)) duplicate=1;
        if (!duplicate && count<32) snprintf(ids[count++],16,"%s",g_titles[i].title_id);
    }
    return count;
}
static void sc_default_edition(void) {
    char ids[32][16];unsigned count=sc_edition_candidates(ids);
    strcpy(recovery.target_title,recovery.title);
    if(sc_owner(recovery.title)&&count==1&&!sc_has_native(ids[0])){recovery.source_installed=1;return;}
    if(!sc_installed(recovery.title)&&count==1&&sc_has_native(ids[0])){strcpy(recovery.target_title,ids[0]);return;}
    if (!recovery.source_installed && count==1) strcpy(recovery.target_title,ids[0]);
}
static void sc_refresh_online(void) {
    memset(&recovery.online_source,0,sizeof recovery.online_source);memset(&recovery.online_target,0,sizeof recovery.online_target);
    if (!recovery.native_count) {strcpy(recovery.online_status,"not_applicable");return;}
    sc_online_lookup(recovery.title,&recovery.online_source);
    if (!strcmp(recovery.title,recovery.target_title)) recovery.online_target=recovery.online_source;
    else sc_online_lookup(recovery.target_title,&recovery.online_target);
    strcpy(recovery.online_status,(!recovery.online_source.found || !recovery.online_target.found) ? "unavailable" :
        sc_identity_same_name(recovery.online_source.name,recovery.online_target.name) ? "matched" : "different");
}
static int sc_uid_valid(const char *text) {
    if (strlen(text)!=8) return 0;
    for (const char *p=text;*p;p++) if (!isxdigit((unsigned char)*p)) return 0;
    return 1;
}
static unsigned sc_restore_profiles(char ids[64][16]) {
    unsigned count=0;
    for (unsigned i=0;i<recovery.count;i++) {
        sc_restore_item *item=&recovery.items[i];
        if (item->kind=='N') {
            int found=0;for (unsigned j=0;j<count;j++) if (!strcmp(ids[j],item->uid)) found=1;
            if (!found && count<64) snprintf(ids[count++],16,"%s",item->uid);
        } else {
            char root[1600];snprintf(root,sizeof root,"%s/%s",recovery.root,item->prefix);
            DIR *dir=opendir(root);if (!dir) continue;struct dirent *entry;
            while ((entry=readdir(dir))) {
                if (strncmp(entry->d_name,"user_",5) || !sc_uid_valid(entry->d_name+5)) continue;
                int found=0;for (unsigned j=0;j<count;j++) if (!strcmp(ids[j],entry->d_name+5)) found=1;
                if (!found && count<64) snprintf(ids[count++],16,"%s",entry->d_name+5);
            }
            closedir(dir);
        }
    }
    return count;
}
static void sc_restore_error(int sock,const char *message) {
    char safe[3073],json[3200];json_escape(message,safe,sizeof safe);
    snprintf(json,sizeof json,"{\"error\":\"%s\"}",safe);http_json(sock,json);
}
static int sc_backup_path(const char *path) {
    if (!path || !sc_relative_path(path+1)) return 0;
    const char *root=BACKUP_DEFAULT_LOCAL_DIR;
    size_t len=strlen(root);
    int valid=!strncmp(path,root,len) && path[len]=='/';
    for (int i=0;i<8 && !valid;i++) {
        char external[64];snprintf(external,sizeof external,"/mnt/usb%d/PS5-SaveCloud/backups/",i);
        if (!strncmp(path,external,strlen(external)) && sc_external_ready(external)) valid=1;
    }
    size_t n=strlen(path);struct stat info;
    return valid && n>4 && !strcmp(path+n-4,".zip") && !lstat(path,&info) && S_ISREG(info.st_mode);
}
static void sc_list_backup_root(const char *root,const char *kind,char *json,size_t cap,size_t *used,int *count) {
    DIR *dir=opendir(root);if (!dir) return;struct dirent *title;
    while ((title=readdir(dir))) {
        sc_source source={0};snprintf(source.title_id,sizeof source.title_id,"%s",title->d_name);
        strcpy(source.name,"backup");strcpy(source.path,"/data/placeholder/save");
        if (sc_validate_source(&source)) continue;
        sc_watch_archive(title->d_name);
        char user_root[1200];snprintf(user_root,sizeof user_root,"%s/%s",root,title->d_name);
        DIR *users=opendir(user_root);if (!users) continue;struct dirent *user;
        while ((user=readdir(users))) {
            if (strcmp(user->d_name,"all") && !sc_uid_valid(user->d_name)) continue;
            char folder[1400];snprintf(folder,sizeof folder,"%s/%s",user_root,user->d_name);
            DIR *files=opendir(folder);if (!files) continue;struct dirent *file;
            while ((file=readdir(files))) {
                char path[1600];snprintf(path,sizeof path,"%s/%s",folder,file->d_name);struct stat info;
                if (!sc_backup_path(path) || lstat(path,&info) || *count>=4000 || *used+11000>=cap) continue;
                char safe[9601];json_escape(path,safe,sizeof safe);
                sc_game_identity identity={0};
                if (sc_identity_read_zip(path,title->d_name,&identity)) {
                    const char *name=sc_library_name(title->d_name),*platform=!strncmp(title->d_name,"CUSA",4) ? "PS4" : "PS5";
                    for (size_t i=0;i<g_sc_source_count;i++) if (!strcmp(g_sc_sources[i].title_id,title->d_name)) {platform="port";break;}
                    if(!name)name=sc_saved_title_name(title->d_name);
                    if (name && strcmp(name,title->d_name)) sc_identity_make(&identity,name,platform,"");
                }
                char game_name[1537];json_escape(identity.name,game_name,sizeof game_name);
                *used+=(size_t)snprintf(json+*used,cap-*used,"%s{\"title_id\":\"%s\",\"path\":\"%s\",\"location\":\"%s\",\"integrity\":\"%s\",\"bytes\":%llu,\"recovery_point\":%s,\"game_key\":\"%s\",\"game_name\":\"%s\",\"game_version\":\"%s\"}",
                    (*count)++ ? "," : "",title->d_name,safe,kind,sc_integrity(path,&info),(unsigned long long)info.st_size,sc_backup_is_recovery_point(file->d_name) ? "true" : "false",identity.key,game_name,identity.version);
            }
            closedir(files);
        }
        closedir(users);
    }
    closedir(dir);
}
static void sc_send_backups(int sock) {
    size_t cap=32*1024*1024,used=0;char *json=malloc(cap);if (!json) {sc_restore_error(sock,"Out of memory");return;}
    used=(size_t)snprintf(json,cap,"{\"backups\":[");int count=0;
    sc_list_backup_root(BACKUP_DEFAULT_LOCAL_DIR,"console",json,cap,&used,&count);
    for (int i=0;i<8;i++) {
        char root[80],mount[16];snprintf(mount,sizeof mount,"/mnt/usb%d",i);
        if (!sc_mounted_usb(mount,NULL)) continue;
        snprintf(root,sizeof root,"%s/PS5-SaveCloud/backups",mount);sc_list_backup_root(root,"external",json,cap,&used,&count);
    }
    snprintf(json+used,cap-used,"]}");http_json(sock,json);free(json);
}
static int sc_load_restore_map(char *error,size_t cap) {
    char path[1200];snprintf(path,sizeof path,"%s/%s/savecloud-map.tsv",recovery.root,recovery.title);
    FILE *file=fopen(path,"r");if (!file) {snprintf(error,cap,"This older backup has no recovery map; create a new SaveCloud backup first");return -1;}
    char line[2048],header[64];snprintf(header,sizeof header,"PS5SAVECLOUD\t2\t%s\n",recovery.title);
    if (!fgets(line,sizeof line,file) || strcmp(line,header)) {fclose(file);return -1;}
    int failed=0;
    while (fgets(line,sizeof line,file)) {
        if (recovery.count>=256 || !strchr(line,'\n')) {failed=1;break;}
        line[strcspn(line,"\r\n")]=0;char *state=NULL;
        char *kind=strtok_r(line,"\t",&state),*prefix=strtok_r(NULL,"\t",&state),*arg=strtok_r(NULL,"\t",&state);
        if (!kind || !prefix || !arg || strlen(kind)!=1 || strlen(prefix)>=512 || !sc_relative_path(prefix)) {failed=1;break;}
        sc_restore_item *item=&recovery.items[recovery.count];memset(item,0,sizeof *item);item->kind=*kind;strcpy(item->prefix,prefix);
        char expected[128];snprintf(expected,sizeof expected,"%s/%s/",recovery.title,*kind=='P' ? "plain" : "portable");
        if (strncmp(prefix,expected,strlen(expected))) {failed=1;break;}
        if (*kind=='P') {
            int resolved=sc_resolve_port_destination(g_sc_sources,g_sc_source_count,recovery.target_title,arg,item->destination,sizeof item->destination,NULL,NULL);
            if (resolved && strcmp(recovery.target_title,recovery.title)) {
                unsigned matches=0;
                for (size_t j=0;j<g_sc_source_count;j++) if (!strcmp(g_sc_sources[j].title_id,recovery.target_title) && sc_source_exists(&g_sc_sources[j])) {
                    snprintf(item->destination,sizeof item->destination,"%s",g_sc_sources[j].path);matches++;
                }
                if (matches==1) resolved=0;else if (matches>1) resolved=-2;
            }
            if (resolved) {
                snprintf(error,cap,"%s",resolved==-2 ? "More than one game save location matches this backup; keep only the intended registered location before restoring" :
                    resolved==-3 ? "Game save location not found; reconnect the game disk or install the game before restoring" : "Register the original port save folder before restoring this backup");
                failed=1;break;
            }
        } else if (*kind=='N') {
            char *uid=strtok_r(NULL,"\t",&state),*name=strtok_r(NULL,"\t",&state);
            if (!uid || !name || !sc_uid_valid(uid) || !sc_relative_path(name) || strchr(name,'/') || strlen(name)>=sizeof item->name ||
                (strcmp(arg,"PS4") && strcmp(arg,"PS5"))) {failed=1;break;}
            item->ps4=!strcmp(arg,"PS4");strcpy(item->uid,uid);strcpy(item->name,name);
            char exact[512];snprintf(exact,sizeof exact,"%s/portable/%s/%s",recovery.title,uid,name);
            if (strcmp(prefix,exact)) {failed=1;break;}
            snprintf(path,sizeof path,"%s/%s/sce_sys/param.sfo",recovery.root,prefix);sfo_info_t sfo;
            const char *directory=sc_native_directory(name);
            if (!directory || parse_sfo(path,&sfo) || strcmp(sfo.title_id,recovery.title) || strcmp(sfo.dir_name,directory)) {failed=1;break;}
            recovery.native_count++;
            if (!recovery.game_name[0] && sfo.main_title[0]) snprintf(recovery.game_name,sizeof recovery.game_name,"%s",sfo.main_title);
        } else {failed=1;break;}
        if (strtok_r(NULL,"\t",&state)) {failed=1;break;}
        snprintf(path,sizeof path,"%s/%s",recovery.root,prefix);struct stat info;
        if (lstat(path,&info) || !S_ISDIR(info.st_mode)) {failed=1;break;}
        recovery.count++;
    }
    fclose(file);
    if (failed || !recovery.count) {if (!error[0]) snprintf(error,cap,"Invalid recovery map or native save metadata");return -1;}
    return 0;
}
static void sc_prepare_restore(int sock,const char *body) {
    if (cmp_cloud_running() || g_mounted) {sc_restore_error(sock,"Wait for the current backup/save operation");return;}
    char path[1600]={0},drive_id[256]={0},title[16]={0},error[512]={0};
    json_get_string(body,"path",path,sizeof path);json_get_string(body,"drive_id",drive_id,sizeof drive_id);
    int from_drive=drive_id[0]!=0;char archive_name[256]={0};
    if (from_drive) {
        mkdir(BACKUP_TMP_DIR,0700);snprintf(path,sizeof path,"%s/download-XXXXXX",BACKUP_TMP_DIR);
        int fd=mkstemp(path);if (fd<0) {sc_restore_error(sock,"Cannot stage the cloud backup");return;}close(fd);
        if (sc_drive_download(drive_id,path,title,archive_name,error,sizeof error)) {sc_restore_error(sock,error);return;}
    } else {
        if (!sc_backup_path(path)) {sc_restore_error(sock,"Choose a SaveCloud ZIP on the console or mounted external disk");return;}
        snprintf(archive_name,sizeof archive_name,"%s",strrchr(path,'/')+1);
        const char *p=strstr(path,"/backups/");
        if (p) {p+=9;const char *end=strchr(p,'/');if (end && end-p==9) memcpy(title,p,9);}
    }
    sc_source valid={0};snprintf(valid.title_id,sizeof valid.title_id,"%s",title);strcpy(valid.name,"restore");strcpy(valid.path,"/data/placeholder/save");
    if (sc_validate_source(&valid)) {sc_restore_error(sock,"Invalid title identifier in backup path");return;}
    if (recovery.root[0]) {delete_recursive(recovery.root);rmdir(recovery.root);}
    memset(&recovery,0,sizeof recovery);recovery.confirmed=sc_backup_is_recovery_point(archive_name);strcpy(recovery.title,title);mkdir(BACKUP_TMP_DIR,0700);
    snprintf(recovery.root,sizeof recovery.root,"%s/restore-XXXXXX",BACKUP_TMP_DIR);
    if (!mkdtemp(recovery.root) || sc_unpack_backup(path,recovery.root,&recovery.bytes,&recovery.files,error,sizeof error)) goto failed;
    g_title_count=0;load_app_db();
    sc_game_identity identity={0};
    if (!sc_identity_read_zip(path,title,&identity)) {snprintf(recovery.game_name,sizeof recovery.game_name,"%s",identity.name);snprintf(recovery.game_version,sizeof recovery.game_version,"%s",identity.version);}
    else {const char *name=sc_library_name(title);if (name && *name && strcmp(name,title)) snprintf(recovery.game_name,sizeof recovery.game_name,"%s",name);}
    if(from_drive)unlink(path);
    sc_default_edition();
    scan_saves();if (sc_load_restore_map(error,sizeof error)) goto failed;
    if (!recovery.game_name[0] && recovery.native_count) {
        sc_online_result source={0};if (!sc_online_lookup(title,&source)) snprintf(recovery.game_name,sizeof recovery.game_name,"%s",source.name);
    }
    sc_default_edition();
    if (strcmp(recovery.target_title,title)) sc_refresh_online();else strcpy(recovery.online_status,"not_needed");
    uint8_t token[16];arc4random_buf(token,sizeof token);
    for (int i=0;i<16;i++) snprintf(recovery.token+i*2,3,"%02x",token[i]);
    int uid=0;sceUserServiceGetForegroundUser(&uid);
    char json[16000];size_t used=(size_t)snprintf(json,sizeof json,"{\"ok\":true,\"token\":\"%s\",\"title_id\":\"%s\",\"files\":%u,\"bytes\":%llu,\"target_uid\":\"%08x\",\"items\":[",recovery.token,title,recovery.files,(unsigned long long)recovery.bytes,(unsigned)uid);
    for (unsigned i=0;i<recovery.count;i++) {
        sc_restore_item *item=&recovery.items[i];char destination[6145];json_escape(item->destination,destination,sizeof destination);
        if (used+strlen(destination)+1024>=sizeof json) goto failed;
        used+=(size_t)snprintf(json+used,sizeof json-used,"%s{\"kind\":\"%c\",\"source_uid\":\"%s\",\"destination\":\"%s\",\"name\":\"%s\"}",i ? "," : "",item->kind,item->uid,destination,item->name);
    }
    used+=(size_t)snprintf(json+used,sizeof json-used,"],\"profiles\":[");char profiles[64][16];unsigned profile_count=sc_restore_profiles(profiles);
    for (unsigned i=0;i<profile_count;i++) used+=(size_t)snprintf(json+used,sizeof json-used,"%s\"%s\"",i ? "," : "",profiles[i]);
    char editions[32][16],game_name[1537];unsigned editions_count=sc_edition_candidates(editions);json_escape(recovery.game_name,game_name,sizeof game_name);
    used+=(size_t)snprintf(json+used,sizeof json-used,"],\"target_title\":\"%s\",\"game_name\":\"%s\",\"edition_change\":%s,\"compatible_title\":\"%s\",\"edition_candidates\":[",recovery.target_title,game_name,
        strcmp(recovery.target_title,title) ? "true" : "false",editions_count==1 ? editions[0] : "");
    for (unsigned i=0;i<editions_count;i++) used+=(size_t)snprintf(json+used,sizeof json-used,"%s\"%s\"",i ? "," : "",editions[i]);
    snprintf(json+used,sizeof json-used,"],\"protected\":%s,\"online_identity\":\"%s\",\"structural_check_required\":%s}",recovery.confirmed?"true":"false",recovery.online_status,strcmp(recovery.target_title,title) ? "true" : "false");http_json(sock,json);return;
failed:
    if (from_drive) unlink(path);
    recovery.token[0]=0;sc_restore_error(sock,error[0] ? error : "Cannot prepare restoration");
}
static int sc_native_import_capture(sc_restore_item *item,const char *uid,int validate,char *result,size_t cap) {
    save_entry_t entry={0};snprintf(entry.path,sizeof entry.path,"%s/%s/%s/%s",recovery.root,recovery.title,item->uid,item->name);
    snprintf(entry.title_id,sizeof entry.title_id,"%s",recovery.title);snprintf(entry.save_name,sizeof entry.save_name,"%s",item->name);
    entry.is_ps4=item->ps4;entry.is_usb=1;
    int pair[2];if (socketpair(AF_UNIX,SOCK_STREAM,0,pair)) return -1;
    char url[160];snprintf(url,sizeof url,"/api/import_usb_save?savecloud_strict=1&uid=%s%s%s",uid,validate ? "&validate_only=1" : "",sc_native_backup_filename(item->name) ? "&savecloud_backup=1" : "");
    sc_import_native_entry(pair[0],url,&entry,-1);shutdown(pair[0],SHUT_WR);
    char http[16384];size_t used=0;ssize_t n;
    while (used+1<sizeof http && (n=read(pair[1],http+used,sizeof http-used-1))>0) used+=(size_t)n;
    close(pair[0]);close(pair[1]);http[used]=0;
    char *body=strstr(http,"\r\n\r\n");body=body ? body+4 : http;
    snprintf(result,cap,"%s",body);
    return json_get_bool_default(body,"ok",0) ? 0 : -1;
}
static int sc_restore_parameters(const char *body,char uid[16],char source[16],char *error,size_t cap) {
    char token[64]={0};json_get_string(body,"token",token,sizeof token);json_get_string(body,"target_uid",uid,16);json_get_string(body,"source_uid",source,16);
    if (!recovery.token[0] || strcmp(token,recovery.token) || !sc_uid_valid(uid) || (source[0] && !sc_uid_valid(source))) {
        snprintf(error,cap,"Revalidate the backup and select a local user profile");return -1;
    }
    char home[64];snprintf(home,sizeof home,"/user/home/%s",uid);struct stat info;
    if (stat(home,&info) || !S_ISDIR(info.st_mode)) {snprintf(error,cap,"Selected PS5 user does not exist");return -1;}
    char profiles[64][16];unsigned count=sc_restore_profiles(profiles);int selected=count==0;
    for (unsigned i=0;i<count;i++) if (!strcmp(source,profiles[i])) selected=1;
    if (!selected) {snprintf(error,cap,"Select the source profile stored in this backup");return -1;}
    char target[16]={0};json_get_string(body,"target_title",target,sizeof target);
    if (target[0]) {
        int changed=strcmp(recovery.target_title,target);
        strcpy(recovery.target_title,target);
        if (changed && strcmp(recovery.title,target)) sc_refresh_online();
    }
    if (strcmp(recovery.target_title,recovery.title) && !sc_retarget_pair_allowed()) {
        snprintf(error,cap,"The selected edition does not match this game's identity; no saves were changed");return -1;
    }
    if (strcmp(recovery.target_title,recovery.title) && !sc_title_data_compatible(recovery.title,recovery.target_title) && !strcmp(recovery.online_status,"different")) {
        snprintf(error,cap,"Public catalogues identify these codes as different games. Automatic edition recovery was stopped; backups are preserved");return -1;
    }
    g_title_count=0;load_app_db();
    char current_ids[32][16];sc_edition_candidates(current_ids);
    if (!strcmp(recovery.target_title,recovery.title) && !recovery.source_installed) {
        char ids[32][16];unsigned count=sc_edition_candidates(ids);
        snprintf(error,cap,count>1 ? "Há mais de uma edição instalada. Não foi possível escolher o destino com segurança." :
            "Jogo ou edição correspondente não identificado no PS5. Atualize o catálogo. Backup preservado.");return -1;
    }
    sc_game_identity target_identity;
    if (!sc_current_identity(recovery.target_title,&target_identity)) {
        if (sc_identity_version_newer(recovery.game_version,target_identity.version)==1) {
            snprintf(error,cap,"The backup was made with a newer game version; update the game before restoring. The original backup is preserved");return -1;
        }
    }
    char running[32];
    if (auto_get_running_title(running,sizeof running,NULL) &&
        (!strcmp(running,recovery.title) || !strcmp(running,recovery.target_title) ||
         (sc_owner(recovery.title)&&!strcmp(running,sc_owner(recovery.title))))) {
        snprintf(error,cap,"Close this game before restoring its saves");return -1;
    }
    return 0;
}
static void sc_check_online_restore(int sock,const char *body) {
    char token[64]={0},target[16]={0},previous[16];json_get_string(body,"token",token,sizeof token);json_get_string(body,"target_title",target,sizeof target);
    if (!recovery.token[0] || strcmp(token,recovery.token)) {sc_restore_error(sock,"Verify the selected backup first");return;}
    snprintf(previous,sizeof previous,"%s",recovery.target_title);
    if (target[0]) snprintf(recovery.target_title,sizeof recovery.target_title,"%s",target);
    if (strcmp(recovery.target_title,recovery.title) && !sc_retarget_pair_allowed()) {
        snprintf(recovery.target_title,sizeof recovery.target_title,"%s",previous);sc_restore_error(sock,"Choose an edition of this game");return;
    }
    sc_refresh_online();char name_a[1537],name_b[1537],json[4096];
    json_escape(recovery.online_source.name,name_a,sizeof name_a);json_escape(recovery.online_target.name,name_b,sizeof name_b);
    snprintf(json,sizeof json,"{\"ok\":true,\"catalog_identity_status\":\"%s\",\"save_compatibility_confirmed\":false,\"source_name\":\"%s\",\"source_url\":\"%s\",\"source_http_status\":%ld,\"target_name\":\"%s\",\"target_url\":\"%s\",\"target_http_status\":%ld}",
        recovery.online_status,name_a,recovery.online_source.url,recovery.online_source.http_status,name_b,recovery.online_target.url,recovery.online_target.http_status);
    http_json(sock,json);
}
typedef struct {const char *original;unsigned checked;} sc_native_compare;
static int sc_compare_native_file(const sc_source *source,const char *path,const char *relative,void *opaque) {
    (void)source;sc_native_compare *context=opaque;
    if (chives_is_sidecar(relative) || !strncmp(relative,"sce_sys/",8)) return 0;
    char expected[2048];snprintf(expected,sizeof expected,"%s/%s",context->original,relative);
    if (!sc_files_equal(path,expected)) return -1;
    context->checked++;return 0;
}
static int sc_verify_native_clone(sc_restore_item *item,const char *response) {
    char image[MAX_PATH_LEN]={0};json_get_string(response,"staged_image",image,sizeof image);
    if ((strncmp(image,"/data/savecloud/save_files/",26) && (strncmp(image,recovery.root,strlen(recovery.root)) || image[strlen(recovery.root)]!='/')) || mount_by_path(image)<0) return -1;
    char original[1600];snprintf(original,sizeof original,"%s/%s",recovery.root,item->prefix);
    sc_source mounted={0};snprintf(mounted.path,sizeof mounted.path,"%s",g_mount_point);
    sc_native_compare context={original,0};
    int result=sc_walk_all_files(&mounted,sc_compare_native_file,&context);
    if (unmount_save()<0) result=-1;
    return result;
}
static void sc_validate_native_restore(int sock,const char *body) {
    char uid[16]={0},source[16]={0},error[512]={0};
    if (cmp_cloud_running() || g_mounted) {sc_restore_error(sock,"Wait for the current operation");return;}
    if (sc_restore_parameters(body,uid,source,error,sizeof error)) {sc_restore_error(sock,error);return;}
    if (strcmp(recovery.target_title,recovery.title) && recovery.native_count) {sc_retarget_native(sock,body,uid,source,0,NULL);return;}
    unsigned checked=0;
    for (unsigned i=0;i<recovery.count;i++) {
        sc_restore_item *item=&recovery.items[i];if (item->kind!='N' || (source[0] && strcmp(source,item->uid))) continue;
        char result[8192];
        if (sc_native_import_capture(item,uid,1,result,sizeof result)) {http_json(sock,result);return;}
        if (sc_verify_native_clone(item,result)) {sc_restore_error(sock,"Rebuilt save did not pass the native content comparison; installed saves were preserved");return;}
        checked++;
    }
    char json[256];snprintf(json,sizeof json,"{\"ok\":true,\"native_images_verified\":%u,\"installed\":false}",checked);http_json(sock,json);
}
static int sc_count_existing_save(const sc_source *source,const char *path,const char *relative,void *context) {
    (void)source;(void)path;(void)relative;(*(unsigned*)context)++;return 0;
}
static int sc_before_restore_title(const char *title,char *iobuf,char *error,size_t cap) {
    scan_saves();int present=0;
    for (int i=0;i<g_save_count;i++) if (!g_saves[i].is_usb && !strcmp(g_saves[i].title_id,title)) present=1;
    for (size_t i=0;i<g_sc_source_count;i++) if (!strcmp(g_sc_sources[i].title_id,title) && sc_source_exists(&g_sc_sources[i])) {
        unsigned files=0;if (sc_walk_source(&g_sc_sources[i],sc_count_existing_save,&files)) {snprintf(error,cap,"Cannot inspect current saves before recovery");return -1;}
        if (files) present=1;
    }
    if (!present) return 0;
    zip_file_t *files=NULL;char **names=NULL,**allocs=NULL;int count=0,allocated=0;
    if (cloud_collect_title_files(title,&files,&names,&allocs,&count,&allocated,error,cap)) return -1;
    char stamp[32],name[128],stage[MAX_PATH_LEN]={0},target[MAX_PATH_LEN];cloud_timestamp(stamp,sizeof stamp);
    snprintf(name,sizeof name,"%s_%s_before_restore.zip",stamp,title);
    int result=cloud_stage_zip_file(name,files,count,iobuf,stage,sizeof stage,error,cap);
    cloud_free_title_files(names,allocs,count,allocated,files);
    if (result) return -1;
    result=cloud_copy_staged_zip_target(stage,BACKUP_DEFAULT_LOCAL_DIR,title,"all",name,target,sizeof target,error,cap);
    cloud_config_t cfg;char ignored[256];cloud_load_config(&cfg,ignored,sizeof ignored);sc_resolve_external(&cfg);
    if (!result && cfg.targets.usb.enabled && !sc_drive_only(&cfg)) {
        if (!sc_external_ready(cfg.targets.usb.path)) result=-1;
        else result=cloud_copy_staged_zip_target(stage,cfg.targets.usb.path,title,"all",name,target,sizeof target,error,cap);
    }
    unlink(stage);return result;
}
#include "savecloud_retarget.inc"
static void sc_commit_restore(int sock,const char *body,char *iobuf) {
    char uid[16]={0},source[16]={0},error[512]={0};
    if (cmp_cloud_running() || g_mounted || sc_restore_parameters(body,uid,source,error,sizeof error)) {sc_restore_error(sock,error[0] ? error : "Wait for the current operation");return;}
    /* Manual selection is bound to the prepared token, title and profile.
       Background jobs cannot opt into a replacement by choosing the newest ZIP. */
    if (!json_get_bool_default(body,"confirm_selected",0)) {
        sc_restore_error(sock,"Confirme a versão selecionada antes de restaurar.");return;
    }
    if (strcmp(recovery.target_title,recovery.title) && recovery.native_count) {sc_retarget_native(sock,body,uid,source,1,iobuf);return;}
    /* Rebuild and validate every selected native image before touching installed saves. */
    for (unsigned i=0;i<recovery.count;i++) {
        sc_restore_item *item=&recovery.items[i];if (item->kind!='N' || (source[0] && strcmp(source,item->uid))) continue;
        uint64_t account=0;
        if (get_account_id_for_user(uid,&account)<0 || !account) {sc_restore_error(sock,"The local profile needs its Account ID configured before native-save recovery; PSN login is not required");return;}
        char response[8192];if (sc_native_import_capture(item,uid,1,response,sizeof response)) {http_json(sock,response);return;}
        if (sc_verify_native_clone(item,response)) {sc_restore_error(sock,"Rebuilt native-save verification failed; installed saves were preserved");return;}
    }
    if (sc_before_restore_title(recovery.target_title,iobuf,error,sizeof error)) {sc_restore_error(sock,error[0] ? error : "Cannot preserve current saves before restoring");return;}
    unsigned completed=0;
    for (unsigned i=0;i<recovery.count;i++) {
        sc_restore_item *item=&recovery.items[i];char staged[1600];snprintf(staged,sizeof staged,"%s/%s",recovery.root,item->prefix);
        if (item->kind=='N') {
            if (source[0] && strcmp(source,item->uid)) continue;
            char result[8192];if (sc_native_import_capture(item,uid,0,result,sizeof result)) {http_json(sock,result);return;}
        } else {
            /* Preserve every archived port profile when no UID migration is needed.
               Across profiles, restore only the selected old profile under the new UID. */
            char profile[1800],destination[1200],previous[2048];struct stat info;
            snprintf(profile,sizeof profile,"%s/user_%s",staged,source);
            if (source[0] && strcmp(source,uid) && !stat(profile,&info) && S_ISDIR(info.st_mode)) {
                snprintf(destination,sizeof destination,"%s/user_%s",item->destination,uid);
                if (sc_replace_port_tree(profile,destination,previous,sizeof previous)) {sc_restore_error(sock,"Cannot replace the port profile; previous files were retained");return;}
            } else {
                if (sc_replace_port_tree(staged,item->destination,previous,sizeof previous)) {sc_restore_error(sock,"Cannot replace the port save folder; previous files were retained");return;}
            }
        }
        completed++;
    }
    recovery.token[0]=0;scan_saves();char json[256];snprintf(json,sizeof json,"{\"ok\":true,\"restored\":%u,\"previous_backup_preserved\":true}",completed);http_json(sock,json);
}

/* Delete only explicitly selected backup archives. Never unlink live data. */
static void sc_trash_request(int sock,const char *body){
    struct sockaddr_in peer={0};socklen_t len=sizeof peer;
    char id[260]={0},path[1600]={0},title[16]={0},name[300]={0};
    if(getpeername(sock,(struct sockaddr*)&peer,&len)||peer.sin_family!=AF_INET||
        ntohl(peer.sin_addr.s_addr)!=0x7f000001u||cmp_cloud_running()||g_mounted){
        sc_restore_error(sock,"Use a interface local com o serviço livre.");return;
    }
    if(json_get_string(body,"path",path,sizeof path)||json_get_string(body,"drive_id",id,sizeof id)||
       json_get_string(body,"title_id",title,sizeof title)||json_get_string(body,"name",name,sizeof name)||
       (!!id[0]==!!path[0])||strlen(title)!=9||!backup_name_has_stamp(name)||!strstr(name,title)||
       strlen(name)<5||strcmp(name+strlen(name)-4,".zip")||strchr(name,47)||strchr(name,92))goto bad;
    if(id[0]){
        if(sc_drive_trash(id,title,name))goto bad;
    }else{
        char canonical[2048],folder[64],trash[1700];
        if(!sc_backup_path(path)||!realpath(path,canonical)||strcmp(path,canonical)||
           strcmp(strrchr(path,'/')+1,name))goto bad;
        snprintf(folder,sizeof folder,"/backups/%s/",title);
        const char *start=strstr(path,folder);
        if(!start||strchr(start+strlen(folder),'/')!=strrchr(path,'/'))goto bad;
        if(json_get_bool_default(body,"purge_local",0)){
            char expected[40]={0};struct stat st;
            if(json_get_string(body,"expected_bytes",expected,sizeof expected) ||
               lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||
               (uint64_t)st.st_size!=strtoull(expected,NULL,10)||
               strlen(name)<30||strncmp(name+16,title,9)||name[25]!='_'||
               (strcmp(name+strlen(name)-12,"_all_enc.zip")&&!sc_backup_is_recovery_point(name)&&
                !(json_get_bool_default(body,"before_restore",0)&&!strcmp(name+25,"_before_restore.zip")))||
               unlink(path))goto bad;
            http_json(sock,"{\"ok\":true}");return;
        }
        unsigned r;arc4random_buf(&r,sizeof r);
        snprintf(trash,sizeof trash,"%s.%08x.trash",path,r);
        if(!access(trash,F_OK)||rename(path,trash))goto bad;
    }
    http_json(sock,"{\"ok\":true}");return;
bad:sc_restore_error(sock,"Não foi possível excluir esta cópia. Atualize a lista.");
}
