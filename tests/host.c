#include "../nasd/ferritin_host.c"
#include <assert.h>

/* The test binary also stands in for lsblk on a private PATH. */
static int fixture(int argc, char **argv) {
    assert(argc == 6 && !strcmp(argv[1], "-P") && !strcmp(argv[2], "-b"));
    assert(!strcmp(argv[5], "NAME,SIZE,TYPE,MOUNTPOINT,TRAN,MODEL"));
    const char *mode = getenv("FIXTURE");
    if (!strcmp(mode, "fail")) return 2;
    if (!strcmp(mode, "invalid")) return puts("NAME=\"x\" SIZE=\"bad\" TYPE=\"disk\"") < 0;
    puts("NAME=\"vda\" SIZE=\"8589934592\" TYPE=\"disk\" MOUNTPOINT=\"\" TRAN=\"\" MODEL=\"VM disk\"");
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
}

#define JOB(v) "POST /api/jobs HTTP/1.1\r\n\r\n{\"verb\":\"" v "\"}"
int main(int argc, char **argv) {
    if (argc > 1) return fixture(argc, argv);
    const char *inventory = "GET /api/inventory HTTP/1.1\r\n\r\n";
    setenv("FIXTURE", "ok", 1);
    check(inventory, "200 OK", "\"size\":8589934592");
    check(JOB("lsblk"), "200 OK", "\"state\":\"done\"");
    check(JOB("unknown"), "404", "unknown verb");
    check("POST /api/jobs-extra HTTP/1.1\r\n\r\n", "404", "error");
    setenv("FIXTURE", "fail", 1);
    check(inventory, "503", "unavailable");
    check(JOB("lsblk"), "200 OK", "\"state\":\"error\"");
    check("GET /api/jobs HTTP/1.1\r\n\r\n", "200 OK", "\"state\":\"error\"");
    setenv("FIXTURE", "invalid", 1);
    check(inventory, "503", "invalid disk inventory");
    check("GET /api/health HTTP/1.1\r\n\r\n", "200 OK", "\"ok\":true");
    puts("host tests passed");
}
