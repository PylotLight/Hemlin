#define HEMLIN_INSTALLER_TEST
#define crypt fixture_crypt
char *fixture_crypt(const char *,const char *);
#include "../nasd/hemlin_host.c"
#include <assert.h>

char *fixture_crypt(const char *pw,const char *hash) {
    return !strcmp(pw,"fixture password") ? (char *)hash : NULL;
}

/* The test binary also stands in for lsblk and the Phase-2 write verbs on
 * a private PATH (symlinked per tool name by the tools' test host verb). */
static int fixture(int argc, char **argv) {
    assert(argc == 6 && !strcmp(argv[1], "-P") && !strcmp(argv[2], "-b"));
    assert(!strcmp(argv[5], "NAME,SIZE,TYPE,MOUNTPOINT,TRAN,MODEL,PKNAME,RO"));
    const char *mode = getenv("FIXTURE");
    if (mode && !strcmp(mode, "replay")) {
        int ch;
        while ((ch = getchar()) != EOF) putchar(ch);
        return ferror(stdin) || ferror(stdout);
    }
    if (!strcmp(mode, "fail")) return 2;
    if (!strcmp(mode, "empty")) return 0;
    if (!strcmp(mode, "freedisk")) {
        /* Two unmounted whole disks: one writable, one read-only. Neither
         * is "free" on evidence alone — that is the point. */
        puts("NAME=\"vdb\" SIZE=\"1099511627776\" TYPE=\"disk\" MOUNTPOINT=\"\" TRAN=\"sata\" MODEL=\"Spinny\" PKNAME=\"\" RO=\"0\"");
        puts("NAME=\"vdc\" SIZE=\"549755813888\" TYPE=\"disk\" MOUNTPOINT=\"\" TRAN=\"usb\" MODEL=\"Stick\" PKNAME=\"\" RO=\"1\"");
        return 0;
    }
    puts("NAME=\"vda\" SIZE=\"8589934592\" TYPE=\"disk\" MOUNTPOINT=\"\" TRAN=\"\" MODEL=\"VM disk\" PKNAME=\"\" RO=\"0\"");
    if (!strcmp(mode, "nul")) putchar(0);
    if (!strcmp(mode, "blank")) puts("");
    const char *size = !strcmp(mode, "invalid") ? "bad" :
                       !strcmp(mode, "overflow") ? "18446744073709551616" : "4096";
    printf("NAME=\"vda1\" SIZE=\"%s\" TYPE=\"part\" ", size);
    if (strcmp(mode, "missing")) printf("MOUNTPOINT=\"/\" ");
    printf("TRAN=\"\" MODEL=\"\" PKNAME=\"vda\" RO=\"%s", !strcmp(mode, "unknown") ? "?" : "1");
    if (strcmp(mode, "quote")) putchar('"');
    if (!strcmp(mode, "extra")) printf(" RO=\"0\"");
    if (strcmp(mode, "truncated")) putchar('\n');
    return 0;
}

static const char *tool_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* Write-verb stand-ins record their argv array so tests assert exactly what
 * the allowlist executed. losetup --show answers with a loop device. */
static void record(const char *tool, int argc, char **argv) {
    const char *log = getenv("HEMLIN_FIXTURE_LOG");
    if (!log || !*log) return;
    FILE *f = fopen(log, "a");
    if (!f) return;
    fprintf(f, "%s", tool);
    for (int i = 1; i < argc; i++) fprintf(f, " %s", argv[i]);
    fputc('\n', f);
    fclose(f);
}

static void reset_log(void) {
    const char *log = getenv("HEMLIN_FIXTURE_LOG");
    if (log && *log) {
        FILE *f = fopen(log, "w");
        if (f) fclose(f);
    }
}

