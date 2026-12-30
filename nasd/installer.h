/* Private live-image protocol. The only client is the post-setuid HTTP
 * process. Revalidate every field here even if the client is compromised.
 * The root side starts in /run and never opens HTTP-owned state. */
#include <ifaddrs.h>

enum InstallOp { LIST_DISKS=1, PLAN_INSTALL, RUN_INSTALL, INSTALL_REBOOT };
typedef struct { uint32_t op, length; } InstallFrame;
typedef struct {
    const char *helper;
    const char *(*hash)(const char *);
    bool (*reboot)(void);
} InstallOps;

static int installer_fd=-1;
static Job *install_job;
static bool install_done;

static bool live_boot(void) {
    char mode[32];
    if (run_exists("slot") || !run_read("hemlin-mode",mode,sizeof mode)) return false;
    char *s=trim(mode);
    return !strcmp(s,"live") || !strcmp(s,"install");
}

#if defined(HEMLIN_ISO) || defined(HEMLIN_INSTALLER_TEST)
static bool disk_name(const char *s) {
    if (!s || strlen(s)>31) return false;
    if (!strncmp(s,"sd",2) || !strncmp(s,"vd",2))
        return s[2] && strspn(s+2,"abcdefghijklmnopqrstuvwxyz")==strlen(s+2);
    if (strncmp(s,"nvme",4) || !isdigit((unsigned char)s[4])) return false;
    s+=4;
    s+=strspn(s,"0123456789");
    return *s=='n' && s[1] && strspn(s+1,"0123456789")==strlen(s+1);
}

