/*
 * ferritin_host.c — unprivileged Ferritin NAS host layer.
 *
 * PoC shape: one process, two halves. This C file is the host service the
 * Blood control plane (nasd/main.blood) calls through frt_srv_*; it owns
 * HTTP, read-only diagnostic commands and the portal files.
 * Privileged operations must stay outside this process.
 *
 * Verb allowlist (compile-time, argv arrays — never shell-interpolated
 * from HTTP): lsblk, df, uptime, free, meminfo, zpool-status.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define FRT_VERSION "0.1.0"
#define FRT_PORT 8199
#define MAX_JOBS 16
#define REQ_BUF 8192
#define OUT_BUF (1 << 20)

/* ------------------------------------------------------------------ */
/* verbs                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    const char *name;
    char *argv[7];
} Verb;

static const Verb VERBS[] = {
    {"lsblk", {"lsblk", "-P", "-b", "-n", "-o",
               "NAME,SIZE,TYPE,MOUNTPOINT,TRAN,MODEL,PKNAME,RO"}},
    {"df", {"df", "-B1", "-P"}},
    {"uptime", {"uptime"}},
    {"free", {"free", "-b"}},
    {"meminfo", {"meminfo"}},
    {"zpool", {"zpool", "status"}},
};

static const Verb *verb_find(const char *name) {
    for (size_t i = 0; i < sizeof VERBS / sizeof *VERBS; i++)
        if (strcmp(VERBS[i].name, name) == 0) return &VERBS[i];
    return NULL;
}

/* NULL means failure, including truncated output. Never parse diagnostics. */
static char *verb_run(const Verb *v) {
    int pipefd[2];
    if (pipe(pipefd) < 0) return NULL;
    pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(126);
        close(pipefd[1]);
        execvp(v->argv[0], v->argv);
        _exit(127);
    }
    close(pipefd[1]);
    if (pid < 0) { close(pipefd[0]); return NULL; }
    char *out = malloc(OUT_BUF);
    size_t len = 0;
    while (out && len < OUT_BUF) {
        ssize_t n = read(pipefd[0], out + len, OUT_BUF - len);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { free(out); out = NULL; break; }
        if (!n) break;
        len += (size_t)n;
    }
    close(pipefd[0]);
    int status;
    pid_t waited;
    do { waited = waitpid(pid, &status, 0); } while (waited < 0 && errno == EINTR);
    if (!out || len == OUT_BUF || memchr(out, '\0', len) ||
        waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status)) {
        free(out);
        return NULL;
    }
    out[len] = 0;
    return out;
}

static char *meminfo_run(void) {
    char *out = malloc(4096);
    size_t len = 0;
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f || !out) { if (f) fclose(f); free(out); return NULL; }
    char l[256];
    while (fgets(l, sizeof(l), f)) {
        if (strncmp(l, "MemTotal", 8) == 0 || strncmp(l, "MemAvailable", 12) == 0 ||
            strncmp(l, "SwapTotal", 9) == 0) {
            int n = snprintf(out + len, 4096 - len, "%s", l);
            if (n > 0) len += (size_t)n;
        }
    }
    fclose(f);
    return out;
}

/* ------------------------------------------------------------------ */
/* json helpers                                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    char *buf;
    size_t len, cap;
} JBuf;

static void jb_ensure(JBuf *j, size_t need) {
    if (j->len + need + 1 <= j->cap) return;
    size_t cap = j->cap ? j->cap * 2 : 4096;
    while (cap < j->len + need + 1) cap *= 2;
    j->buf = realloc(j->buf, cap);
    j->cap = cap;
}

static void jb_add(JBuf *j, const char *fmt, ...) {
    va_list ap;
    jb_ensure(j, 256);
    va_start(ap, fmt);
    int n = vsnprintf(j->buf + j->len, j->cap - j->len, fmt, ap);
    va_end(ap);
    if (n > 0) j->len += (size_t)n;
}

static void jb_str(JBuf *j, const char *s) {
    jb_add(j, "\"");
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') jb_add(j, "\\%c", *s);
        else if (*s == '\n') jb_add(j, "\\n");
        else if ((unsigned char)*s < 0x20) jb_add(j, "\\u%04x", *s);
        else jb_add(j, "%c", *s);
    }
    jb_add(j, "\"");
}

/* ------------------------------------------------------------------ */
/* jobs                                                                */
/* ------------------------------------------------------------------ */

