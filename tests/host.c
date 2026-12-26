#include "../nasd/ferritin_host.c"
#include <assert.h>

/* The test binary also stands in for lsblk on a private PATH. */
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

static void check(const char *request, const char *status, const char *body) {
    int fds[2];
    assert(pipe(fds) == 0);
    handle_client(fds[1], request, strlen(request));
    char buf[4096];
    ssize_t n = read(fds[0], buf, sizeof(buf)-1);
    assert(n > 0);
    buf[n] = 0;
    close(fds[0]);
    assert(strstr(buf, status) && strstr(buf, body));
    if (!strcmp(status, "503")) assert(!strstr(buf, "\"devices\""));
}

#define JOB(v) "POST /api/jobs HTTP/1.1\r\n\r\n{\"verb\":\"" v "\"}"
int main(int argc, char **argv) {
    if (argc > 1) return fixture(argc, argv);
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
    check("GET /api/health HTTP/1.1\r\n\r\n", "200 OK", "\"ok\":true");
    puts("host tests passed");
}