static bool install_token(const char *token) {
    if (!token || strlen(token)!=16) return false;
    int fd=open("hemlin-setup-token",O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return false;
    struct stat st;
    char secret[18];
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
        (st.st_mode&0777)==0600 && read(fd,secret,sizeof secret)==17 &&
        secret[16]=='\n' && strspn(token,"0123456789abcdef")==16 &&
        same_secret(secret,token,16);
    clear_secret(secret,sizeof secret);
    close(fd);
    return ok;
}

static bool install_label(const char *s,bool domain) {
    size_t n=strlen(s);
    if (!n || n>(domain?253:63)) return false;
    size_t label=0;
    for (;*s;s++) {
        if (domain && *s=='.') {
            if (!label || s[-1]=='-') return false;
            label=0;
        } else if (++label>63 || (!isalnum((unsigned char)*s) && (*s!='-' || label==1))) return false;
    }
    return label && s[-1]!='-';
}

static bool install_network(const char *mode,const char *iface,const char *addr,
                            const char *gateway,const char *dns) {
    if (!strcmp(mode,"dhcp")) return !*iface && !*addr && !*gateway && !*dns;
    if (strcmp(mode,"static") || !valid_name(iface,false) || strlen(iface)>15 ||
        !strcmp(iface,"lo") || strlen(addr)>18) return false;
    char path[64],ip[20];
    snprintf(path,sizeof path,"/sys/class/net/%s",iface);
    if (access(path,F_OK)) return false;
    strcpy(ip,addr);
    char *slash=strchr(ip,'/');
    if (!slash) return false;
    *slash++=0;
    if (*slash=='0' || strlen(slash)>2 || strspn(slash,"0123456789")!=strlen(slash) ||
        atoi(slash)<1 || atoi(slash)>30) return false;
    struct in_addr a,g,d;
    if (inet_pton(AF_INET,ip,&a)!=1 || inet_pton(AF_INET,gateway,&g)!=1 ||
        inet_pton(AF_INET,dns,&d)!=1 || !d.s_addr) return false;
    uint32_t mask=UINT32_MAX<<(32-atoi(slash)), x=ntohl(a.s_addr), y=ntohl(g.s_addr);
    return (y>>24)>0 && (y>>24)!=127 && (y>>24)<224 &&
        (x&mask)==(y&mask) && x!=y && (x&~mask) && (y&~mask) &&
        (x&~mask)!=~mask && (y&~mask)!=~mask && (x>>24)!=127 && (x>>24)>0 && (x>>24)<224;
}

/* Fixed, newline-delimited data for stdin. No password or token is passed
 * in argv, environment, job output or on disk. */
static bool install_seed(const JV *j,const InstallOps *ops,JBuf *seed) {
    const char *disk=jv_str(j,"disk"), *host=jv_str(j,"hostname"), *zone=jv_str(j,"timezone"),
        *ntp=jv_str(j,"ntp"), *user=jv_str(j,"username"), *pw=jv_str(j,"password"),
        *key=jv_str(j,"ssh"), *mode=jv_str(j,"network"), *iface=jv_str(j,"interface"),
        *addr=jv_str(j,"address"), *gw=jv_str(j,"gateway"), *dns=jv_str(j,"dns");
    if (!key) key="";
    if (!iface) iface="";
    if (!addr) addr="";
    if (!gw) gw="";
    if (!dns) dns="";
    if (!host || !zone || !ntp || !user || !pw || !mode ||
        !jv_str(j,"confirm") || strcmp(disk,jv_str(j,"confirm")) ||
        !install_label(host,false) || !install_label(ntp,true) ||
        !valid_name(user,false) || !strcmp(user,"root") || !strcmp(user,"nobody") ||
        strlen(pw)<12 || strlen(pw)>128 || strspn(pw," ")==strlen(pw) ||
        !install_network(mode,iface,addr,gw,dns)) return false;
    char tz[160];
    if (!*zone || *zone=='/' || strlen(zone)>80 || strstr(zone,"//") ||
        strspn(zone,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-/")!=strlen(zone)) return false;
    snprintf(tz,sizeof tz,"/usr/share/zoneinfo/%s",zone);
    struct stat st;
    int fd=open(tz,O_RDONLY|O_CLOEXEC|O_NONBLOCK);
    char magic[4];
    if (fd<0) return false;
    bool tz_ok=!fstat(fd,&st) && S_ISREG(st.st_mode) &&
        read(fd,magic,sizeof magic)==sizeof magic && !memcmp(magic,"TZif",4);
    close(fd);
    if (!tz_ok) return false;
    if (*key) {
        const char *p=strchr(key,' ');
        if (strlen(key)>1024 || !p || (strncmp(key,"ssh-ed25519 ",12) &&
            strncmp(key,"ssh-rsa ",8) && strncmp(key,"ecdsa-sha2-nistp256 ",20))) return false;
        p++;
        size_t n=strspn(p,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=");
        if (n<32 || (p[n] && p[n]!=' ')) return false;
    }
    const char *hash=ops->hash(pw);
    if (!hash || strncmp(hash,"$y$",3) || strlen(hash)>127) return false;
    jb_add(seed,"INSTALL %s\n%s\n%s\n%s\n%s\n%s\n%s\n%s\n%s\n%s\n%s\n%s\n",
           disk,host,zone,ntp,user,hash,key,mode,iface,addr,gw,dns);
    return true;
}

static bool install_fields(const JV *j,unsigned op) {
    if (!j || j->type!=JV_OBJ) return false;
    const char *keys=op==RUN_INSTALL ?
        ",disk,diskseq,confirm,token,hostname,timezone,ntp,username,password,ssh,network,interface,address,gateway,dns," :
        op==PLAN_INSTALL ? ",disk," : op==INSTALL_REBOOT ? ",token," : ",";
    for (const JV *v=j->kid;v;v=v->next) {
        char key[32];
        if (v->type!=JV_STR || !valid_name(v->key,false) || strlen(v->key)>16 ||
            jv_get(j,v->key)!=v) return false;
        snprintf(key,sizeof key,",%s,",v->key);
        if (!strstr(keys,key)) return false;
        for (const unsigned char *p=(const unsigned char *)v->str;*p;p++)
            if (*p<32 || *p>126) return false;
    }
    const char *seq=jv_str(j,"diskseq");
    if (op==RUN_INSTALL && (!seq || !*seq || strlen(seq)>20 ||
        strspn(seq,"0123456789")!=strlen(seq))) return false;
    return op>=LIST_DISKS && op<=INSTALL_REBOOT &&
        ((op!=PLAN_INSTALL && op!=RUN_INSTALL) || disk_name(jv_str(j,"disk")));
}

static bool install_reply(int fd,unsigned status,const char *body) {
    InstallFrame frame={status,(uint32_t)strlen(body)};
    return send_bytes(fd,(char *)&frame,sizeof frame) && send_bytes(fd,body,frame.length);
}

/* Child output is untrusted (e.g. device model). Forward only known steps.
 * Continue to drain and reap the helper if HTTP disconnects mid-install. */
static bool run_install(int fd,const InstallOps *ops,const char *disk,const char *seq,const JBuf *seed) {
    int input[2],output[2];
    if (pipe(input)) return false;
    if (pipe(output)) { close(input[0]); close(input[1]); return false; }
    pid_t pid=fork();
    if (!pid) {
        close(fd);
        close(input[1]); close(output[0]);
        if (dup2(input[0],STDIN_FILENO)<0 || dup2(output[1],STDOUT_FILENO)<0) _exit(126);
        close(input[0]); close(output[1]);
        execl(ops->helper,ops->helper,"--seed",disk,seq,(char *)NULL);
        _exit(127);
    }
    close(input[0]); close(output[1]);
    bool ok=pid>0 && send_bytes(input[1],seed->buf,seed->len);
    close(input[1]);
    FILE *out=fdopen(output[0],"r");
    if (out) {
        char line[256];
        char last='0'-1;
        while (fgets(line,sizeof line,out))
            if (!strncmp(line,"HEMLIN_STEP ",12) && strlen(line)==14 &&
                line[12]>last && line[12]<='6' && line[13]=='\n') {
                last=line[12];
                (void)send_bytes(fd,line+12,1);
            }
        fclose(out);
    } else { close(output[0]); ok=false; }
    int status;
    pid_t waited;
    if (pid<=0) return false;
    do { waited=waitpid(pid,&status,0); } while (waited<0 && errno==EINTR);
    return ok && waited==pid && WIFEXITED(status) && !WEXITSTATUS(status);
}

static bool installer_dispatch(int fd,unsigned op,JV *j,const InstallOps *ops,bool *done) {
    if (!live_boot() || !install_fields(j,op)) return install_reply(fd,400,"Invalid installer request");
    if ((op==RUN_INSTALL || op==INSTALL_REBOOT) && !install_token(jv_str(j,"token")))
        return install_reply(fd,403,"Invalid setup token");
    if (op==INSTALL_REBOOT) {
        if (!*done) return install_reply(fd,409,"Installation has not completed");
        if (!ops->reboot()) return install_reply(fd,503,"Reboot failed");
        return install_reply(fd,200,"{\"rebooting\":true}");
    }
    if (*done) return install_reply(fd,409,"Installation already completed");
    const char *disk=jv_str(j,"disk");
    JBuf seed={0};
    if (op==RUN_INSTALL && !install_seed(j,ops,&seed))
        return install_reply(fd,400,"Check confirmation, account, time and network settings");
    Verb check={"installer",{(char *)ops->helper,op==LIST_DISKS?"json-disks":"json-plan",(char *)disk,NULL}};
    char *result=verb_run(&check);
    JV *plan=result?jv_parse(result):NULL;
    const JV *verified=jv_get(plan,"verified");
    const char *seq=jv_str(j,"diskseq");
    bool valid=plan && (op==LIST_DISKS ? plan->type==JV_ARR :
        verified && verified->type==JV_BOOL && verified->flag &&
        jv_str(plan,"diskseq") && (!seq || !strcmp(seq,jv_str(plan,"diskseq"))) &&
        jv_str(plan,"name") && !strcmp(disk,jv_str(plan,"name")));
    jv_free(plan);
    if (!valid || op!=RUN_INSTALL) {
        bool sent=valid ? install_reply(fd,200,result) :
            install_reply(fd,409,"Disk unavailable or media verification failed. Refresh disks.");
        free(result); clear_secret(seed.buf,seed.len); free(seed.buf);
        return sent;
    }
    free(result);
    bool sent=install_reply(fd,200,disk);
    if (sent) *done=run_install(fd,ops,disk,seq,&seed);
    clear_secret(seed.buf,seed.len);
    free(seed.buf);
    return sent && send_bytes(fd,*done?"D":"E",1);
}

static void installer_loop(int fd,const InstallOps *ops) {
    InstallFrame frame;
    char body[REQ_BUF];
    bool done=run_exists("hemlin-staged");
    while (read_exact(fd,&frame,sizeof frame) && frame.length && frame.length<sizeof body &&
           read_exact(fd,body,frame.length) && !memchr(body,0,frame.length)) {
        body[frame.length]=0;
        JV *j=jv_parse(body);
        clear_secret(body,frame.length);
        bool sent=installer_dispatch(fd,frame.op,j,ops,&done);
        jv_free(j);
        if (!sent) break;
    }
    close(fd);
}

#endif

static void installer_disconnect(void) {
    if (installer_fd>=0) close(installer_fd);
    installer_fd=-1;
    if (install_job && !strcmp(install_job->state,"running")) {
        free(install_job->output);
        job_finish(install_job,strdup("Worker disconnected. Inspect the console before retrying."),false);
    }
}

static void installer_poll(void) {
    static const char *const progress[]={
        "Verifying media and checking the full disk for existing data", "Partitioning blank disk", "Flashing and verifying A",
        "Flashing and verifying B", "Writing setup seed", "Verifying EFI", "Syncing"
    };
    if (installer_fd<0) return;
    char step;
    for (;;) {
        ssize_t n=recv(installer_fd,&step,1,MSG_DONTWAIT);
        if (n<0 && errno==EINTR) continue;
        if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK)) return;
        if (n!=1 || !install_job || strcmp(install_job->state,"running") ||
            ((step<'0' || step>'6') && step!='D' && step!='E')) { installer_disconnect(); return; }
        JBuf log={0};
        if (install_job->output) jb_add(&log,"%s\n",install_job->output);
        free(install_job->output);
        bool final=step=='D' || step=='E';
        jb_add(&log,"%s",step=='D'?"Installation verified":step=='E'?"Installation failed. Check the console.":progress[step-'0']);
        if (final) {
            install_done=step=='D';
            job_finish(install_job,log.buf,install_done);
        } else install_job->output=log.buf;
    }
}

static void installer_status(Resp *r) {
    jb_add(&r->body,"{\"worker_connected\":%s,\"setup_required\":%s,\"completed\":%s",
           installer_fd>=0?"true":"false",live_boot()&&!install_done?"true":"false",install_done?"true":"false");
    if (install_job) jb_add(&r->body,",\"job_id\":%d",install_job->id);
    boot_metadata(&r->body);
    jb_add(&r->body,",\"interfaces\":[");
    struct ifaddrs *list=NULL;
    bool first=true;
    if (live_boot() && !getifaddrs(&list)) {
        for (struct ifaddrs *i=list;i;i=i->ifa_next) {
            if (!i->ifa_addr || !strcmp(i->ifa_name,"lo")) continue;
            bool seen=false;
            for (struct ifaddrs *p=list;p!=i;p=p->ifa_next)
                if (p->ifa_addr && !strcmp(p->ifa_name,i->ifa_name)) seen=true;
            if (seen) continue;
            char addr[INET_ADDRSTRLEN]="";
            for (struct ifaddrs *p=i;p;p=p->ifa_next)
                if (p->ifa_addr && p->ifa_addr->sa_family==AF_INET && !strcmp(p->ifa_name,i->ifa_name))
                    inet_ntop(AF_INET,&((struct sockaddr_in *)p->ifa_addr)->sin_addr,addr,sizeof addr);
            jb_add(&r->body,"%s{\"name\":",first?"":",");
            jb_str(&r->body,i->ifa_name);
            jb_add(&r->body,",\"address\":\"%s\"}",addr);
            first=false;
        }
        freeifaddrs(list);
    }
    jb_add(&r->body,"]}");
}

static void installer_route(Resp *r,const char *method,const char *path,const char *body,bool csrf) {
    bool get=!strcmp(method,"GET"),post=!strcmp(method,"POST");
    if (get && !strcmp(path,"status")) { installer_status(r); return; }
    unsigned op=get && !strcmp(path,"disks") ? LIST_DISKS :
        post && !strcmp(path,"plan") ? PLAN_INSTALL :
        post && !strcmp(path,"install") ? RUN_INSTALL :
        post && !strcmp(path,"reboot") ? INSTALL_REBOOT : 0;
    if (!op) { nas_error(r,404,"Unknown installer route"); return; }
    if (!live_boot() || strcmp(hemlin_env("HEMLIN_ROLE",""),"live") || (post && !csrf)) {
        nas_error(r,403,"Live setup and same-origin HTTPS or localhost requests required"); return;
    }
    if (installer_fd<0) { nas_error(r,503,"Installer worker unavailable"); return; }
    if (install_job && !strcmp(install_job->state,"running")) { nas_error(r,409,"Installation running"); return; }
    if (get) body="{}";
    if (!*body || strlen(body)>=REQ_BUF) { nas_error(r,400,"Invalid request"); return; }
    if (op==RUN_INSTALL && (journal_failed || JOB_NEXT==INT_MAX)) { nas_error(r,503,"Jobs unavailable"); return; }
    InstallFrame request={op,(uint32_t)strlen(body)},reply;
    char *result=NULL;
    if (!send_bytes(installer_fd,(char *)&request,sizeof request) ||
        !send_bytes(installer_fd,body,request.length) || !read_exact(installer_fd,&reply,sizeof reply) ||
        reply.length>=OUT_BUF || !(result=malloc(reply.length+1)) ||
        !read_exact(installer_fd,result,reply.length)) {
        free(result);
        installer_disconnect();
        nas_error(r,503,"Installer worker disconnected");
        return;
    }
    result[reply.length]=0;
    if (reply.op!=200) nas_error(r,reply.op,result);
    else if (op==RUN_INSTALL) {
        install_job=begin_job(r,"run_install",result);
        if (install_job) job_reply(r,install_job);
    } else jb_add(&r->body,"%s",result);
    free(result);
}

#if defined(__linux__) && defined(HEMLIN_ISO)
static const char *seed_hash(const char *pw) {
    char salt[CRYPT_GENSALT_OUTPUT_SIZE];
    if (!crypt_gensalt_rn("$y$",0,NULL,0,salt,sizeof salt)) return NULL;
    return crypt(pw,salt);
}

static bool install_reboot(void) {
    Verb reboot={"reboot",{"/sbin/reboot",NULL}};
    char *out=verb_run(&reboot);
    bool ok=out!=NULL;
    free(out);
    return ok;
}

/* Only the ISO entry point calls this, before opening a listen socket. */
uint8_t hemlin_srv_installer(void) {
    if (getuid() || geteuid() || unsetenv("HEMLIN_RUN_DIR") ||
        strcmp(hemlin_env("HEMLIN_ROLE",""),"live") || !live_boot()) return 1;
    struct passwd *pw=getpwnam("nobody");
    if (!pw || !pw->pw_uid || !pw->pw_gid) return 1;
    uid_t uid=pw->pw_uid;
    gid_t gid=pw->pw_gid;
    int pair[2];
    if (socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair)) return 1;
    signal(SIGPIPE,SIG_IGN);
    pid_t pid=fork();
    if (!pid) {
        close(pair[0]);
        if (chdir("/run") || setenv("PATH","/usr/sbin:/usr/bin:/sbin:/bin",1)) _exit(1);
        umask(077);
        const InstallOps ops={"/usr/bin/hemlin-install",seed_hash,install_reboot};
        installer_loop(pair[1],&ops);
        _exit(0);
    }
    close(pair[1]);
    if (pid<0 || setgroups(0,NULL) || setgid(gid) || setuid(uid) ||
        getuid()!=uid || geteuid()!=uid || getgid()!=gid || getegid()!=gid ||
        prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)) { close(pair[0]); return 1; }
    installer_fd=pair[0];
    install_done=run_exists("hemlin-staged");
    return 0;
}
#endif
