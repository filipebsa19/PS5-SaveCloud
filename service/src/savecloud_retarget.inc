/* Data-only edition recovery. Uses existing mounted-filesystem APIs unchanged.
 * No metadata, ownership fields, native keys or cryptographic code are edited. */
#ifndef SC_RETARGET_HISTORY_ROOT
#define SC_RETARGET_HISTORY_ROOT "/data/savecloud/retarget-history"
#endif
typedef struct {
    char source[1800],payload[64],name[256];
    char original[MAX_PATH_LEN],old_image[1600],new_image[1600];
    char next[MAX_PATH_LEN+96],previous[MAX_PATH_LEN+96];
    int installed,displaced;
} sc_retarget_image;

static int sc_retarget_journal(const char *root,const char *state,const char *uid,unsigned count) {
    char path[1800];snprintf(path,sizeof path,"%s/transaction.json",root);
    FILE *file=fopen(path,"w");if (!file) return -1;
    int result=fprintf(file,"{\"state\":\"%s\",\"source_title\":\"%s\",\"target_title\":\"%s\",\"target_uid\":\"%s\",\"images\":%u,\"metadata_replaced\":false}\n",
        state,recovery.title,recovery.target_title,uid,count)<0;
    if (fflush(file) || fsync(fileno(file))) result=1;
    if (fclose(file)) result=1;
    return result ? -1 : 0;
}
typedef struct {sc_retarget_image *image;int write_payload;unsigned files;} sc_retarget_files;
static int sc_retarget_payload(const sc_source *source,const char *path,const char *relative,void *opaque) {
    (void)source;sc_retarget_files *context=opaque;
    if (chives_is_sidecar(relative) || !strncmp(relative,"sce_sys/",8)) return 0;
    char destination[2048];struct stat info;
    if (!sc_relative_path(relative) || snprintf(destination,sizeof destination,"%s/%s",g_mount_point,relative)>=(int)sizeof destination ||
        lstat(destination,&info) || !S_ISREG(info.st_mode)) return -1;
    /* A version with a different set of data files needs game-specific
       compatibility work. Do not invent missing files or edit native metadata. */
    for (char *p=destination+strlen(g_mount_point)+1;*p;p++) if (*p=='/') {
        *p=0;int unsafe=lstat(destination,&info) || !S_ISDIR(info.st_mode);*p='/';if (unsafe) return -1;
    }
    if (context->write_payload && copy_file(path,destination)) return -1;
    if (!sc_files_equal(path,destination)) return -1;
    context->files++;return 0;
}
static int sc_retarget_check_image(sc_retarget_image *image,int write_payload) {
    if (mount_by_path(image->new_image)<0) return -1;
    sc_source archived={0},mounted={0};snprintf(archived.path,sizeof archived.path,"%s",image->source);
    sc_retarget_files context={image,write_payload,0};
    int result=sc_walk_all_files(&archived,sc_retarget_payload,&context);
    snprintf(mounted.path,sizeof mounted.path,"%s",g_mount_point);
    sc_native_compare comparison={image->source,0};
    if (!result && (!context.files || sc_walk_all_files(&mounted,sc_compare_native_file,&comparison) || comparison.checked!=context.files)) result=-1;
    if (unmount_save()<0) result=-1;
    return result;
}
static void sc_retarget_native(int sock,const char *body,const char *uid,const char *source,int commit,char *iobuf) {
    (void)body;
    char error[768]={0},root[1400]={0};unsigned count=0,skipped=0;int success=0;
    sc_retarget_image *images=calloc(256,sizeof *images);
    if (!images) {sc_restore_error(sock,"Out of memory");return;}
    if (cmp_cloud_running() || g_mounted || !sc_retarget_pair_allowed()) {
        snprintf(error,sizeof error,"Wait for the active operation or choose a validated edition");goto done;
    }
    scan_saves();
    if (commit) {
        mkdir(SC_RETARGET_HISTORY_ROOT,0700);
        snprintf(root,sizeof root,"%s/recovery-XXXXXX",SC_RETARGET_HISTORY_ROOT);
    } else snprintf(root,sizeof root,"%s/check-edition-XXXXXX",recovery.root);
    if (!mkdtemp(root)) {snprintf(error,sizeof error,"Cannot create the private recovery staging folder");goto done;}
    for (unsigned i=0;i<recovery.count;i++) {
        sc_restore_item *item=&recovery.items[i];
        if (item->kind!='N') {snprintf(error,sizeof error,"Mixed native/port recovery requires separate backups");goto done;}
        if (strcmp(item->uid,source)) continue;
        if (sc_native_backup_filename(item->name)) {skipped++;continue;}
        sc_retarget_image *image=&images[count];
        snprintf(image->name,sizeof image->name,"%s",item->name);
        snprintf(image->source,sizeof image->source,"%s/%s",recovery.root,item->prefix);
        struct stat info;
        if (lstat(image->source,&info) || !S_ISDIR(info.st_mode)) {
            snprintf(error,sizeof error,"Missing or invalid game-data folder %.256s",item->name);goto done;
        }
        int matches=0;
        for (int j=0;j<g_save_count;j++) {
            save_entry_t *entry=&g_saves[j];
            if (!entry->is_usb && entry->is_ps4==item->ps4 && !strcmp(entry->title_id,recovery.target_title) &&
                !strcmp(entry->user_id,uid) && !strcmp(entry->save_name,item->name)) {
                snprintf(image->original,sizeof image->original,"%s",entry->path);matches++;
            }
        }
        if (matches!=1) {
            snprintf(error,sizeof error,"Create the missing slot %.256s in the installed game, close the game and retry; no saves were installed",item->name);goto done;
        }
        for (unsigned j=0;j<count;j++) if (!strcmp(images[j].original,image->original)) {
            snprintf(error,sizeof error,"Duplicate destination in the backup; no saves were installed");goto done;
        }
        snprintf(image->old_image,sizeof image->old_image,"%s/%s.original",root,item->name);
        snprintf(image->new_image,sizeof image->new_image,"%s/%s.recovered",root,item->name);
        if (item->ps4) {
            if (strncmp(item->name,"sdimg_",6)) {snprintf(error,sizeof error,"Unsupported native save filename; originals were preserved");goto done;}
            char key_source[1800],key_copy[1800];snprintf(key_source,sizeof key_source,"%s",image->original);
            char *slash=strrchr(key_source,'/');if (!slash) goto done;slash[1]=0;
            size_t n=strlen(key_source);snprintf(key_source+n,sizeof key_source-n,"%s.bin",item->name+6);
            snprintf(key_copy,sizeof key_copy,"%s/%s.recovered.bin",root,item->name+6);
            /* Use the existing target container's unchanged companion file with
               the established mount API. It is never installed or modified. */
            if (copy_file(key_source,key_copy) || !sc_files_equal(key_source,key_copy)) {
                snprintf(error,sizeof error,"Cannot preserve the native companion file; originals were preserved");goto done;
            }
        }
        if (copy_file(image->original,image->old_image) || !sc_files_equal(image->original,image->old_image) ||
            copy_file(image->old_image,image->new_image) ||
            sc_retarget_check_image(image,1) || sc_retarget_check_image(image,0)) {
            snprintf(error,sizeof error,"The editions have incompatible data-file layouts or staging verification failed; originals were preserved");goto done;
        }
        count++;
    }
    if (!count) {snprintf(error,sizeof error,"No active game save matched the selected source profile");goto done;}
    if (!commit) {success=1;goto done;}
    if (sc_before_restore_title(recovery.target_title,iobuf,error,sizeof error)) goto done;
    /* Recheck after backup export, and prepare every sibling before the first swap. */
    for (unsigned i=0;i<count;i++) {
        sc_retarget_image *image=&images[i];struct stat info;
        snprintf(image->next,sizeof image->next,"%s.savecloud-new-%s",image->original,recovery.token);
        snprintf(image->previous,sizeof image->previous,"%s.savecloud-old-%s",image->original,recovery.token);
        if (!sc_files_equal(image->original,image->old_image) || lstat(image->original,&info) ||
            copy_file(image->new_image,image->next) || chown(image->next,info.st_uid,info.st_gid) || chmod(image->next,info.st_mode&0777) ||
            !sc_files_equal(image->new_image,image->next)) {
            snprintf(error,sizeof error,"The current save changed or a replacement could not be verified; no saves were installed");goto done;
        }
    }
    if (sc_retarget_journal(root,"prepared",uid,count)) {snprintf(error,sizeof error,"Cannot persist the recovery journal");goto done;}
    for (unsigned i=0;i<count;i++) {
        sc_retarget_image *image=&images[i];
        if (rename(image->original,image->previous)) goto rollback;
        image->displaced=1;
        if (rename(image->next,image->original)) goto rollback;
        image->installed=1;
        if (!sc_files_equal(image->new_image,image->original)) goto rollback;
    }
    sync();
    if (sc_retarget_journal(root,"complete",uid,count)) goto rollback;
    for (unsigned i=0;i<count;i++) unlink(images[i].previous);
    recovery.token[0]=0;scan_saves();success=1;goto done;
rollback:
    {
        int rollback_failed=0;
        for (unsigned n=count;n>0;n--) {
            sc_retarget_image *image=&images[n-1];
            if (image->displaced && rename(image->previous,image->original)) rollback_failed=1;
        }
        sync();sc_retarget_journal(root,rollback_failed ? "rollback_required" : "rolled_back",uid,count);
        snprintf(error,sizeof error,rollback_failed ? "Recovery stopped; manual rollback required. Original images and ZIP are preserved in retarget-history and backups" :
            "Recovery stopped; all original saves were put back. The earlier backup was preserved");
    }
done:
    if (g_mounted && unmount_save()<0) {success=0;snprintf(error,sizeof error,"Could not close the staged save; original images were retained");}
    for (unsigned i=0;i<count;i++) if (images[i].next[0]) unlink(images[i].next);
    if (!commit && root[0] && !g_mounted) {delete_recursive(root);rmdir(root);}
    free(images);
    if (!success) {sc_restore_error(sock,error[0] ? error : "Edition recovery failed before installation");return;}
    char json[512];snprintf(json,sizeof json,"{\"ok\":true,\"native_images_verified\":%u,\"restored\":%u,\"installed\":%s,\"previous_backup_preserved\":%s,\"source_title\":\"%s\",\"target_title\":\"%s\",\"metadata_replaced\":false,\"system_backups_skipped\":%u}",
        count,commit ? count : 0,commit ? "true" : "false",commit ? "true" : "false",recovery.title,recovery.target_title,skipped);
    http_json(sock,json);
}