static char *read_log(void) {
    const char *log = getenv("HEMLIN_FIXTURE_LOG");
    if (!log || !*log) return strdup("");
    FILE *f = fopen(log, "r");
    if (!f) return strdup("");
    static char buf[65536];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

static int count_in_log(const char *needle) {
    char *log = read_log();
    int n = 0;
    for (const char *p = log; (p = strstr(p, needle)) != NULL; p += strlen(needle)) n++;
    return n;
}

static void check(const char *request, const char *status, const char *body) {
    FILE *response = tmpfile();
    assert(response);
    handle_client(dup(fileno(response)), request, strlen(request));
    rewind(response);
    char buf[16384];
    size_t n = fread(buf, 1, sizeof(buf)-1, response);
    assert(n > 0);
    buf[n] = 0;
    fclose(response);
    if (!strstr(buf, status) || !strstr(buf, body)) {
        fprintf(stderr, "check failed for %s\nexpected: %s / %s\ngot:\n%s\n",
                request, status, body, buf);
    }
    assert(strstr(buf, status) && strstr(buf, body));
    if (!strcmp(status, "503")) assert(!strstr(buf, "\"devices\""));
}

/* Compare binary assets in full, including embedded zero bytes. */
static void check_asset(const char *prefix, const char *mime) {
    const char *url = strstr(WEB_HTML, prefix);
    assert(url);
    size_t len = strcspn(url, "\"");
    assert(len < 128);
    char request[192], path[768], header[256];
    snprintf(request, sizeof request, "GET %.*s HTTP/1.1\r\n\r\n", (int)len, url);
    snprintf(path, sizeof path, "%s%.*s", WEB_ROOT, (int)len - 7, url + 7);
    FILE *expected = fopen(path, "rb"), *response = tmpfile();
    assert(expected && response);
    handle_client(dup(fileno(response)), request, strlen(request));
    rewind(response);
    assert(fgets(header, sizeof header, response) && strstr(header, "200 OK"));
    assert(fgets(header, sizeof header, response) && strstr(header, mime));
    while (fgets(header, sizeof header, response) && strcmp(header, "\r\n")) {}
    int ch;
    while ((ch = fgetc(expected)) != EOF) assert(fgetc(response) == ch);
    assert(ftell(expected) > 0 && fgetc(response) == EOF);
    fclose(expected);
    fclose(response);
}

#define JOB(v) "POST /api/jobs HTTP/1.1\r\n\r\n{\"verb\":\"" v "\"}"
#define TEST_TOKEN "fixture0000000000000000000000000000"
#define ACTION(op,name,arg) "POST /api/nas/action HTTP/1.1\r\nAuthorization: Bearer " TEST_TOKEN \
    "\r\n\r\n{\"action\":\"" op "\",\"target\":\"" name "\",\"value\":\"" arg "\"}"

static void history_fixture(const char *dir) {
    Devices a={0},b={0};
    FILE *net=tmpfile();
    assert(net);
    fputs("Inter-| Receive | Transmit\n lo: 9000 0 0 0 0 0 0 0 9000\n eth0: 100 0 0 0 0 0 0 0 200\n",net);
    rewind(net);
    assert(read_counters(net,false,&a,NULL) && a.count==1);
    fclose(net);
    b=a;
    b.row[0].a+=3000;
    b.row[0].b+=1000;
    long long rate[3];
    assert(rates(&a,&b,2000,false,rate) && rate[0]==1500 && rate[1]==500);
    assert(!rates(&b,&a,2000,false,rate));
    strcpy(b.row[0].name,"eth1");
    assert(!rates(&a,&b,2000,false,rate));

    char path[640];
    snprintf(path,sizeof path,"%s/sda",dir);
    assert(!mkdir(path,0700));
    snprintf(path,sizeof path,"%s/sda/device",dir);
    assert(!mkdir(path,0700));
    FILE *disk=tmpfile();
    assert(disk);
    fputs("8 0 sda 1 0 100 0 2 0 300 0 0 0 0\n8 1 sda1 1 0 100 0 2 0 300 0 0 0 0\n",disk);
    rewind(disk);
    a=(Devices){0};
    assert(read_counters(disk,true,&a,dir) && a.count==1 && a.row[0].ops==3);
    fclose(disk);
    b=a;
    b.row[0].a+=20;
    b.row[0].b+=40;
    b.row[0].ops+=6;
    assert(rates(&a,&b,2000,true,rate));
    assert(rate[0]==5120 && rate[1]==10240 && rate[2]==3);
    assert(!rmdir(path));
    snprintf(path,sizeof path,"%s/sda",dir);
    assert(!rmdir(path));
    for (int i=1;i<=365;i++)
        history_append((Sample){.value={[STAMP]=i*10000,[DISK_READ]=rate[0],[ARC]=-1}});
    history_save();
    history_count=0;
    history_load();
    assert(history_count==360 && history[0].value[STAMP]==60000 && history[359].value[ARC]==-1);
    check("GET /api/nas/history HTTP/1.1\r\n\r\n","200 OK","\"read\":5120");
    snprintf(path,sizeof path,"%s/metrics.json",dir);
    assert(!unlink(path));
    history_count=0;
}

static void generation_fixture(const char *dir) {
    const char *get = "GET /api/generations HTTP/1.1\r\n\r\n";
    const char *unknown = "\"active\":null,\"role\":null,\"trial\":null,\"previous\":null";
    char *base = realpath(dir, NULL);
    assert(base);
    char file[PATH_MAX], root[PATH_MAX], alias[PATH_MAX], through_link[PATH_MAX];
    snprintf(file, sizeof file, "%s/selection", base);
    snprintf(root, sizeof root, "%s/generations", base);
    snprintf(alias, sizeof alias, "%s/link", base);
    snprintf(through_link, sizeof through_link, "%s/link/selection", base);
    free(base);
    setenv("HEMLIN_SELECTION_FILE", file, 1);
    setenv("HEMLIN_GENERATIONS_DIR", root, 1);
    check(get, "200 OK", unknown);
    check(get, "200 OK", "\"available\":null");
    check("POST /api/generations HTTP/1.1\r\n\r\n", "404", "not found");
    assert(!mkdir(root, 0700));
    check(get, "200 OK", "\"available\":[]");
    int fd = open(root, O_RDONLY | O_DIRECTORY);
    const char *a = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    const char *b = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
    const char *c = "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc";
    const char *upper = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
    assert(fd >= 0 && !mkdirat(fd, b, 0700) && !mkdirat(fd, a, 0700));
    assert(!mkdirat(fd, ".stage", 0700) && !mkdirat(fd, "abc", 0700));
    assert(!symlinkat(a, fd, c));
    FILE *f = fopen(file, "w");
    assert(f && fprintf(f, "%s reference true %s\n", b, a) > 0 && !fclose(f));
    char expected[512];
    snprintf(expected, sizeof expected, "{\"active\":\"%s\",\"role\":\"reference\",\"trial\":true,"
             "\"previous\":\"%s\",\"available\":[\"%s\",\"%s\"]}", b, a, a, b);
    check(get, "200 OK", expected);
    f = fopen(file, "w");
    assert(f && fprintf(f, "%s runtime false\n", a) > 0 && !fclose(f));
    check(get, "200 OK", "\"role\":\"runtime\",\"trial\":false,\"previous\":null");
    assert(!symlink(file, alias));
    setenv("HEMLIN_SELECTION_FILE", alias, 1);
    check(get, "200 OK", unknown);
    assert(!unlink(alias) && !symlink(root, alias));
    setenv("HEMLIN_GENERATIONS_DIR", alias, 1);
    check(get, "200 OK", "\"available\":null");
    assert(!unlink(alias) && !symlink(".", alias));
    setenv("HEMLIN_SELECTION_FILE", through_link, 1);
    check(get, "200 OK", unknown);
    setenv("HEMLIN_SELECTION_FILE", file, 1);
    const char *bad[] = {"secret true", "reference 1", "runtime false secret", "runtime false\nsecret"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        f = fopen(file, "w");
        assert(f && fprintf(f, "%s %s", a, bad[i]) > 0 && !fclose(f));
        check(get, "200 OK", unknown);
    }
    f = fopen(file, "w");
    assert(f && fprintf(f, "%s runtime true%csecret", a, 0) > 0 && !fclose(f));
    check(get, "200 OK", unknown);
    f = fopen(file, "w");
    assert(f && fprintf(f, "%s runtime true\n", upper) > 0 && !fclose(f));
    check(get, "200 OK", unknown);
    unsetenv("HEMLIN_SELECTION_FILE");
    unsetenv("HEMLIN_GENERATIONS_DIR");
    assert(!unlink(alias) && !unlink(file) && !unlinkat(fd, c, 0));
    assert(!unlinkat(fd, a, AT_REMOVEDIR) && !unlinkat(fd, b, AT_REMOVEDIR));
    assert(!unlinkat(fd, ".stage", AT_REMOVEDIR) && !unlinkat(fd, "abc", AT_REMOVEDIR));
    assert(!close(fd) && !rmdir(root));
}

#define LOCAL_HEADERS "Host: localhost:18199\r\nOrigin: http://localhost:18199\r\nX-Hemlin: 1\r\n\r\n"

static void session_fixture(const char *dir) {
    char path[600],req[1024],cookie[128],code[7];
    snprintf(path,sizeof path,"%s/operators",dir);
    FILE *f=fopen(path,"w");
    assert(f && !fchmod(fileno(f),0600));
    fputs("alex:admin:" TEST_TOKEN ":GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ\n"
          "sam:viewer:" TEST_TOKEN "2:ABCDEFGHIJKLMNOPQRSTUVWXYZ234567\n"
          "lee:admin:" TEST_TOKEN "3:ABCDEFGHIJKLMNOPQRSTUVWXYZ234566\n",f);
    fclose(f);
    setenv("HEMLIN_OPERATORS_FILE",path,1);
    assert(load_operators() && noperators==3);
    assert(totp(operators[0].key,1,code) && !strcmp(code,"287082"));
    check("GET /api/system HTTP/1.1\r\n\r\n","401","Sign in");
    check("GET /api/generations HTTP/1.1\r\n\r\n","401","Sign in");
    check("GET /api/health HTTP/1.1\r\n\r\n","200 OK","hemlin");
    check(ACTION("scrub","tank",""),"403","same-origin");
    for (int i=0;i<3;i++) {
        Operator *op=&operators[i];
        assert(totp(op->key,time(NULL)/30,code));
        snprintf(req,sizeof req,"POST /api/login HTTP/1.1\r\n" LOCAL_HEADERS
            "{\"name\":\"%s\",\"secret\":\"%s\",\"code\":\"%s\"}",op->name,op->secret,code);
        check(req,"200 OK","Secure; HttpOnly; SameSite=Strict");
        assert(current);
        snprintf(cookie,sizeof cookie,"Cookie: other=1; __Host-hemlin=%s\r\n",current->token);
        check(req,"401","Sign-in failed");
        snprintf(req,sizeof req,"GET /api/system HTTP/1.1\r\n%s\r\n",cookie);
        check(req,"200 OK",op->admin?"\"writes_allowed\":true":"\"writes_allowed\":false");
        snprintf(req,sizeof req,"GET /api/generations HTTP/1.1\r\n%s\r\n",cookie);
        check(req,"200 OK","\"available\":");
        snprintf(req,sizeof req,"POST /api/jobs HTTP/1.1\r\n%s" LOCAL_HEADERS "{\"verb\":\"lsblk\"}",cookie);
        check(req,op->admin?"200 OK":"403",op->admin?"done":"Read-only");
        snprintf(req,sizeof req,"POST /api/logout HTTP/1.1\r\n%s" LOCAL_HEADERS,cookie);
        check(req,"200 OK","Max-Age=0");
        snprintf(req,sizeof req,"GET /api/jobs HTTP/1.1\r\n%s\r\n",cookie);
        check(req,"401","Sign in");
    }
    long long used=operators[0].used;
    assert(load_operators() && operators[0].used==used && used>0);
    assert(!chmod(path,0644) && !load_operators());
    unsetenv("HEMLIN_OPERATORS_FILE");
    assert(!unlink(path));
    snprintf(path,sizeof path,"%s/mfa.json",dir);
    assert(!unlink(path));
}

static pid_t broker_pid;
static void broker_spawn(void) {
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
    broker_pid=fork();
    assert(broker_pid>=0);
    if (!broker_pid) {
        close(pair[0]);
        broker_loop(pair[1]);
        _exit(0);
    }
    close(pair[1]);
    broker_fd=pair[0];
}

static void admin_fixture(const char *dir, const char *self) {
    const char *tools[]={"smartctl","zfs","zpool","nmcli","systemctl","udisksctl","smbpasswd","groupadd","gpasswd","usermod","syncoid","e2fsck","wipefs","sfdisk"};
    char path[1024], token[512];
    char *old=strdup(getenv("PATH"));
    for (size_t i=0; i<sizeof tools/sizeof tools[0]; i++) {
        snprintf(path,sizeof path,"%s/%s",dir,tools[i]);
        assert(!symlink(self,path));
    }
    snprintf(path,sizeof path,"%s:%s",dir,old);
    setenv("PATH",path,1);
    snprintf(token,sizeof token,"%s/token",dir);
    FILE *f=fopen(token,"w");
    assert(f && !fchmod(fileno(f),0600));
    fputs(TEST_TOKEN "\n",f);
    fclose(f);
    setenv("HEMLIN_ADMIN_TOKEN_FILE",token,1);
    setenv("HEMLIN_ROLE","nas-full",1);
    session_fixture(dir);
    setenv("HEMLIN_ZFS_POOL","tank",1);
    setenv("HEMLIN_VOLUME_UUID","abcd-1234",1);
    setenv("HEMLIN_CONNECTION_UUID","profile1",1);
    /* No host privileges: the same IPC protocol drives private PATH fixtures. */
    setenv("HEMLIN_BROKER_ACTIONS","scrub,snapshot,comment,lock,unlock,join,leave,group,password,permission,replicate,quota,checkfs,pool-import,pool-export,clone,hold,release,automount,rollback,retention,rotate",1);
    setenv("HEMLIN_RECOVERY_DATASET","tank/photos",1);
    setenv("HEMLIN_BROKER_USERS","alice:1001",1);
    setenv("HEMLIN_BROKER_GROUPS","nas_family,nas_team",1);
    snprintf(path,sizeof path,"%s/broker-audit.jsonl",dir);
    setenv("HEMLIN_BROKER_AUDIT",path,1);
    broker_spawn();
    check(ACTION("service","smartd.service","start"),"403","outside host policy");
    check(ACTION("scrub","wrong",""),"200 OK","\"state\":\"error\"");
    check(ACTION("scrub","tank",""),"200 OK","done");
    assert(count_in_log("zpool scrub tank\n")==1);
    assert(!strstr(read_log(),"wrong"));
    /* The worker checks live passwd facts, not a name accepted by HTTP. */
    check(ACTION("comment","alice","Storage keeper"),"200 OK","done");
    assert(strstr(read_log(),"usermod -c Storage keeper alice\n"));
    check(ACTION("comment","admin","Storage keeper"),"403","outside host policy");
    check(ACTION("lock","alice",""),"200 OK","done");
    check(ACTION("unlock","alice",""),"200 OK","done");
    check(ACTION("join","alice","nas_family"),"200 OK","done");
    check(ACTION("leave","alice","nas_family"),"200 OK","done");
    check(ACTION("join","alice","wheel"),"403","outside host policy");
    check(ACTION("group","nas_family",""),"200 OK","done");
    check(ACTION("group","wheel",""),"403","outside host policy");
    close(broker_fd);
    int worker_status;
    assert(waitpid(broker_pid,&worker_status,0)==broker_pid && WIFEXITED(worker_status) && !WEXITSTATUS(worker_status));
    setenv("HEMLIN_BROKER_USERS","alice:9999",1);
    broker_spawn();
    check(ACTION("comment","alice","Renamed identity"),"403","outside host policy");
    setenv("HEMLIN_BROKER_USERS","alice:1001",1);
    setenv("HEMLIN_MOUNT_UNIT","var-lib-hemlin.mount",1);
    close(broker_fd);
    assert(waitpid(broker_pid,&worker_status,0)==broker_pid && WIFEXITED(worker_status) && !WEXITSTATUS(worker_status));
    broker_spawn();
    check(ACTION("automount","var-lib-hemlin.mount","enable"),"200 OK","done");
    assert(strstr(read_log(),"systemctl --no-ask-password enable var-lib-hemlin.mount\n"));
    check(ACTION("automount","var-lib-hemlin.mount","disable"),"200 OK","done");
    check(ACTION("automount","other.mount","enable"),"200 OK","\"state\":\"error\"");
    check(ACTION("checkfs","abcd-1234",""),"200 OK","done");
    assert(strstr(read_log(),"e2fsck -fn /dev/disk/by-uuid/abcd-1234\n"));
    setenv("HEMLIN_REPLICA_POOL","backup",1);
    setenv("HEMLIN_REPLICA_SOURCE","tank/photos",1);
    setenv("HEMLIN_REPLICA_DATASET","backup/photos",1);
    close(broker_fd);
    assert(waitpid(broker_pid,&worker_status,0)==broker_pid && WIFEXITED(worker_status) && !WEXITSTATUS(worker_status));
    broker_spawn();
    check(ACTION("replicate","tank/photos","backup/photos"),"200 OK","done");
    assert(strstr(read_log(),"syncoid --no-rollback --no-sync-snap tank/photos backup/photos\n"));
    check(ACTION("replicate","tank/photos","backup/wrong"),"200 OK","\"state\":\"error\"");
    check(ACTION("quota","tank/photos","100"),"200 OK","done");
    assert(strstr(read_log(),"zfs set quota=100G tank/photos\n"));
    check(ACTION("quota","tank","100"),"200 OK","\"state\":\"error\"");
    check(ACTION("quota","tank/photos","-1"),"200 OK","\"state\":\"error\"");
    check(ACTION("pool-import","tank",""),"200 OK","done");
    assert(strstr(read_log(),"zpool import -N -o readonly=on -o cachefile=none tank\n"));
    check(ACTION("pool-export","tank",""),"200 OK","done");
    assert(strstr(read_log(),"zpool export tank\n"));
    check(ACTION("clone","tank/photos@before","recovery"),"200 OK","done");
    assert(strstr(read_log(),"zfs clone -o mountpoint=none -o canmount=off tank/photos@before tank/recovery\n"));
    check(ACTION("hold","tank/photos@before",""),"200 OK","done");
    check(ACTION("release","tank/photos@before",""),"200 OK","done");
    check(ACTION("clone","tank/photos@before","--help"),"200 OK","\"state\":\"error\"");
    check(ACTION("rollback","tank/other@before","123"),"200 OK","\"state\":\"error\"");
    check(ACTION("rollback","tank/photos@before","456"),"200 OK","\"state\":\"error\"");
    check(ACTION("rollback","tank/photos@before","123"),"200 OK","done");
    assert(count_in_log("zfs rollback ")==1 && strstr(read_log(),"zfs rollback tank/photos@before\n"));
    check(ACTION("retention","tank/photos","1"),"200 OK","\"state\":\"error\"");
    check(ACTION("retention","tank/photos","2"),"200 OK","done");
    assert(strstr(read_log(),"zfs set hemlin:keep=2 tank/photos\n"));
    check(ACTION("rotate","tank/photos","7"),"200 OK","\"state\":\"error\"");
    check(ACTION("rotate","tank/photos","2"),"200 OK","done");
    assert(count_in_log("zfs destroy ")==1 && strstr(read_log(),"zfs destroy tank/photos@hemlin-1\n"));
    unsetenv("HEMLIN_RECOVERY_DATASET");
    close(broker_fd);
    assert(waitpid(broker_pid,&worker_status,0)==broker_pid && WIFEXITED(worker_status) && !WEXITSTATUS(worker_status));
    setenv("FAIL_TOOL","usermod",1);
    broker_spawn();
    check(ACTION("comment","alice","Failure fixture"),"200 OK","\"state\":\"error\"");
    unsetenv("FAIL_TOOL");
    close(broker_fd);
    broker_fd=-2;
    check(ACTION("scrub","tank",""),"503","unavailable");
    assert(count_in_log("zpool scrub tank\n")==1);
    assert(waitpid(broker_pid,&worker_status,0)==broker_pid && WIFEXITED(worker_status) && !WEXITSTATUS(worker_status));
    FILE *audit=fopen(getenv("HEMLIN_BROKER_AUDIT"),"r");
    if (!audit) fprintf(stderr,"audit unavailable: %s\n",getenv("HEMLIN_BROKER_AUDIT"));
    assert(audit);
    char record[65536];
    size_t an=fread(record,1,sizeof record-1,audit);
    fclose(audit);
    record[an]=0;
    assert(strstr(record,"\"action\":\"scrub\",\"target\":\"tank\",\"result\":0}"));
    assert(strstr(record,"\"action\":\"comment\",\"target\":\"alice\",\"result\":1}"));
    assert(strstr(record,"\"action\":\"comment\",\"target\":\"alice\",\"result\":2}"));
    assert(!strstr(record,"Storage keeper"));
    assert(!unlink(getenv("HEMLIN_BROKER_AUDIT")));
    broker_fd=-1;
    const char *broker_keys[]={"HEMLIN_BROKER_ACTIONS","HEMLIN_BROKER_USERS","HEMLIN_BROKER_GROUPS",
        "HEMLIN_BROKER_AUDIT","HEMLIN_MOUNT_UNIT","HEMLIN_REPLICA_POOL","HEMLIN_REPLICA_SOURCE",
        "HEMLIN_REPLICA_DATASET"};
    for (size_t k=0; k<sizeof broker_keys/sizeof broker_keys[0]; k++) unsetenv(broker_keys[k]);
    setenv("FIXTURE","ok",1);
    check("GET /api/nas/capabilities HTTP/1.1\r\n\r\n","200 OK","\"admin\":true");
    check("GET /api/nas/smart/vda HTTP/1.1\r\n\r\n","200 OK","\"health\":\"passed\",\"temperature\":36");
    check("GET /api/nas/smart/vda1 HTTP/1.1\r\n\r\n","404","Whole disk");
    check("GET /api/nas/pools HTTP/1.1\r\n\r\n","200 OK","ONLINE");
    check("POST /api/nas/action HTTP/1.1\r\n\r\n{}","403","authorization");
    check("POST /api/nas/action HTTP/1.1\r\nAuthorization: Bearer invalid\r\n\r\n{}","403","authorization");
    check(ACTION("dataset","tank/../root","new"),"400","Invalid");
    check(ACTION("snapshot","tank","--help"),"400","Invalid");
    check(ACTION("snapshot","tank","before\\u0000after"),"400","Invalid");
    check(ACTION("scrub","other",""),"400","Invalid");
    check(ACTION("mount","os",""),"400","Invalid");
    check(ACTION("dns","profile1","1.2.3.999"),"400","Invalid");
    check(ACTION("ipv4","profile1","192.0.2.9/33,192.0.2.1"),"400","Invalid");
    check(ACTION("ipv4","profile1","192.0.2.9/24,192.0.2.1"),"200 OK","done");
    check(ACTION("dhcp","profile1",""),"200 OK","done");
    check(JOB("lsblk"),"403","authorization");
    check(ACTION("service","ssh.service","stop"),"400","Invalid");
    check(ACTION("join","alice","wheel"),"400","Invalid");
    check(ACTION("password","root","fixture-password"),"400","Invalid");
    check(ACTION("password","alice","fixture-password"),"200 OK","\"state\":\"done\"");
    check(ACTION("group","nas_team",""),"200 OK","done");
    check(ACTION("join","alice","nas_team"),"200 OK","done");
    check(ACTION("leave","alice","nas_team"),"200 OK","done");
    check(ACTION("dataset","tank","new"),"200 OK","done");
    check(ACTION("snapshot","tank/new","before"),"200 OK","done");
    check(ACTION("scrub","tank",""),"200 OK","done");
    check(ACTION("mount","abcd-1234",""),"200 OK","done");
    check(ACTION("unmount","abcd-1234",""),"200 OK","done");
    check(ACTION("dns","profile1","192.0.2.1"),"200 OK","done");
    check(ACTION("service","smartd.service","start"),"200 OK","done");
    assert(strstr(read_log(),"smbpasswd -s -a alice\n") && !strstr(read_log(),"fixture-password"));
    assert(strstr(read_log(),"zfs create -o mountpoint=none tank/new\n"));
    assert(strstr(read_log(),"zfs snapshot tank/new@before\n"));
    assert(strstr(read_log(),"nmcli connection modify uuid profile1 ipv4.dns 192.0.2.1\n"));
    assert(strstr(read_log(),"ipv4.method manual ipv4.addresses 192.0.2.9/24 ipv4.gateway 192.0.2.1"));
    assert(strstr(read_log(),"udisksctl mount --no-user-interaction -b /dev/disk/by-uuid/abcd-1234 -o ro,nosuid,nodev,noexec"));
    setenv("HEMLIN_ROLE","sbc-minimal",1);
    check(ACTION("scrub","tank",""),"403","Read-only");
    unsetenv("HEMLIN_ROLE");
    unsetenv("HEMLIN_ZFS_POOL");
    unsetenv("HEMLIN_ADMIN_TOKEN_FILE");
    unsetenv("HEMLIN_VOLUME_UUID");
    unsetenv("HEMLIN_CONNECTION_UUID");
    setenv("PATH",old,1);
    free(old);
    for (size_t i=0; i<sizeof tools/sizeof tools[0]; i++) {
        snprintf(path,sizeof path,"%s/%s",dir,tools[i]);
        assert(!unlink(path));
    }
}
#define USERS_GET "GET /api/users HTTP/1.1\r\n\r\n"
#define SETUP(path) "POST /api/installer/" path " HTTP/1.1\r\n" LOCAL_HEADERS
#define SETUP_KEY "\"token\":\"0123456789abcdef\""
#define CONFIG "\"hostname\":\"nas\",\"timezone\":\"UTC\",\"ntp\":\"pool.ntp.org\"," \
    "\"username\":\"cedar\",\"password\":\"fixture password\",\"network\":\"dhcp\",\"diskseq\":\"42\""
#define RUN_SETUP SETUP("install") "{" SETUP_KEY "," CONFIG ",\"disk\":\"vda\",\"confirm\":\"vda\"}"
#define FIXTURE_HASH "$y$fixture$0123456789abcdef0123456789abcdef"

static const char *fixture_hash(const char *pw) {
    assert(!strcmp(pw,"fixture password"));
    return FIXTURE_HASH;
}
static bool fixture_reboot(void) { return true; }

static int fake_installer(int argc,char **argv) {
    if (!strcmp(argv[1],"json-disks")) {
        assert(argc==2);
        puts("[{\"name\":\"vda\",\"eligible\":true}]");
        return 0;
    }
    if (!strcmp(argv[1],"json-plan")) {
        assert(argc==3);
        if (strcmp(argv[2],"vda")) return 1;
        puts("{\"name\":\"vda\",\"verified\":true,\"diskseq\":\"42\"}");
        return 0;
    }
    assert(argc==4 && !strcmp(argv[1],"--seed") && !strcmp(argv[2],"vda") && !strcmp(argv[3],"42"));
    char buf[1024]={0};
    assert(fread(buf,1,sizeof buf,stdin)<sizeof buf && feof(stdin));
    assert(!strcmp(buf,"INSTALL vda\nnas\nUTC\npool.ntp.org\ncedar\n" FIXTURE_HASH "\n\ndhcp\n\n\n\n\n"));
    puts("untrusted helper text");
    puts("HEMLIN_STEP 0");
    puts("HEMLIN_STEP 4");
    return 0;
}

static bool frame_ok(const char *wire) {
    int pair[2];
    char req[REQ_BUF];
    size_t n;
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
    assert(send_bytes(pair[0],wire,strlen(wire)));
    close(pair[0]);
    bool ok=read_request(pair[1],req,&n);
    if (ok) assert(n==strlen(wire));
    close(pair[1]);
    return ok;
}

static void installer_fixture(const char *dir,const char *binary) {
    assert(frame_ok("POST / HTTP/1.1\r\nContent-Length:2\r\n\r\n{}"));
    assert(!frame_ok("POST / HTTP/1.1\r\nContent-Length: 3\r\n\r\n{}"));
    assert(!frame_ok("POST / HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}"));
    assert(!frame_ok("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"));
    assert(!frame_ok("POST / HTTP/1.1\r\nContent-Length: 1\r\n\r\n{}"));
    assert(trusted_origin("nas.lan:444","https://nas.lan:444"));
    assert(trusted_origin("[::1]:8199","http://[::1]:8199"));
    assert(!trusted_origin("localhost.evil","http://localhost.evil"));
    assert(!trusted_origin("nas.lan","http://nas.lan"));
    assert(!trusted_origin("localhost:8199","http://localhost:8188"));
    assert(!trusted_origin("localhost","null"));
    assert(!trusted_origin("localhost:0","http://localhost:0"));
    setenv("HEMLIN_READONLY","1",1);
    check("POST /api/jobs HTTP/1.1\r\n\r\n{\"verb\":\"lsblk\"}","403","Read-only");
    unsetenv("HEMLIN_READONLY");
    char program[PATH_MAX],path[PATH_MAX];
    assert(realpath(binary,program));
    setenv("HEMLIN_ROLE","live",1);
    durable=false;
    check("GET /api/installer/status HTTP/1.1\r\n\r\n","200 OK","\"worker_connected\":false");
    check(RUN_SETUP,"503","unavailable");
    assert(disk_name("nvme12n3") && !disk_name("nvme1n2p3") && !disk_name("sda1"));
    snprintf(path,sizeof path,"%s/hemlin-setup-token",dir);
    FILE *token=fopen(path,"w");
    assert(token && !fchmod(fileno(token),0600));
    fputs("0123456789abcdef\n",token);
    fclose(token);
    int pair[2],status;
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        close(pair[0]);
        assert(!chdir(dir));
        assert(!fcntl(pair[1],F_SETFD,FD_CLOEXEC));
        InstallOps ops={program,fixture_hash,fixture_reboot};
        installer_loop(pair[1],&ops);
        _exit(0);
    }
    close(pair[1]);
    installer_fd=pair[0];
    check("GET /api/installer/status HTTP/1.1\r\n\r\n","200 OK","\"setup_required\":true");
    check("GET /api/installer/disks HTTP/1.1\r\n\r\n","200 OK","\"eligible\":true");
    check("POST /api/installer/plan HTTP/1.1\r\n\r\n{\"disk\":\"vda\"}","403","same-origin");
    check("POST /api/installer/plan HTTP/1.1\r\nHost: other\r\n" LOCAL_HEADERS "{}","403","same-origin");
    check("POST /api/installer/plan HTTP/1.1\r\nOrigin: null\r\n" LOCAL_HEADERS "{}","403","same-origin");
    check(SETUP("plan") "{\"disk\":\"vda\"}","200 OK","\"verified\":true");
    check(SETUP("plan") "{\"disk\":\"vdb\"}","409","unavailable");
    check(SETUP("plan") "{\"disk\":\"../sda\"}","400","Invalid");
    check(SETUP("plan") "{\"disk\":\"vda\",\"disk\":\"vdb\"}","400","Invalid");
    check(SETUP("plan") "{\"disk\":\"vda\",\"d\\u0069sk\":\"vdb\"}","400","Invalid");
    check(SETUP("plan") "{\"disk\":\"vd\\u0061\"}","200 OK","\"verified\":true");
    check(SETUP("plan") "{\"disk\":\"vd\\qa\"}","400","Invalid");
    check(SETUP("plan") "{\"disk\":\"vda\",\"wipe\":true}","400","Invalid");
    check(SETUP("install") "{\"disk\":\"vda\",\"diskseq\":\"42\",\"token\":\"1123456789abcdef\"}","403","token");
    char changed[]=RUN_SETUP;
    *strstr(changed,"42")='5';
    check(changed,"409","unavailable");
    check(SETUP("install") "{" SETUP_KEY ",\"disk\":\"vda\"}","400","Invalid");
    check(SETUP("install") "{" SETUP_KEY "," CONFIG ",\"disk\":\"vda\",\"confirm\":\"vdb\"}","400","confirmation");
    check(SETUP("install") "{" SETUP_KEY "," CONFIG ",\"disk\":\"vda\",\"confirm\":\"vda\",\"wipe\":true}","400","Invalid");
    check(SETUP("install") "{" SETUP_KEY "," CONFIG ",\"disk\":\"vda\",\"confirm\":\"vda\",\"ssh\":\"x\\nkey\"}","400","Invalid");
    check(SETUP("reboot") "{" SETUP_KEY "}","409","not completed");
    assert(!chmod(path,0644));
    check(RUN_SETUP,"403","token");
    assert(!chmod(path,0600));
    check(RUN_SETUP,"200 OK","\"state\":\"running\"");
    for (int i=0;i<200 && !install_done;i++) { usleep(10000); installer_poll(); }
    assert(install_done && install_job && !strcmp(install_job->state,"done"));
    assert(!strstr(install_job->output,"untrusted"));
    check("GET /api/jobs HTTP/1.1\r\n\r\n","200 OK","Writing setup seed");
    check(RUN_SETUP,"409","already completed");
    check(SETUP("reboot") "{\"token\":\"aaaaaaaaaaaaaaaa\"}","403","token");
    check(SETUP("reboot") "{" SETUP_KEY "}","200 OK","rebooting");
    InstallFrame bad={RUN_INSTALL,REQ_BUF+1};
    assert(send_bytes(installer_fd,(char *)&bad,sizeof bad));
    assert(waitpid(pid,&status,0)==pid && !status);
    check(RUN_SETUP,"503","unavailable");
    assert(!unlink(path));
    FILE *seed=tmpfile();
    assert(seed);
    fputs("cedar:" FIXTURE_HASH "\n",seed); rewind(seed);
    assert(load_seed_admin(seed)); fclose(seed);
    setenv("HEMLIN_ROLE","nas-full",1);
    setenv("HEMLIN_OPERATORS_FILE","/run/hemlin-admin",1);
    check("GET /api/session HTTP/1.1\r\n\r\n","200 OK","\"password\":true");
    check("POST /api/login HTTP/1.1\r\n" LOCAL_HEADERS "{\"name\":\"cedar\",\"secret\":\"wrong\"}","401","account and password");
    check("POST /api/login HTTP/1.1\r\n" LOCAL_HEADERS "{\"name\":\"cedar\",\"secret\":\"fixture password\"}","200 OK","\"role\":\"admin\"");
}