typedef struct {
    int id;
    char verb[24];
    char state[12];   /* running | done | error */
    long long started_ms;
    long long ended_ms;
    char *output;
} Job;

static Job JOBS[MAX_JOBS];
static int JOB_NEXT = 1;

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static Job *job_start(const char *verb) {
    Job *j = &JOBS[(JOB_NEXT - 1) % MAX_JOBS];
    free(j->output);
    j->id = JOB_NEXT++;
    snprintf(j->verb, sizeof(j->verb), "%s", verb);
    snprintf(j->state, sizeof(j->state), "running");
    j->started_ms = now_ms();
    j->ended_ms = 0;
    j->output = NULL;
    return j;
}

static void job_finish(Job *j, char *output, bool ok) {
    j->output = output;
    snprintf(j->state, sizeof(j->state), "%s", ok ? "done" : "error");
    j->ended_ms = now_ms();
}

/* ------------------------------------------------------------------ */
/* responses                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    int fd;
    JBuf body;
    const char *ctype;
    int status;
} Resp;

static void resp_init(Resp *r, int fd) {
    r->fd = fd;
    r->body.buf = NULL;
    r->body.len = r->body.cap = 0;
    r->ctype = "application/json";
    r->status = 200;
}

static void resp_free(Resp *r) { free(r->body.buf); }

static void resp_send(Resp *r) {
    char head[256];
    int hn = snprintf(head, sizeof(head),
                      "HTTP/1.1 %d %s\r\nContent-Type: %s\r\n"
                      "Content-Length: %zu\r\nConnection: close\r\n"
                      "Cache-Control: no-store\r\n\r\n",
                      r->status, r->status == 200 ? "OK" : "Error", r->ctype, r->body.len);
    ssize_t w = write(r->fd, head, (size_t)hn);
    (void)w;
    if (r->body.len) {
        w = write(r->fd, r->body.buf, r->body.len);
        (void)w;
    }
}

/* ------------------------------------------------------------------ */
/* routes                                                              */
/* ------------------------------------------------------------------ */

static void route_health(Resp *r) {
    jb_add(&r->body, "{\"ok\":true,\"name\":\"ferritin\",\"version\":\"%s\"}",
           FRT_VERSION);
}

/* util-linux --pairs hex-escapes unsafe characters. Keep that representation
 * for display. Consume every field in order, without truncating long values. */
static bool inventory_row(JBuf *body, char *line) {
    static const char *keys[] = {
        "NAME", "SIZE", "TYPE", "MOUNTPOINT", "TRAN", "MODEL", "PKNAME", "RO"
    };
    char *values[sizeof keys / sizeof *keys];
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        if (i && *line++ != ' ') return false;
        size_t len = strlen(keys[i]);
        if (strncmp(line, keys[i], len) || strncmp(line + len, "=\"", 2)) return false;
        values[i] = line + len + 2;
        char *end = strchr(values[i], '"');
        if (!end) return false;
        *end = '\0';
        line = end + 1;
    }
    if (*line || !*values[0] || !*values[2]) return false;
    const char *size = values[1], *ro = values[7];
    if (!*size || (size[0] == '0' && size[1]) ||
        strspn(size, "0123456789") != strlen(size)) return false;
    errno = 0;
    (void)strtoull(size, NULL, 10);
    if (errno || (strcmp(ro, "0") && strcmp(ro, "1"))) return false;

    jb_add(body, "{\"name\":");
    jb_str(body, values[0]);
    jb_add(body, ",\"size\":%s,\"type\":", size);
    jb_str(body, values[2]);
    jb_add(body, ",\"mountpoint\":");
    jb_str(body, values[3]);
    jb_add(body, ",\"tran\":");
    jb_str(body, values[4]);
    jb_add(body, ",\"model\":");
    jb_str(body, values[5]);
    jb_add(body, ",\"parent\":");
    jb_str(body, values[6]);
    jb_add(body, ",\"read_only\":%s}", *ro == '1' ? "true" : "false");
    return true;
}

