#include "../nasd/ferritin_host.c"
#include <assert.h>

/* The test binary also stands in for lsblk and the Phase-2 write verbs on
 * a private PATH (symlinked per tool name by scripts/test-host.sh). */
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
    const char *log = getenv("FERRITIN_FIXTURE_LOG");
    if (!log || !*log) return;
    FILE *f = fopen(log, "a");
    if (!f) return;
    fprintf(f, "%s", tool);
    for (int i = 1; i < argc; i++) fprintf(f, " %s", argv[i]);
    fputc('\n', f);
    fclose(f);
}

static void reset_log(void) {
    const char *log = getenv("FERRITIN_FIXTURE_LOG");
    if (log && *log) {
        FILE *f = fopen(log, "w");
        if (f) fclose(f);
    }
}

static char *read_log(void) {
    const char *log = getenv("FERRITIN_FIXTURE_LOG");
    if (!log || !*log) return strdup("");
    FILE *f = fopen(log, "r");
    if (!f) return strdup("");
    static char buf[65536];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

static void check(const char *request, const char *status, const char *body) {
    int fds[2];
    assert(pipe(fds) == 0);
    handle_client(fds[1], request, strlen(request));
    char buf[4096];
    ssize_t n = read(fds[0], buf, sizeof(buf)-1);
    assert(n > 0);
    buf[n] = 0;
    close(fds[0]);
    if (!strstr(buf, status) || !strstr(buf, body)) {
        fprintf(stderr, "check failed for %.60s\nexpected: %s / %s\ngot:\n%s\n",
                request, status, body, buf);
    }
    assert(strstr(buf, status) && strstr(buf, body));
    if (!strcmp(status, "503")) assert(!strstr(buf, "\"devices\""));
}

#define JOB(v) "POST /api/jobs HTTP/1.1\r\n\r\n{\"verb\":\"" v "\"}"
#define USERS_GET "GET /api/users HTTP/1.1\r\n\r\n"
int main(int argc, char **argv) {
    const char *tool = tool_name(argv[0]);
    if (argc > 1) {
        if (!strcmp(tool, "lsblk")) return fixture(argc, argv);
        record(tool, argc, argv);
        if (!strcmp(tool, "losetup")) {
            for (int i = 1; i < argc; i++)
                if (!strcmp(argv[i], "--show") || !strcmp(argv[i], "-s")) {
                    puts("/dev/loop9");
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
    char tpl[] = "/tmp/frt-test.XXXXXX";
    char *dir = mkdtemp(tpl);
    assert(dir);
    char path[512];
    snprintf(path, sizeof(path), "%s/passwd", dir);
    FILE *pf = fopen(path, "w");
    assert(pf);
    fputs("root:x:0:0:root:/root:/bin/sh\n", pf);
    fclose(pf);
    setenv("FERRITIN_STATE", dir, 1);
    setenv("FERRITIN_PASSWD", path, 1);
    snprintf(path, sizeof(path), "%s/log", dir);
    setenv("FERRITIN_FIXTURE_LOG", path, 1);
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
    check("DELETE /api/users/bob HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"done\"");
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

    check("GET /api/health HTTP/1.1\r\n\r\n", "200 OK", "\"ok\":true");
    snprintf(path, sizeof(path), "%s/state.json", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/state.json.tmp", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/passwd", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/log", dir);
    remove(path);
    rmdir(dir);
    puts("host tests passed");
}