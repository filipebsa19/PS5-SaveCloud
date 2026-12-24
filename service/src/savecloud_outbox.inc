#define SC_OUTBOX "/data/savecloud/outbox"
#include "savecloud_changes.inc"
static int sc_queue_drive(const char *stage,const char *name,char *queued,size_t cap,char *error,size_t error_cap) {
    if (!sc_relative_path(name) || strchr(name,'/')) return -1;
    mkdir(SC_OUTBOX,0700);snprintf(queued,cap,"%s/%s",SC_OUTBOX,name);
    return cloud_copy_file_atomic(stage,queued,error,error_cap);
}
static void *sc_outbox_thread(void *unused) {
    (void)unused;
    while (!garlic_lifecycle_stopping()) {
        cloud_config_t cfg;char error[256],status[256];
        sc_drive_status(status,sizeof status);
        if (!cmp_cloud_running() && !cloud_load_config(&cfg,error,sizeof error) && cfg.targets.drive_enabled &&
            json_get_bool_default(status,"authorized",0)) {
            DIR *dir=opendir(SC_OUTBOX);struct dirent *entry;
            while (dir && !garlic_lifecycle_stopping() && (entry=readdir(dir))) {
                size_t n=strlen(entry->d_name);
                if (n<20 || strcmp(entry->d_name+n-4,".zip") || !sc_relative_path(entry->d_name)) continue;
                const char *p=strchr(entry->d_name,'_');
                if (!p || strlen(++p)<10 || p[9]!='_' || strspn(p,"ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=4 ||
                    strspn(p+4,"0123456789")!=5) continue;
                char title[16]={0},path[MAX_PATH_LEN],result[512];memcpy(title,p,9);
                snprintf(path,sizeof path,"%s/%s",SC_OUTBOX,entry->d_name);
                if (!sc_drive_upload(path,entry->d_name,title,result,sizeof result)) {sc_note_uploaded(title,entry->d_name,result,path,NULL);unlink(path);}
                break;
            }
            if (dir) closedir(dir);
        }
        if (garlic_lifecycle_pause(30)) break;
    }
    return NULL;
}
static void sc_start_outbox(void) {
    pthread_t thread;pthread_attr_t attr;pthread_attr_init(&attr);pthread_attr_setstacksize(&attr,2*1024*1024);
    if (!pthread_create(&thread,&attr,sc_outbox_thread,NULL)) pthread_detach(thread);
    pthread_attr_destroy(&attr);
}