static void route_inventory(Resp *r) {
    const Verb *v = verb_find("lsblk");
    char *out = verb_run(v);
    if (!out) {
        r->status = 503;
        jb_add(&r->body, "{\"error\":\"disk inventory unavailable\"}");
        return;
    }
    jb_add(&r->body, "{\"devices\":[");
    char *line = out;
    while (*line) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        if (line != out) jb_add(&r->body, ",");
        if (!nl || !inventory_row(&r->body, line)) {
            r->status = 503;
            r->body.len = 0;
            jb_add(&r->body, "{\"error\":\"invalid disk inventory\"}");
            free(out);
            return;
        }
        line = nl + 1;
    }
    jb_add(&r->body, "]}");
    free(out);
}

/* Offline diagnostics use exactly the same snapshot as the portal. */
uint8_t frt_srv_inventory(void) {
    Resp r;
    resp_init(&r, -1);
    route_inventory(&r);
    bool written = puts(r.body.buf) >= 0 && fflush(stdout) == 0;
    resp_free(&r);
    return r.status == 200 && written ? 0 : 1;
}

static void route_system(Resp *r) {
    long long mem_total = 0, mem_avail = 0;
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char l[256];
        while (fgets(l, sizeof(l), f)) {
            long long v;
            if (sscanf(l, "MemTotal: %lld", &v) == 1) mem_total = v * 1024;
            else if (sscanf(l, "MemAvailable: %lld", &v) == 1) mem_avail = v * 1024;
        }
        fclose(f);
    }
    double up = 0;
    f = fopen("/proc/uptime", "r");
    if (f) { if (fscanf(f, "%lf", &up) != 1) up = 0; fclose(f); }
    double l1 = 0, l5 = 0, l15 = 0;
    f = fopen("/proc/loadavg", "r");
    if (f) { if (fscanf(f, "%lf %lf %lf", &l1, &l5, &l15) != 3) l1 = l5 = l15 = 0; fclose(f); }
    char host[128] = "";
    gethostname(host, sizeof(host) - 1);
    struct utsname un;
    uname(&un);
    jb_add(&r->body,
           "{\"host\":");
    jb_str(&r->body, host);
    jb_add(&r->body,
           ",\"kernel\":\"%s\",\"mem_total\":%lld,\"mem_avail\":%lld,"
           "\"uptime_s\":%.0f,\"load\":[%.2f,%.2f,%.2f],\"version\":\"%s\"}",
           un.release, mem_total, mem_avail, up, l1, l5, l15, FRT_VERSION);
}

static void route_jobs(Resp *r, const char *verb) {
    if (verb) {
        const Verb *v = verb_find(verb);
        if (!v) {
            r->status = 404;
            jb_add(&r->body, "{\"error\":\"unknown verb\"}");
            return;
        }
        Job *j = job_start(verb);
        char *out = strcmp(verb, "meminfo") == 0 ? meminfo_run() : verb_run(v);
        job_finish(j, out, out != NULL);
        jb_add(&r->body,
               "{\"id\":%d,\"verb\":\"%s\",\"state\":\"%s\",\"ms\":%lld}",
               j->id, j->verb, j->state, j->ended_ms - j->started_ms);
        return;
    }
    jb_add(&r->body, "{\"jobs\":[");
    bool first = true;
    for (int i = 0; i < MAX_JOBS; i++) {
        if (!JOBS[i].output && !JOBS[i].started_ms) continue;
        if (JOBS[i].id == 0) continue;
        if (!first) jb_add(&r->body, ",");
        first = false;
        jb_add(&r->body, "{\"id\":%d,\"verb\":", JOBS[i].id);
        jb_str(&r->body, JOBS[i].verb);
        jb_add(&r->body, ",\"state\":");
        jb_str(&r->body, JOBS[i].state);
        jb_add(&r->body, ",\"ms\":%lld}",
               (JOBS[i].ended_ms ? JOBS[i].ended_ms - JOBS[i].started_ms : 0));
    }
    jb_add(&r->body, "]}");
}