int main(int argc, char **argv) {
    const char *tool = tool_name(argv[0]);
    if (argc > 1) {
        if (!strcmp(argv[1],"json-disks") || !strcmp(argv[1],"json-plan") || !strcmp(argv[1],"--seed"))
            return fake_installer(argc,argv);
        if (!strcmp(tool, "lsblk")) return fixture(argc, argv);
        record(tool, argc, argv);
        if (!strcmp(tool,"setfacl") && !strncmp(argv[argc-1],"/dev/fd/",8)) {
            struct stat st;
            assert(!stat(argv[argc-1],&st));
        }
        if (!strcmp(tool,"smartctl")) puts("{\"smart_status\":{\"passed\":true},\"temperature\":{\"current\":36}}");
        if (!strcmp(tool,"zpool") && !strcmp(argv[1],"list")) puts("tank\t100\t30\t70\tONLINE");
        if (!strcmp(tool,"zfs") && !strcmp(argv[1],"get")) {
            const char *property=argv[argc-2];
            if (!strcmp(property,"guid")) puts("123");
            if (!strcmp(property,"mounted")) puts("no");
            if (!strcmp(property,"hemlin:keep")) puts("2");
            if (!strcmp(property,"hemlin:managed")) puts("yes");
        }
        if (!strcmp(tool,"zfs") && !strcmp(argv[1],"list") && argc>10) {
            char *snap=strstr(read_log(),"zfs snapshot -o hemlin:managed=yes ");
            assert(snap);
            snap+=strlen("zfs snapshot -o hemlin:managed=yes ");
            snap[strcspn(snap,"\n")]=0;
            printf("%s\tyes\ntank/photos@hemlin-2\tyes\ntank/photos@hemlin-1\tyes\n",snap);
            puts("tank/photos/child@hemlin-1\tyes\ntank/photos@hemlin-0\t-\ntank/photos@manual\tyes");
        }
        if (!strcmp(tool,"smbpasswd") && strcmp(argv[1],"-d") && strcmp(argv[1],"-e")) {
            char input[100];
            for (int i=0;i<2;i++) assert(fgets(input,sizeof input,stdin) && !strcmp(input,"fixture-password\n"));
        }
        if (getenv("FAIL_TOOL") && !strcmp(tool, getenv("FAIL_TOOL"))) return 1;
        if (!strcmp(tool, "userdel") && getenv("TEST_USERDEL_EXIT"))
            return atoi(getenv("TEST_USERDEL_EXIT"));
        if (!strcmp(tool, "losetup")) {
            if (argc == 3 && !strcmp(argv[1], "/dev/loop9") &&
                getenv("HEMLIN_LOSETUP_BACKING")) return 1; /* busy */
            if (argc == 6 && !strcmp(argv[1], "--list") &&
                !strcmp(argv[2], "--noheadings") && !strcmp(argv[3], "--output") &&
                !strcmp(argv[4], "NAME,BACK-MAJ,BACK-MIN,BACK-INO") &&
                !strcmp(argv[5], "/dev/loop9")) {
                const char *backing = getenv("HEMLIN_LOSETUP_BACKING");
                if (backing && *backing && strchr(backing, '\n')) {
                    puts("/dev/loop9 0 0 0");
                    puts("/dev/loop9 0 0 0");
                    return 0;
                }
                struct stat st;
                if (backing && *backing && !stat(backing, &st))
                    printf("/dev/loop9 %llu %llu %llu\n",
                           (unsigned long long)major(st.st_dev),
                           (unsigned long long)minor(st.st_dev),
                           (unsigned long long)st.st_ino);
                else
                    puts("/dev/loop9 0 0 0");
                return 0;
            }
            for (int i = 1; i < argc; i++)
                if (!strcmp(argv[i], "--show") || !strcmp(argv[i], "-s")) {
                    puts("/dev/loop9");
                    if (getenv("TEST_ATTACH_FAIL")) return 1;
                    break;
                }
        }
        return 0;
    }
    const char *inventory = "GET /api/inventory HTTP/1.1\r\n\r\n";
    setenv("FIXTURE", "ok", 1);
    check(inventory, "200 OK", "\"size\":8589934592");
    check(inventory, "200 OK", "\"parent\":\"\",\"read_only\":false},{\"name\":\"vda1\"");
    check(inventory, "200 OK", "\"mountpoint\":\"/\",\"tran\":\"\",\"model\":\"\",\"parent\":\"vda\",\"read_only\":true");
    check(JOB("lsblk"), "200 OK", "\"state\":\"done\"");
    check(JOB("unknown"), "404", "unknown verb");
    check("POST /api/jobs-extra HTTP/1.1\r\n\r\n", "404", "error");
    setenv("FIXTURE", "fail", 1);
    check(inventory, "503", "unavailable");
    check(JOB("lsblk"), "200 OK", "\"state\":\"error\"");
    check("GET /api/jobs HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"error\"");
    setenv("FIXTURE", "empty", 1);
    check(inventory, "200 OK", "{\"devices\":[]}");
    setenv("FIXTURE", "nul", 1);
    check(inventory, "503", "unavailable");
    const char *invalid[] = {"invalid", "overflow", "blank", "missing", "quote", "extra", "truncated", "unknown", NULL};
    for (int i = 0; invalid[i]; i++) {
        setenv("FIXTURE", invalid[i], 1);
        check(inventory, "503", "invalid disk inventory");
    }

    /* users: desired state, allowlisted argv, passwd facts, drift, refusal */
    char tpl[] = "/tmp/hemlin-test.XXXXXX";
    char *dir = mkdtemp(tpl);
    assert(dir);
    char path[512];
    snprintf(path, sizeof(path), "%s/passwd", dir);
    FILE *pf = fopen(path, "w");
    assert(pf);
    fputs("root:x:0:0:root:/root:/bin/sh\n", pf);
    fclose(pf);
    setenv("HEMLIN_STATE", dir, 1);
    generation_fixture(dir);
    durable=true;
    history_fixture(dir);
    setenv("HEMLIN_PASSWD", path, 1);
    snprintf(path, sizeof(path), "%s/log", dir);
    setenv("HEMLIN_FIXTURE_LOG", path, 1);
    reset_log();
    /* alice: not yet on the system — useradd creates her, then passwd knows her */
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"alice\"}", "200 OK", "\"state\":\"done\"");
    assert(strstr(read_log(), "useradd -m alice\n"));
    snprintf(path, sizeof(path), "%s/passwd", dir);
    pf = fopen(path, "a");
    assert(pf);
    fputs("alice:x:1001:1001:Alice:/home/alice:/bin/bash\n", pf);
    fclose(pf);
    check(USERS_GET, "200 OK", "\"name\":\"alice\",\"uid\":1001");
    admin_fixture(dir,argv[0]);
    check(USERS_GET, "200 OK", "\"home\":\"/home/alice\",\"shell\":\"/bin/bash\",\"exists\":true}");
    /* bob: managed but never created — drift shows as exists:false */
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"bob\"}", "200 OK", "\"state\":\"done\"");
    check(USERS_GET, "200 OK", "{\"users\":[{\"name\":\"alice\",\"uid\":1001");
    check(USERS_GET, "200 OK", "{\"name\":\"bob\",\"exists\":false}]}");
    check("GET /api/jobs HTTP/1.1\r\n\r\n", "200 OK", "\"verb\":\"user-add\"");
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"bob\"}", "409", "already managed");
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"root\"}", "409", "exists on the system");
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"Al ice\"}", "400", "invalid user name");
    check("POST /api/users HTTP/1.1\r\n\r\n{}", "400", "name required");
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"9x\"}", "400", "invalid user name");
    check("DELETE /api/users/ghost HTTP/1.1\r\n\r\n", "404", "unknown user");
    check("DELETE /api/users/Alice HTTP/1.1\r\n\r\n", "400", "invalid user name");
    setenv("TEST_USERDEL_EXIT", "12", 1);
    check("DELETE /api/users/alice HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"error\"");
    check("DELETE /api/users/bob HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    unsetenv("TEST_USERDEL_EXIT");
    assert(strstr(read_log(), "userdel -r bob\n"));
    check(USERS_GET, "200 OK", "{\"users\":[{\"name\":\"alice\",\"uid\":1001");
    check("DELETE /api/users/alice HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    assert(strstr(read_log(), "userdel -r alice\n"));
    check(USERS_GET, "200 OK", "{\"users\":[]}");
    snprintf(path, sizeof(path), "%s/state.json", dir);
    FILE *sf = fopen(path, "r");
    assert(sf);
    char state[4096];
    size_t sn = fread(state, 1, sizeof(state) - 1, sf);
    state[sn] = 0;
    fclose(sf);
    assert(strstr(state, "\"users\":[]"));
    assert(strstr(state, "\"disks\":[]"));

    /* disks: candidates carry reasons (never a free disk from one
     * mountpoint); loop-file disks are the only writers; the kernel mount
     * table is the mounted truth. */
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "w");
    assert(pf);
    fputs("/dev/sda1 / ext4 rw 0 0\n", pf);
    fclose(pf);
    setenv("HEMLIN_MOUNTS", path, 1);
    snprintf(path, sizeof(path), "%s/dev", dir);
    assert(mkdir(path, 0755) == 0);
    snprintf(path, sizeof(path), "%s/dev/loop9", dir);
    pf = fopen(path, "w");
    assert(pf);
    fclose(pf);
    setenv("HEMLIN_DEVS", dir, 1);
    /* The fixtures never let the mount stand-in change the mount table;
     * reconcile must not burn its retry budget sleeping between passes. */
    setenv("HEMLIN_RECONCILE_ATTEMPTS", "1", 1);
    setenv("HEMLIN_RECONCILE_DELAY_US", "0", 1);
    reset_log();
    setenv("FIXTURE", "ok", 1);
    const char *disks_get = "GET /api/disks HTTP/1.1\r\n\r\n";
    check(disks_get, "200 OK", "{\"disks\":[]");
    check(disks_get, "200 OK", "\"name\":\"vda1\"");
    check(disks_get, "200 OK", "\"reason\":\"system_root\"");
    check(disks_get, "200 OK", "\"name\":\"vda\",\"size\"");
    check(disks_get, "200 OK", "\"reason\":\"has_dependents\"}");
    setenv("FIXTURE", "freedisk", 1);
    check(disks_get, "200 OK", "\"name\":\"vdb\"");
    check(disks_get, "200 OK", "\"reason\":\"unverified_ownership\"}");
    check(disks_get, "200 OK", "\"name\":\"vdc\"");
    check(disks_get, "200 OK", "\"reason\":\"read_only\"}");
    setenv("FIXTURE", "fail", 1);
    check(disks_get, "200 OK", "\"candidates_error\":\"disk inventory unavailable\"");
    setenv("FIXTURE", "ok", 1);
    char expect[700];
    /* A plausible device printed by a failed attach is not ours. */
    reset_log();
    setenv("TEST_ATTACH_FAIL", "1", 1);
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":64}",
          "200 OK", "failed at losetup");
    unsetenv("TEST_ATTACH_FAIL");
    assert(!strstr(read_log(), "mkfs.ext4"));
    assert(!strstr(read_log(), "losetup -d"));
    assert(!strstr(read_log(), "nsenter"));
    assert(STATE.n_disks == 0);

    /* An unsuccessful rollback must leave the mounted image attached. */
    DiskCreate txn = {0};
    char *output = NULL;
    assert(storage_host.create(&txn, "partial", 64, &output));
    free(output);
    assert(STATE.n_disks == 0 && txn.mounted);
    pf = fopen(txn.disk.file, "w"); /* fixture truncate only logs */
    assert(pf);
    fclose(pf);
    reset_log();
    setenv("FAIL_TOOL", "nsenter", 1);
    storage_host.rollback(&txn);
    unsetenv("FAIL_TOOL");
    assert(strstr(read_log(), " umount "));
    assert(!strstr(read_log(), "losetup -d"));
    assert(access(txn.disk.file, F_OK) == 0);
    setenv("FAIL_TOOL", "losetup", 1);
    storage_host.rollback(&txn);
    unsetenv("FAIL_TOOL");
    assert(!txn.mounted && access(txn.disk.file, F_OK) == 0);
    storage_host.rollback(&txn);
    assert(strstr(read_log(), "losetup -d /dev/loop9"));
    assert(access(txn.disk.file, F_OK) != 0);
    assert(rmdir(txn.disk.mountpoint) == 0);
    reset_log();
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":64}",
          "200 OK", "\"state\":\"done\"");
    struct stat image;
    assert(!stat(STATE.disk[0].file, &image) && image.st_size == 67108864);
    DiskCreate collision = {0};
    assert(!storage_host.create(&collision, "data0", 1, &output));
    free(output);
    storage_host.rollback(&collision);
    assert(!stat(STATE.disk[0].file, &image) && image.st_size == 67108864);
    snprintf(expect, sizeof(expect), "losetup --find --show %s/disks/data0.img\n", dir);
    assert(strstr(read_log(), expect));
    assert(strstr(read_log(), "mkfs.ext4 -q /dev/loop9\n"));
    snprintf(expect, sizeof(expect),
             "nsenter --mount=/proc/1/ns/mnt mount /dev/loop9 %s/mnt/data0\n", dir);
    assert(strstr(read_log(), expect));
    check(disks_get, "200 OK", "\"name\":\"data0\"");
    check(disks_get, "200 OK", "\"loop\":\"/dev/loop9\"");
    check(disks_get, "200 OK", "\"mounted\":false");
    snprintf(path, sizeof(path), "%s/state.json", dir);
    sf = fopen(path, "r");
    assert(sf);
    sn = fread(state, 1, sizeof(state) - 1, sf);
    state[sn] = 0;
    fclose(sf);
    assert(strstr(state, "\"name\":\"data0\""));
    assert(strstr(state, "\"loop\":\"/dev/loop9\""));
    /* the kernel records the mount: desired state meets reality */
    setenv("HEMLIN_LOSETUP_BACKING", STATE.disk[0].file, 1);
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "a");
    assert(pf);
    fprintf(pf, "/dev/loop9 %s/mnt/data0 ext4 rw 0 0\n", dir);
    fclose(pf);
    check(disks_get, "200 OK", "\"name\":\"data0\"");
    check(disks_get, "200 OK", "\"mounted\":true");
    /* refusals */
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"vda\",\"size_mb\":1}", "409", "inventory device");
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":1}", "409", "already managed");
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"Data0\",\"size_mb\":1}", "400", "invalid disk name");
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data1\",\"size_mb\":0}", "400", "size_mb");
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data1\",\"size_mb\":1.5}", "400", "size_mb");
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data1\"}", "400", "size_mb");
    check("DELETE /api/disks/ghost HTTP/1.1\r\n\r\n", "404", "unknown disk");
    check("DELETE /api/disks/Data0 HTTP/1.1\r\n\r\n", "400", "invalid disk name");
    /* removal: unmount, detach, drop from state */
    snprintf(path, sizeof(path), "%s/state.json", dir);
    assert(!unlink(path));
    assert(!mkdir(path, 0700));
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "200 OK", "failed at state");
    assert(STATE.n_disks == 1 && !access(STATE.disk[0].file, F_OK));
    assert(!rmdir(path));
    reset_log();
    setenv("HEMLIN_LOSETUP_BACKING", STATE.disk[0].file, 1);
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    snprintf(expect, sizeof(expect),
             "nsenter --mount=/proc/1/ns/mnt umount %s/mnt/data0\n", dir);
    assert(strstr(read_log(), expect));
    assert(strstr(read_log(), "losetup -d /dev/loop9\n"));
    check(disks_get, "200 OK", "{\"disks\":[]");
    /* drift: a rebooted guest loses the loop node — removal still succeeds
     * and runs no detach; only data0's detach is in the log. */
    snprintf(path, sizeof(path), "%s/dev/loop9", dir);
    remove(path);
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data1\",\"size_mb\":8}",
          "200 OK", "\"state\":\"done\"");
    check("DELETE /api/disks/data1 HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    assert(count_in_log("losetup -d") == 1);

    /* reconcile: a reboot clears the mount table while udev recreates the
     * loop nodes. Startup must re-attach the image to the named device —
     * device first, the order util-linux accepts — and mount it. A device
     * already backing the right file is not re-attached (that would be
     * EBUSY); a foreign backing must never be mounted. */
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":64}",
          "200 OK", "\"state\":\"done\"");
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "w");
    assert(pf);
    fclose(pf);
    /* the earlier drift test removed the node; udev recreates it on reboot */
    snprintf(path, sizeof(path), "%s/dev/loop9", dir);
    pf = fopen(path, "w");
    assert(pf);
    fclose(pf);
    char data0img[600], data0mnt[600], attach[700], mounted[700], ghostimg[600];
    snprintf(data0img, sizeof(data0img), "%s/disks/data0.img", dir);
    snprintf(data0mnt, sizeof(data0mnt), "%s/mnt/data0", dir);
    snprintf(ghostimg, sizeof(ghostimg), "%s/disks/ghost.img", dir);
    /* backing identity is device+inode: parentheses in the name are data,
     * a different file with the same spelling habits is not the backing */
    snprintf(path, sizeof(path), "%s/a(b).img", dir);
    pf = fopen(path, "w");
    assert(pf);
    fclose(pf);
    char parenimg[600];
    snprintf(parenimg, sizeof(parenimg), "%s", path);
    setenv("HEMLIN_LOSETUP_BACKING", parenimg, 1);
    assert(loop_attached("/dev/loop9", parenimg));
    snprintf(path, sizeof(path), "%s/other.img", dir);
    pf = fopen(path, "w");
    assert(pf);
    fclose(pf);
    assert(!loop_attached("/dev/loop9", path));
    setenv("HEMLIN_LOSETUP_BACKING", "/tmp/a.img\n/tmp/b.img", 1);
    assert(!loop_attached("/dev/loop9", parenimg));
    snprintf(attach, sizeof(attach), "losetup /dev/loop9 %s\n", data0img);
    snprintf(mounted, sizeof(mounted),
             "nsenter --mount=/proc/1/ns/mnt mount /dev/loop9 %s\n", data0mnt);
    unsetenv("HEMLIN_LOSETUP_BACKING");
    reset_log();
    state_reconcile();
    assert(strstr(read_log(), attach));
    assert(strstr(read_log(), mounted));
    reset_log();
    setenv("HEMLIN_LOSETUP_BACKING", data0img, 1);
    state_reconcile();
    assert(!strstr(read_log(), attach)); /* already backing: no re-attach */
    assert(strstr(read_log(), mounted));
    setenv("HEMLIN_LOSETUP_BACKING", ghostimg, 1);
    reset_log();
    state_reconcile();
    assert(strstr(read_log(), attach));
    assert(!strstr(read_log(), mounted));
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "200 OK", "failed at loop ownership");
    assert(!strstr(read_log(), "losetup -d"));
    setenv("HEMLIN_LOSETUP_BACKING", data0img, 1);
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    unsetenv("HEMLIN_LOSETUP_BACKING");

    /* shares: a directory exported on a managed disk */
    unsetenv("HEMLIN_NFS_DIR");
    unsetenv("HEMLIN_SAMBA_DIR");
    unsetenv("HEMLIN_ACL_GROUP");
    unsetenv("HEMLIN_SELINUX_CONTEXT");
    unsetenv("FAIL_TOOL");
    reset_log();
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":64}",
          "200 OK", "\"state\":\"done\"");
    const char *shares_get = "GET /api/shares HTTP/1.1\r\n\r\n";
    check(shares_get, "200 OK", "{\"shares\":[]}");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\"}", "400", "disk required");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"Data\",\"disk\":\"data0\"}", "400", "invalid share name");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"ghost\"}", "404", "unknown disk");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"global\",\"disk\":\"data0\"}", "400", "reserved share name");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\"}", "409", "mount unavailable");
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "w");
    assert(pf);
    /* a propagated identical duplicate row (service namespace) is ready */
    fprintf(pf, "/dev/loop9 %s ext4 rw 0 0\n/dev/loop9 %s ext4 rw 0 0\n",
            data0mnt, data0mnt);
    fclose(pf);
    setenv("HEMLIN_LOSETUP_BACKING", ghostimg, 1);
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\"}", "409", "mount unavailable");
    setenv("HEMLIN_LOSETUP_BACKING", data0img, 1);
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\",\"smb_read_only\":1}", "400", "boolean");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\",\"smb_read_only\":true}", "200 OK", "\"state\":\"done\"");
    assert(!strstr(read_log(), "exportfs") && !strstr(read_log(), "smbcontrol"));
    check(shares_get, "200 OK", "\"name\":\"data\",\"disk\":\"data0\"");
    snprintf(expect, sizeof(expect), "\"path\":\"%s/mnt/data0/data\"", dir);
    check(shares_get, "200 OK", expect);
    check(disks_get, "200 OK", "\"share_count\":1");
    check(disks_get, "200 OK", "\"available_bytes\":");
    check(shares_get, "200 OK", "\"smb_read_only\":true");
    check("POST /api/smb/data HTTP/1.1\r\n\r\n{\"read_only\":false}", "200 OK", "\"state\":\"done\"");
    check(shares_get, "200 OK", "\"smb_read_only\":false");
    const char *restrict_smb = "POST /api/smb/data HTTP/1.1\r\n\r\n{\"read_only\":true}";
    setenv("HEMLIN_ROLE", "sbc-minimal", 1);
    check(restrict_smb, "403", "Read-only");
    unsetenv("HEMLIN_ROLE");
    check("POST /api/smb/data HTTP/1.1\r\n\r\n{\"read_only\":\"false\"}", "400", "boolean");
    check("POST /api/smb/ghost HTTP/1.1\r\n\r\n{}", "404", "unknown share");
    check(restrict_smb, "200 OK", "\"state\":\"done\"");
    check(shares_get, "200 OK", "\"smb_read_only\":true");
    snprintf(path, sizeof(path), "%s/exports/hemlin.conf", dir);
    sf = fopen(path, "r");
    assert(sf);
    sn = fread(state, 1, sizeof(state) - 1, sf);
    state[sn] = 0;
    fclose(sf);
    assert(strstr(state, "read only = yes\n    guest ok = no"));
    setenv("HEMLIN_ROLE","nas-full",1);
    char token_file[512];
    snprintf(token_file,sizeof token_file,"%s/token",dir);
    setenv("HEMLIN_ADMIN_TOKEN_FILE",token_file,1);
    char folder[768],child[800],acltool[600],aclpath[2048];
    snprintf(folder,sizeof folder,"%s/photos",data0mnt);
    snprintf(child,sizeof child,"%s/item",folder);
    assert(!mkdir(folder,0700));
    assert(!symlink(folder,strcat(strcpy(acltool,dir),"/mnt/data0/alias")));
    check(ACTION("import","alias","data0"),"200 OK","\"state\":\"error\"");
    assert(!unlink(acltool));
    check(ACTION("import","photos","data0"),"200 OK","done");
    check(shares_get,"200 OK","\"imported\":true");
    snprintf(acltool,sizeof acltool,"%s/setfacl",dir);
    assert(!symlink(argv[0],acltool));
    char *saved_path=strdup(getenv("PATH"));
    snprintf(aclpath,sizeof aclpath,"%s:%s",dir,saved_path);
    setenv("PATH",aclpath,1);
    setenv("HEMLIN_BROKER_FOLDER",folder,1);
    setenv("HEMLIN_BROKER_ACTIONS","acl,acl-tree,owner",1);
    setenv("HEMLIN_BROKER_USERS","alice:1001",1);
    broker_spawn();
    check(ACTION("acl","data","u:alice:rwx"),"403","outside host policy");
    check(ACTION("acl","photos","u:root:rwx"),"200 OK","\"state\":\"error\"");
    check(ACTION("owner","photos","alice:wheel"),"200 OK","\"state\":\"error\"");
    check(ACTION("acl","photos","u:alice:rwx,g:wheel:rwx"),"200 OK","\"state\":\"error\"");
    assert(!symlink("/etc",child));
    check(ACTION("acl-tree","photos","u:alice:rwx"),"200 OK","partial changes");
    assert(!unlink(child));
    assert(!close(open(child,O_WRONLY|O_CREAT|O_EXCL,0600)));
    check(ACTION("acl-tree","photos","u:alice:rwx"),"200 OK","done");
    assert(count_in_log("setfacl -m u:1001:rwx -- /dev/fd/")==2);
    check(ACTION("acl-tree","photos","d:u:alice:remove"),"200 OK","done");
    assert(count_in_log("setfacl -x d:u:1001 -- /dev/fd/")==1);
    close(broker_fd);
    assert(waitpid(broker_pid,NULL,0)==broker_pid);
    broker_fd=-1;
    unsetenv("HEMLIN_BROKER_FOLDER");
    unsetenv("HEMLIN_BROKER_ACTIONS");
    unsetenv("HEMLIN_BROKER_USERS");
    setenv("PATH",saved_path,1);
    free(saved_path);
    assert(!unlink(acltool) && !unlink(child));
    check("DELETE /api/shares/photos HTTP/1.1\r\nAuthorization: Bearer " TEST_TOKEN "\r\n\r\n","200 OK","done");
    assert(!rmdir(folder)); /* imported directories survive unsharing */
    reset_log();
    check(ACTION("permission","data","wheel"),"400","Invalid");
    check(ACTION("permission","data","nas_team"),"200 OK","done");
    check(ACTION("config-backup","portal",""),"200 OK","done");
    check(shares_get,"200 OK","\"smb_group\":\"nas_team\"");
    sf=fopen(path,"r");
    assert(sf);
    sn=fread(state,1,sizeof(state)-1,sf);
    state[sn]=0;
    fclose(sf);
    assert(strstr(state,"valid users = +nas_team\n"));
    check(ACTION("permission","data",""),"200 OK","done");
    check(ACTION("config-restore","portal",""),"200 OK","done");
    check(shares_get,"200 OK","\"smb_group\":\"nas_team\"");
    snprintf(path,sizeof path,"%s/backup.json",dir);
    sf=fopen(path,"w");
    assert(sf);
    fputs("{\"users\":[],\"disks\":[],\"shares\":[{\"name\":\"../bad\",\"disk\":\"data0\"}]}",sf);
    fclose(sf);
    check(ACTION("config-restore","portal",""),"200 OK","\"state\":\"error\"");
    check(shares_get,"200 OK","\"smb_group\":\"nas_team\"");
    assert(!unlink(path));
    check(ACTION("permission","data",""),"200 OK","done");
    unsetenv("HEMLIN_ROLE");
    assert(!unlink(getenv("HEMLIN_ADMIN_TOKEN_FILE")));
    unsetenv("HEMLIN_ADMIN_TOKEN_FILE");
    snprintf(path, sizeof(path), "%s/state.json", dir);
    sf = fopen(path, "r");
    assert(sf);
    sn = fread(state, 1, sizeof(state) - 1, sf);
    state[sn] = 0;
    fclose(sf);
    assert(strstr(state, "\"smb_read_only\":true"));
    check("POST /api/smb/data HTTP/1.1\r\n\r\n{\"read_only\":false}", "200 OK", "\"state\":\"done\"");
    snprintf(path, sizeof(path), "%s/exports/hemlin.exports", dir);
    sf = fopen(path, "r");
    assert(sf);
    sn = fread(state, 1, sizeof(state) - 1, sf);
    state[sn] = 0;
    fclose(sf);
    snprintf(expect, sizeof(expect), "%s/mnt/data0/data *(rw,sync,no_subtree_check)\n", dir);
    assert(strstr(state, expect));
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\"}", "409", "share already exists");
    /* a conflicting duplicate row for the same target stays ambiguous */
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "w");
    assert(pf);
    fprintf(pf, "/dev/loop9 %s ext4 rw 0 0\n/dev/loop8 %s ext4 rw 0 0\n",
            data0mnt, data0mnt);
    fclose(pf);
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data2\",\"disk\":\"data0\"}", "409", "mount unavailable");
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "w");
    assert(pf);
    fprintf(pf, "/dev/loop9 %s ext4 rw 0 0\n", data0mnt);
    fclose(pf);
    /* the disk cannot leave while a share points at it */
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "409", "still has shares");
    check("DELETE /api/shares/data HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    check(shares_get, "200 OK", "{\"shares\":[]}");
    sf = fopen(path, "r");
    assert(sf);
    sn = fread(state, 1, sizeof(state) - 1, sf);
    state[sn] = 0;
    fclose(sf);
    assert(!strstr(state, "mnt/data0/data *(rw"));
    assert(!strstr(read_log(), "exportfs"));
    snprintf(path, sizeof(path), "%s/smbcontrol", dir);
    assert(!symlink(argv[0], path));
    snprintf(path, sizeof(path), "%s/setfacl", dir);
    assert(!symlink(argv[0], path));
    snprintf(expect, sizeof(expect), "%s:%s", dir, getenv("PATH"));
    setenv("PATH", expect, 1);
    setenv("HEMLIN_NFS_DIR", dir, 1);
    setenv("HEMLIN_SAMBA_DIR", dir, 1);
    setenv("HEMLIN_ACL_GROUP", "staff", 1);
    const char *add = "POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\"}";
    setenv("FAIL_TOOL", "setfacl", 1);
    check(add, "200 OK", "failed at setfacl");
    check(shares_get, "200 OK", "{\"shares\":[]}");
    setenv("FAIL_TOOL", "exportfs", 1);
    check(add, "200 OK", "failed at NFS");
    check("GET /api/onboarding HTTP/1.1\r\n\r\n", "200 OK", "\"publication\":\"error\"");
    unsetenv("FAIL_TOOL");
    assert(!exports_apply(true));
    check("GET /api/onboarding HTTP/1.1\r\n\r\n", "200 OK", "\"publication\":\"ready\"");
    assert(count_in_log("setfacl -m") == 3);
    snprintf(expect, sizeof(expect), "setfacl -m g:staff:rwx,d:g:staff:rwx -- %s/mnt/data0/data\n", dir);
    assert(strstr(read_log(), expect));
    /* published fragments are world-readable (the srvsvc pipe reads them
     * without dac_override); the private state copies stay owner-only */
    struct stat fst;
    snprintf(path, sizeof(path), "%s/exports/hemlin.exports", dir);
    assert(!stat(path, &fst) && (fst.st_mode & 0777) == 0600);
    snprintf(path, sizeof(path), "%s/exports/hemlin.conf", dir);
    assert(!stat(path, &fst) && (fst.st_mode & 0777) == 0600);
    snprintf(path, sizeof(path), "%s/hemlin.exports", dir);
    assert(!stat(path, &fst) && (fst.st_mode & 0777) == 0644);
    snprintf(path, sizeof(path), "%s/hemlin.conf", dir);
    assert(!stat(path, &fst) && (fst.st_mode & 0777) == 0644);
    for (int pass = 0; pass < 2; pass++) {
        if (pass) check("DELETE /api/shares/data HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
        assert(count_in_log("exportfs -r\n") == pass + 2);
        assert(count_in_log("smbcontrol smbd reload-config\n") == pass + 2);
        for (int smb = 0; smb < 2; smb++) {
            snprintf(path, sizeof(path), "%s/hemlin.%s", dir, smb ? "conf" : "exports");
            sf = fopen(path, "r");
            assert(sf);
            state[fread(state, 1, sizeof(state)-1, sf)] = 0;
            fclose(sf);
            assert((strstr(state, "mnt/data0/data") != NULL) == !pass);
            if (smb && !pass) assert(strstr(state, "[data]\n    path = ") && strstr(state, "guest ok = no"));
            if (pass) remove(path);
        }
    }
    /* HEMLIN_SELINUX_CONTEXT labels new share dirs and fresh mounts;
     * reconcile re-labels the managed disks on start. */
    setenv("HEMLIN_SELINUX_CONTEXT", "samba_share_t", 1);
    snprintf(path, sizeof(path), "%s/chcon", dir);
    assert(!symlink(argv[0], path));
    reset_log();
    check(add, "200 OK", "\"state\":\"done\"");
    snprintf(expect, sizeof(expect), "chcon -R -t samba_share_t -- %s/mnt/data0/data\n", dir);
    assert(strstr(read_log(), expect));
    setenv("FAIL_TOOL", "chcon", 1);
    check("DELETE /api/shares/data HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    check(add, "200 OK", "failed at label");
    check(shares_get, "200 OK", "{\"shares\":[]}");
    unsetenv("FAIL_TOOL");
    setenv("HEMLIN_LOSETUP_BACKING", data0img, 1);
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
    unsetenv("HEMLIN_LOSETUP_BACKING");
    reset_log();
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":64}",
          "200 OK", "\"state\":\"done\"");
    snprintf(expect, sizeof(expect), "chcon -R -t samba_share_t -- %s/mnt/data0\n", dir);
    assert(strstr(read_log(), expect));
    /* cold-boot retry: an unmounted disk re-enters the mount pass until
     * the attempts budget is spent — device registration settles late */
    snprintf(path, sizeof(path), "%s/mounts", dir);
    assert(!truncate(path, 0));
    setenv("HEMLIN_RECONCILE_ATTEMPTS", "3", 1);
    setenv("HEMLIN_RECONCILE_DELAY_US", "1000", 1);
    setenv("FAIL_TOOL", "mount", 1);
    reset_log();
    state_reconcile();
    assert(count_in_log(attach) == 3);
    assert(count_in_log(mounted) == 3);
    unsetenv("FAIL_TOOL");
    setenv("HEMLIN_RECONCILE_ATTEMPTS", "1", 1);
    setenv("HEMLIN_RECONCILE_DELAY_US", "0", 1);
    /* reconcile re-labels the mounted disk at start */
    setenv("HEMLIN_LOSETUP_BACKING", data0img, 1);
    snprintf(path, sizeof(path), "%s/mounts", dir);
    pf = fopen(path, "a");
    assert(pf);
    fprintf(pf, "/dev/loop9 %s/mnt/data0 ext4 rw 0 0\n", dir);
    fclose(pf);
    reset_log();
    state_reconcile();
    assert(strstr(read_log(), expect));
    unsetenv("HEMLIN_SELINUX_CONTEXT");
    snprintf(path, sizeof(path), "%s/chcon", dir);
    unlink(path);
    unsetenv("HEMLIN_NFS_DIR");
    unsetenv("HEMLIN_SAMBA_DIR");
    unsetenv("HEMLIN_ACL_GROUP");
    snprintf(path, sizeof(path), "%s/smbcontrol", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/setfacl", dir);
    unlink(path);
    setenv("HEMLIN_LOSETUP_BACKING", data0img, 1);
    check("DELETE /api/disks/data0 HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");

    /* onboarding: derived from state, drives the first boot */
    const char *onb = "GET /api/onboarding HTTP/1.1\r\n\r\n";
    check(onb, "200 OK", "\"complete\":false");
    check(onb, "200 OK", "\"next\":\"user\"");
    check(onb, "200 OK", "{\"name\":\"user\",\"done\":false");
    check(onb, "200 OK", "\"create or repair a share\"}]}");
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"ferrit\"}", "200 OK", "\"state\":\"done\"");
    check(onb, "200 OK", "\"next\":\"user\"");
    pf = fopen(getenv("HEMLIN_PASSWD"), "a");
    assert(pf);
    fputs("ferrit:x:1002:1002::/home/ferrit:/bin/sh\n", pf);
    fclose(pf);
    check(onb, "200 OK", "\"next\":\"disk\"");
    check("POST /api/disks HTTP/1.1\r\n\r\n{\"name\":\"data0\",\"size_mb\":64}",
          "200 OK", "\"state\":\"done\"");
    check(onb, "200 OK", "\"next\":\"share\"");
    check("POST /api/shares HTTP/1.1\r\n\r\n{\"name\":\"data\",\"disk\":\"data0\"}",
          "200 OK", "\"state\":\"done\"");
    check(onb, "200 OK", "\"complete\":true");
    check(onb, "200 OK", "\"next\":null");
    check(onb, "200 OK", "\"publication\":\"disabled\"");
    /* Simulate cold start with an unacknowledged worker request. */
    int next=JOB_NEXT;
    assert(job_start("scrub","tank"));
    for (int i=0;i<MAX_JOBS;i++) free(JOBS[i].output);
    memset(JOBS,0,sizeof JOBS);
    JOB_NEXT=1;
    state_free(&STATE);
    assert(state_load("state.json") && jobs_load() && JOB_NEXT==next+1);
    assert(!strcmp(JOBS[(next-1)%MAX_JOBS].state,"interrupted"));
    assert(!strcmp(JOBS[(next-2)%MAX_JOBS].state,"done"));
    check(onb, "200 OK", "\"complete\":true");
    check("GET /api/jobs HTTP/1.1\r\n\r\n","200 OK","\"target\":\"tank\",\"state\":\"interrupted\"");
    snprintf(path,sizeof path,"%s/jobs.json",dir);
    assert(!unlink(path) && !mkdir(path,0700));
    reset_log();
    check("POST /api/users HTTP/1.1\r\n\r\n{\"name\":\"blocked\"}","503","journal");
    assert(!strstr(read_log(),"useradd") && !rmdir(path));
    setenv("HEMLIN_LOSETUP_BACKING", ghostimg, 1);
    check(onb, "200 OK", "\"next\":\"disk\"");
    unlink(data0img);

    check("GET /api/health HTTP/1.1\r\n\r\n", "200 OK", "\"ok\":true");
    check("GET /api/health HTTP/1.1\r\n\r\n", "200 OK", "\"name\":\"hemlin\"");

    /* Boot metadata (Phase A1): read-only /run flags decide installer vs
     * installed. HEMLIN_RUN_DIR points the reader at a private directory;
     * nothing here may disturb the state fixtures. */
    const char *health_get = "GET /api/health HTTP/1.1\r\n\r\n";
    const char *system_get = "GET /api/system HTTP/1.1\r\n\r\n";
    setenv("HEMLIN_RUN_DIR", dir, 1);
    check(health_get, "200 OK", "\"version\":\"0.4.2\",\"mode\":\"unknown\"");
    check(health_get, "200 OK", "\"installed\":false");
    check(health_get, "200 OK", "\"copytoram\":false");
    check(health_get, "200 OK", "\"boot_source\":null}");
    snprintf(path,sizeof path,"%s/hemlin-mode",dir);
    assert(!symlink("missing",path) && !live_boot() && !unlink(path));
    pf=fopen(path,"w");
    assert(pf && fwrite("live\0extra",1,10,pf)==10 && !fclose(pf));
    assert(!live_boot() && !unlink(path));
    snprintf(path, sizeof(path), "%s/hemlin-mode", dir);
    pf = fopen(path, "w");
    assert(pf);
    fputs("live\n", pf);
    fclose(pf);
    snprintf(path, sizeof(path), "%s/hemlin-copytoram", dir);
    pf = fopen(path, "w");
    assert(pf);
    fputs("1\n", pf);
    fclose(pf);
    snprintf(path, sizeof(path), "%s/hemlin-live-source", dir);
    pf = fopen(path, "w");
    assert(pf);
    fputs(" /dev/sr0 \n", pf);
    fclose(pf);
    check(health_get, "200 OK", "\"mode\":\"installer\"");
    check(health_get, "200 OK", "\"installed\":false");
    check(health_get, "200 OK", "\"copytoram\":true");
    check(health_get, "200 OK", "\"boot_source\":\"/dev/sr0\"");
    check(system_get, "200 OK", "\"mode\":\"installer\"");
    check(system_get, "200 OK", "\"copytoram\":true");
    pid_t setup=fork();
    assert(setup>=0);
    if (!setup) { installer_fixture(dir,argv[0]); _exit(0); }
    int setup_result;
    assert(waitpid(setup,&setup_result,0)==setup && !setup_result);
    snprintf(path, sizeof(path), "%s/slot", dir);
    pf = fopen(path, "w");
    assert(pf);
    fputs("A\n", pf);
    fclose(pf);
    /* An installed slot always disables setup, including conflicting flags. */
    check(system_get, "200 OK", "\"mode\":\"installed\"");
    check(system_get, "200 OK", "\"installed\":true");
    check(RUN_SETUP,"403","Live setup");
    snprintf(path, sizeof(path), "%s/hemlin-mode", dir);
    assert(!unlink(path));
    check(system_get, "200 OK", "\"mode\":\"installed\"");
    snprintf(path, sizeof(path), "%s/slot", dir);
    assert(!unlink(path));
    check(system_get, "200 OK", "\"mode\":\"unknown\"");
    setenv("HEMLIN_ROLE", "nas-full", 1);
    check(system_get, "200 OK", "\"mode\":\"nas-full\"");
    unsetenv("HEMLIN_ROLE");
    snprintf(path, sizeof(path), "%s/hemlin-copytoram", dir);
    assert(!unlink(path));
    snprintf(path, sizeof(path), "%s/hemlin-live-source", dir);
    assert(!unlink(path));
    unsetenv("HEMLIN_RUN_DIR");
    /* blood-web proof page: assets resolve under the served HTML's
     * directory; a miss or a traversal is a plain 404. */
    WEB_HTML = web_load();
    assert(WEB_HTML);
    check_asset("/portal/assets/live.", "application/wasm");
    check_asset("/portal/assets/blood-dom.", "text/javascript");
    check_asset("/portal/assets/nas.", "text/javascript");
    check("GET /portal/manage/ HTTP/1.1\r\n\r\n","200 OK","data-nas=\"manage\"");
    check_asset("/portal/assets/portal.", "text/css");
    check("GET /portal/inventory/ HTTP/1.1\r\n\r\n", "200 OK", "Devices reported");
    check("GET /portal/disks/ HTTP/1.1\r\n\r\n", "200 OK", "Manage data volumes");
    check("GET /portal/shares/ HTTP/1.1\r\n\r\n", "200 OK", "Create a directory");
    check("GET / HTTP/1.1\r\n\r\n", "200 OK", "/portal/assets/live.");
    check("GET /?tab=health&range=5 HTTP/1.1\r\n\r\n","200 OK","data-nas=\"overview\"");
    check("GET /portal/ HTTP/1.1\r\n\r\n", "200 OK", "/portal/users/");
    check("GET /portal/users/?test HTTP/1.1\r\n\r\n", "200 OK", "Compare managed accounts");
    check("GET /portal/jobs HTTP/1.1\r\n\r\n", "200 OK", "Run a diagnostic");
    setenv("HEMLIN_ROLE", "cloud-base", 1);
    check("GET /api/system HTTP/1.1\r\n\r\n", "200 OK", "\"writes_allowed\":false");
    check("GET /api/system HTTP/1.1\r\n\r\n", "200 OK", "\"lsblk\":true");
    check(JOB("lsblk"), "403", "Read-only");
    setenv("HEMLIN_ROLE", "unrecognized", 1);
    check(JOB("lsblk"), "403", "Read-only");
    setenv("HEMLIN_ROLE", "nas-full", 1);
    check("GET /api/system HTTP/1.1\r\n\r\n", "200 OK", "\"writes_allowed\":true");
    setenv("HEMLIN_ROLE", "sbc-minimal", 1);
    check("DELETE /api/users/admin HTTP/1.1\r\n\r\n", "403", "Read-only");
    unsetenv("HEMLIN_ROLE");
    /* Keep the tool fixture's view stable when the development host has
     * Samba or other optional tools installed. */
    snprintf(path,sizeof path,"%s:%s",dir,getenv("PATH"));
    setenv("PATH",path,1);
    check("GET /portal/index.html HTTP/1.1\r\n\r\n", "200 OK", "text/html");
    check("GET /portal/assets/nope.js HTTP/1.1\r\n\r\n", "404", "not found");
    check("GET /portal/../web/index.html HTTP/1.1\r\n\r\n", "404", "not found");
    char saved_root[sizeof WEB_ROOT];
    strcpy(saved_root,WEB_ROOT);
    assert(strlen(dir)<sizeof WEB_ROOT);
    strcpy(WEB_ROOT,dir);
    snprintf(path,sizeof path,"%s/assets",dir);
    assert(!symlink(".",path));
    check("GET /portal/assets/jobs.json HTTP/1.1\r\n\r\n","404","not found");
    assert(!unlink(path) && !mkdir(path,0700));
    char linked[1024];
    snprintf(linked,sizeof linked,"%s/assets/link.js",dir);
    assert(!symlink("../jobs.json",linked));
    check("GET /portal/assets/link.js HTTP/1.1\r\n\r\n","404","not found");
    assert(!unlink(linked) && !rmdir(path));
    strcpy(WEB_ROOT,saved_root);

    /* bounded read-only log search (D21): fixed source allowlist,
     * symlink rejection, case-insensitive URL-decoded filter, limit. */
    char *realdir = realpath(dir, NULL);
    assert(realdir);
    char lsys[256], lauth[256], llink[256];
    snprintf(lsys, sizeof lsys, "%s/sys.log", realdir);
    snprintf(lauth, sizeof lauth, "%s/auth.log", realdir);
    snprintf(llink, sizeof llink, "%s/stor.link", realdir);
    free(realdir);
    pf = fopen(lsys, "w"); assert(pf);
    fprintf(pf, "kernel: nvme0n1 ready\nkernel: eth0 link up\n");
    fclose(pf);
    pf = fopen(lauth, "w"); assert(pf);
    fprintf(pf, "sshd: Accepted publickey for root\nsshd: Failed password for bob\n");
    fclose(pf);
    assert(symlink(lsys, llink) == 0);
    setenv("HEMLIN_LOG_SYSTEM", lsys, 1);
    setenv("HEMLIN_LOG_AUTH", lauth, 1);
    setenv("HEMLIN_LOG_SERVICE", "/nonexistent/hemlin-nasd.log", 1);
    setenv("HEMLIN_LOG_STORAGE", llink, 1);
    check("GET /api/logs HTTP/1.1\r\n\r\n", "200 OK", "\"system\":true,\"auth\":true,\"service\":false,\"storage\":false");
    check("GET /api/logs?source=system HTTP/1.1\r\n\r\n", "200 OK", "nvme0n1 ready");
    check("GET /api/logs?source=auth&q=accepted%20publickey HTTP/1.1\r\n\r\n", "200 OK", "Accepted publickey for root");
    check("GET /api/logs?source=all&limit=1 HTTP/1.1\r\n\r\n", "200 OK", "Failed password for bob");
    check("GET /api/logs?source=bogus HTTP/1.1\r\n\r\n", "400", "Invalid log source");
    check("GET /api/logs?limit=999 HTTP/1.1\r\n\r\n", "400", "Invalid log limit");
    unsetenv("HEMLIN_LOG_SYSTEM");
    unsetenv("HEMLIN_LOG_AUTH");
    unsetenv("HEMLIN_LOG_SERVICE");
    unsetenv("HEMLIN_LOG_STORAGE");
    unlink(lsys);
    unlink(lauth);
    unlink(llink);
    snprintf(path, sizeof(path), "%s/state.json", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/state.json.tmp", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/passwd", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/mounts", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/log", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/dev/loop9", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/dev", dir);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/exports/hemlin.exports", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/exports/hemlin.conf", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/exports", dir);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/mnt/data0/data", dir);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/mnt/data0", dir);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/mnt", dir);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/disks", dir);
    rmdir(path);
    rmdir(dir);
    puts("host tests passed");
}
