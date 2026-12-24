static int sc_mounted_usb(const char *root,struct statfs *information) {
    struct statfs info;
    if (strlen(root)!=9 || strncmp(root,"/mnt/usb",8) || root[8]<'0' || root[8]>'7') return 0;
    if (statfs(root,&info) || strcmp(info.f_mntonname,root) || !info.f_blocks || (info.f_flags&MNT_RDONLY)) return 0;
    if (information) *information=info;
    return 1;
}
static int sc_external_ready(const char *folder) {
    if (!folder || strncmp(folder,"/mnt/usb",8) || strlen(folder)<10 || folder[9]!='/') return 0;
    char root[10];memcpy(root,folder,9);root[9]=0;
    return sc_mounted_usb(root,NULL) && sc_relative_path(folder+10);
}
static int sc_external_id(const char *path,char id[33]) {
    FILE *file=fopen(path,"r");if (!file) return -1;
    size_t n=fread(id,1,32,file);fclose(file);id[n]=0;
    if (n!=32) return -1;
    for (size_t i=0;i<n;i++) if (!isxdigit((unsigned char)id[i])) return -1;
    return 0;
}
static int sc_remember_external(const char *folder) {
    if (!sc_external_ready(folder)) return -1;
    char root[MAX_PATH_LEN],marker[MAX_PATH_LEN],id[33];snprintf(root,sizeof root,"%s",folder);
    char *end=strrchr(root,'/');if (!end || strcmp(end,"/backups")) return -1;*end=0;recursive_mkdir(root);
    snprintf(marker,sizeof marker,"%s/device.id",root);
    if (sc_external_id(marker,id)) {
        uint8_t bytes[16];arc4random_buf(bytes,sizeof bytes);
        for (int i=0;i<16;i++) snprintf(id+i*2,3,"%02x",bytes[i]);
        FILE *file=fopen(marker,"w");if (!file) return -1;
        int okay=fwrite(id,1,32,file)==32 && !fflush(file) && !fsync(fileno(file));if (fclose(file)) okay=0;if (!okay) return -1;
    }
    FILE *file=fopen("/data/savecloud/external.id.new","w");if (!file) return -1;
    fchmod(fileno(file),0600);int okay=fwrite(id,1,32,file)==32 && !fflush(file) && !fsync(fileno(file));
    if (fclose(file)) okay=0;
    return okay ? rename("/data/savecloud/external.id.new","/data/savecloud/external.id") : -1;
}
static void sc_resolve_external(cloud_config_t *cfg) {
    char expected[33];if (!cfg->targets.usb.enabled || sc_external_id("/data/savecloud/external.id",expected)) return;
    for (int i=0;i<8;i++) {
        char root[16],marker[128],actual[33];snprintf(root,sizeof root,"/mnt/usb%d",i);
        snprintf(marker,sizeof marker,"%s/PS5-SaveCloud/device.id",root);
        if (sc_mounted_usb(root,NULL) && !sc_external_id(marker,actual) && !strcmp(actual,expected)) {
            snprintf(cfg->targets.usb.path,sizeof cfg->targets.usb.path,"%s/PS5-SaveCloud/backups",root);return;
        }
    }
    cfg->targets.usb.path[0]=0;
}
static int sc_disk_connected(const cloud_config_t *cfg) {
    return cfg->targets.usb.enabled && sc_external_ready(cfg->targets.usb.path);
}
static int sc_drive_only(const cloud_config_t *cfg) {
    return cfg->targets.drive_enabled && !strcmp(cfg->drive.mode,"direct") && !sc_disk_connected(cfg);
}
static void sc_send_devices(int sock) {
    char json[4096];size_t used=(size_t)snprintf(json,sizeof json,"{\"devices\":[");int count=0;
    for (int i=0;i<8;i++) {
        char root[16];snprintf(root,sizeof root,"/mnt/usb%d",i);struct statfs info;
        if (!sc_mounted_usb(root,&info)) continue;
        char marker[128],identity[33];snprintf(marker,sizeof marker,"%s/PS5-SaveCloud/device.id",root);
        int known=!sc_external_id(marker,identity);
        used+=(size_t)snprintf(json+used,sizeof json-used,"%s{\"root\":\"%s\",\"has_savecloud\":%s,\"bytes\":%llu,\"free\":%llu}",count++ ? "," : "",root,known ? "true" : "false",
            (unsigned long long)info.f_blocks*(unsigned long long)info.f_bsize,
            (unsigned long long)info.f_bavail*(unsigned long long)info.f_bsize);
    }
    snprintf(json+used,sizeof json-used,"]}");http_json(sock,json);
}
static int sc_external_recovery_kit(const char *folder,char *error,size_t cap) {
    if (!sc_external_ready(folder)) return -1;
    char root[MAX_PATH_LEN],destination[MAX_PATH_LEN];snprintf(root,sizeof root,"%s",folder);
    char *end=strrchr(root,'/');if (!end || strcmp(end,"/backups")) return -1;*end=0;
    snprintf(destination,sizeof destination,"%s/ps5-savecloud.elf",root);
    struct stat payload_info;
    /* A freshly reinstalled native app starts its bundled payload directly.
       Absence of a loose /data ELF must not prevent saving the actual backups. */
    if (!stat("/data/ps5-savecloud.elf",&payload_info) && !sc_files_equal("/data/ps5-savecloud.elf",destination) &&
        cloud_copy_file_atomic("/data/ps5-savecloud.elf",destination,error,cap)) return -1;
    struct stat info;
    if (!stat("/data/savecloud/sources.tsv",&info)) {
        snprintf(destination,sizeof destination,"%s/sources.tsv",root);
        if (cloud_copy_file_atomic("/data/savecloud/sources.tsv",destination,error,cap)) return -1;
    }
    snprintf(destination,sizeof destination,"%s/RECUPERAR-SAVES.txt",root);
    FILE *file=fopen(destination,"w");if (!file) return -1;
    fputs("PS5 SaveCloud - Recuperacao\n\n1. Mantenha este disco e a pasta backups preservados durante o reset.\n2. Depois do reset, reinstale homebrews e os jogos usando firmware compativel.\n3. Abra ps5-savecloud.elf pelo seu carregador de payloads.\n4. No celular, acesse http://IP-DO-PS5:8083 e escolha Restaurar saves.\n5. Selecione o backup externo, verifique-o e escolha o perfil antigo e o novo.\n6. Para jogos nativos, prepare o perfil local com Account ID e um save inicial do jogo, se necessario. Nenhum login na PSN e feito pelo SaveCloud.\n7. Use Testar recuperacao sem instalar antes de Restaurar.\n\nOs backups incluem imagens nativas, exportacoes descriptografadas e mapas de origem. A recuperacao nativa foi testada em copias no console original; um reset real ou outro console nao foi validado. As credenciais do Google nao sao copiadas para este disco: autorize novamente o Drive se precisar.\n",file);
    int okay=!fflush(file) && !fsync(fileno(file));if (fclose(file)) okay=0;
    return okay ? 0 : -1;
}
