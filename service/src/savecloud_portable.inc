/* Included after the file collector so private native exports join the same archive. */
static int sc_export_native_title(const char *title,sc_collect_context *context,char *root,size_t cap,char *error,size_t error_cap) {
    int native=0;
    for (int i=0;i<g_save_count;i++) if (!g_saves[i].is_usb && !strcmp(g_saves[i].title_id,title)) native++;
    if (!native) return 0;
    if (g_mounted) {snprintf(error,error_cap,"Finish the current mounted-save operation before backup");return -1;}
    mkdir(BACKUP_TMP_DIR,0700);snprintf(root,cap,"%s/portable-XXXXXX",BACKUP_TMP_DIR);
    if (!mkdtemp(root)) return -1;
    int result=-1;
    for (int i=0;i<g_save_count;i++) {
        save_entry_t *entry=&g_saves[i];
        if (entry->is_usb || strcmp(entry->title_id,title)) continue;
        char image_dir[MAX_PATH_LEN],image[MAX_PATH_LEN],exported[MAX_PATH_LEN];
        snprintf(image_dir,sizeof image_dir,"%s/images/%s",root,entry->user_id);recursive_mkdir(image_dir);
        snprintf(image,sizeof image,"%s/%s",image_dir,entry->save_name);
        if (copy_file(entry->path,image)) goto done;
        if (entry->is_ps4) {
            char source[MAX_PATH_LEN],key[MAX_PATH_LEN];
            snprintf(source,sizeof source,"%s",entry->path);*strrchr(source,'/')=0;
            snprintf(key,sizeof key,"%s/%s.bin",source,entry->save_name+6);
            snprintf(source,sizeof source,"%s/%s.bin",image_dir,entry->save_name+6);
            if (copy_file(key,source)) goto done;
        }
        /* Mount a disposable copy by path. unmount_save cannot copy back to an original. */
        g_local_copy[0]=0;
        if (mount_by_path(image)<0) goto done;
        snprintf(g_encrypted_name,sizeof g_encrypted_name,"%s",entry->save_name);
        snprintf(exported,sizeof exported,"%s/exports/%s/%s",root,entry->user_id,entry->save_name);
        char parent[MAX_PATH_LEN];snprintf(parent,sizeof parent,"%s/exports/%s",root,entry->user_id);recursive_mkdir(parent);
        if (sc_copy_tree(g_mount_point,exported) || chives_write_export(image,g_mount_point,exported)) goto done;
        char sfo[MAX_PATH_LEN];snprintf(sfo,sizeof sfo,"%s/sce_sys/param.sfo",exported);
        if (ps5param_cached_for_mount(g_mount_point) &&
            install_sfo_file(sfo,ps5param_cache_data(),ps5param_cache_size())) goto done;
        sfo_info_t metadata;
        if (parse_sfo(sfo,&metadata) || strcmp(metadata.title_id,title) || !metadata.dir_name[0]) goto done;
        if (unmount_save()<0) goto done;
        char prefix[512];snprintf(prefix,sizeof prefix,"%s/portable/%s/%s",title,entry->user_id,entry->save_name);
        sc_source source={0};snprintf(source.title_id,sizeof source.title_id,"%s",title);snprintf(source.path,sizeof source.path,"%s",exported);
        context->archive_prefix=prefix;
        if (sc_walk_all_files(&source,sc_collect_file,context)) {context->archive_prefix=NULL;goto done;}
        context->archive_prefix=NULL;
    }
    result=0;
done:
    context->archive_prefix=NULL;
    if (g_mounted) unmount_save();
    if (result) {
        snprintf(error,error_cap,"Cannot create the complete portable native-save export; existing saves were preserved");
        delete_recursive(root);rmdir(root);root[0]=0;
    }
    return result;
}