/* ------------------------------------------------------------------ */
/* server loop                                                         */
/* ------------------------------------------------------------------ */

static int LISTEN_FD = -1;
static bool STOPPED = false;
static char *WEB_HTML = NULL;

static char *web_load(void) {
    const char *cands[3];
    const char *env = getenv("FERRITIN_WEB");
    cands[0] = env;
    cands[1] = "web/index.html";
    cands[2] = "/usr/share/ferritin/web/index.html";
    for (int i = 0; i < 3; i++) {
        if (!cands[i]) continue;
        FILE *f = fopen(cands[i], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n <= 0 || n > (4 << 20)) { fclose(f); continue; }
        char *buf = malloc((size_t)n + 1);
        size_t rd = fread(buf, 1, (size_t)n, f);
        buf[rd] = 0;
        fclose(f);
        return buf;
    }
    return NULL;
}

static void handle_client(int fd, const char *req, size_t reqlen) {
    (void)reqlen;
    Resp r;
    resp_init(&r, fd);
    /* request line */
    char method[8] = "", path[512] = "";
    sscanf(req, "%7s %511s", method, path);
    /* body after headers */
    const char *body = strstr(req, "\r\n\r\n");
    body = body ? body + 4 : "";

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/health") == 0) {
        route_health(&r);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/inventory") == 0) {
        route_inventory(&r);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/system") == 0) {
        route_system(&r);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/jobs") == 0) {
        route_jobs(&r, NULL);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/jobs") == 0) {
        /* body: {"verb":"lsblk"} */
        char verb[24] = "";
        const char *q = strstr(body, "\"verb\"");
        if (q) {
            q = strchr(q + 6, '"');
            if (q) {
                const char *s = q + 1;
                const char *e = strchr(s, '"');
                size_t n = e ? (size_t)(e - s) : 0;
                if (n >= sizeof verb) n = sizeof verb - 1;
                memcpy(verb, s, n);
                verb[n] = 0;
            }
        }
        route_jobs(&r, verb[0] ? verb : NULL);
        if (!verb[0]) { r.status = 400; r.body.len = 0; jb_add(&r.body, "{\"error\":\"verb required\"}"); }
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/") == 0 && WEB_HTML) {
        r.ctype = "text/html; charset=utf-8";
        jb_ensure(&r.body, strlen(WEB_HTML) + 1);
        memcpy(r.body.buf, WEB_HTML, strlen(WEB_HTML) + 1);
        r.body.len = strlen(WEB_HTML);
    } else {
        r.status = 404;
        jb_add(&r.body, "{\"error\":\"not found\"}");
    }
    resp_send(&r);
    resp_free(&r);
    close(fd);
}

uint64_t frt_srv_start(int port) {
    signal(SIGPIPE, SIG_IGN);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = getenv("FERRITIN_CONTAINER") ? INADDR_ANY : htonl(INADDR_LOOPBACK);
    sa.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) { perror("bind"); close(fd); return 0; }
    if (listen(fd, 16) < 0) { close(fd); return 0; }
    LISTEN_FD = fd;
    WEB_HTML = web_load();
    return (uint64_t)(intptr_t)0x1e77; /* non-zero handle */
}

uint32_t frt_srv_tick(uint64_t handle) {
    (void)handle;
    if (STOPPED) return 0;
    struct pollfd pfd = {LISTEN_FD, POLLIN, 0};
    int pr = poll(&pfd, 1, 50);
    if (pr <= 0) return 1;
    int cfd = accept(LISTEN_FD, NULL, NULL);
    if (cfd < 0) return 1;
    char req[REQ_BUF];
    ssize_t n = read(cfd, req, sizeof(req) - 1);
    if (n <= 0) { close(cfd); return 1; }
    req[n] = 0;
    handle_client(cfd, req, (size_t)n);
    return 1;
}

void frt_srv_stop(uint64_t handle) {
    (void)handle;
    STOPPED = true;
    if (LISTEN_FD >= 0) close(LISTEN_FD);
    free(WEB_HTML);
}
