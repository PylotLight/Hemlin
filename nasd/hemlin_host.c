/*
 * hemlin_host.c — unprivileged Hemlin NAS host layer.
 *
 * PoC shape: one process, two halves. This C file is the host service the
 * Blood control plane (nasd/main.blood) calls through hemlin_srv_*; it owns
 * HTTP, read-only diagnostic commands and the portal files.
 * Privileged operations must stay outside this process.
 *
 * Verb allowlist (compile-time, argv arrays — never shell-interpolated
 * from HTTP): lsblk, df, uptime, free, meminfo, zpool-status.
 *
 * Phase 2 adds the first writers: users, loop-file data disks and shares.
 * They follow the same pattern — jobs are the only writers, parameterised
 * verbs are argv arrays whose extra elements are charset-validated names,
 * and desired state lives in one atomic state.json under HEMLIN_STATE
 * (default /var/lib/hemlin, the systemd StateDirectory). The storage
 * gates in docs/nas.md still govern real hardware; these verbs drive
 * synthetic loop-file disks on disposable systems.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <arpa/inet.h>
#include <pwd.h>
#include <grp.h>
#ifdef HEMLIN_ISO
#include <crypt.h>
#endif
#ifdef __linux__
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <linux/openat2.h>
#include <dlfcn.h>
#elif defined(__APPLE__)
#include <CommonCrypto/CommonHMAC.h>
#endif
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <sys/file.h>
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
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#if defined(__linux__) && __has_include(<sys/sysmacros.h>)
#include <sys/sysmacros.h>
#endif
#include <sys/wait.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define HEMLIN_VERSION "0.4.2"
#define HEMLIN_PORT 8199
#define MAX_JOBS 16
#define MAX_DISK_MB (16ULL * 1024 * 1024) /* 16 TiB cap on size_mb */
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
    if (n > 0 && (size_t)n >= j->cap - j->len) {
        jb_ensure(j, (size_t)n);
        va_start(ap, fmt);
        n = vsnprintf(j->buf + j->len, j->cap - j->len, fmt, ap);
        va_end(ap);
    }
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
    char state[12];   /* running | done | error | interrupted */
    char target[256];
    long long started_ms;
    long long ended_ms;
    char *output;
} Job;

static Job JOBS[MAX_JOBS];
static int JOB_NEXT = 1;
static bool durable, journal_failed, broker_worker;
static bool jobs_save(void);

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static Job *job_start(const char *verb, const char *target) {
    if (JOB_NEXT == INT_MAX || journal_failed) return NULL;
    Job *j = &JOBS[(JOB_NEXT - 1) % MAX_JOBS];
    Job old = *j;
    j->id = JOB_NEXT++;
    snprintf(j->verb, sizeof(j->verb), "%s", verb);
    snprintf(j->target, sizeof(j->target), "%s", target);
    snprintf(j->state, sizeof(j->state), "running");
    j->started_ms = now_ms();
    j->ended_ms = 0;
    j->output = NULL;
    if (!jobs_save()) {
        *j = old;
        JOB_NEXT--;
        return NULL;
    }
    free(old.output);
    return j;
}

static void job_finish(Job *j, char *output, bool ok) {
    j->output = output;
    snprintf(j->state, sizeof(j->state), "%s", ok ? "done" : "error");
    j->ended_ms = now_ms();
    if (!jobs_save()) journal_failed = true;
}

/* ------------------------------------------------------------------ */
/* minimal JSON reader — request bodies and the state file             */
/* ------------------------------------------------------------------ */

typedef enum { JV_NULL, JV_BOOL, JV_NUM, JV_STR, JV_ARR, JV_OBJ } JvType;

typedef struct JV JV;
struct JV {
    JvType type;
    double num;
    bool flag;
    char *str;   /* JV_STR value */
    char *key;   /* object member key */
    JV *kid;     /* first child */
    JV *next;    /* next sibling */
};

static const char *jws(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    return s;
}

static JV *jv_new(JvType type) {
    JV *v = calloc(1, sizeof *v);
    if (v) v->type = type;
    return v;
}

static void clear_secret(void *p,size_t length) {
    volatile unsigned char *s=p;
    while (length--) *s++=0;
}

static void jv_free(JV *v) {
    while (v) {
        JV *next = v->next;
        jv_free(v->kid);
        if (v->str && v->key && (!strcmp(v->key,"password") || !strcmp(v->key,"secret") ||
            !strcmp(v->key,"token") || !strcmp(v->key,"code"))) clear_secret(v->str,strlen(v->str));
        free(v->str);
        free(v->key);
        free(v);
        v = next;
    }
}

static JV *jv_value(const char **sp, unsigned depth);

static JV *jv_string(const char **sp) {
    const char *s = *sp + 1; /* skip the opening quote */
    JBuf b = {0};
    for (;;) {
        char c = *s;
        if (!c) { free(b.buf); return NULL; }
        if (c == '"') { s++; break; }
        if (c == '\\') {
            c = *++s;
            if (!c) { free(b.buf); return NULL; }
            if (c == 'u') {
                unsigned cp = 0;
                for (int i = 1; i <= 4; i++) {
                    if (!s[i] || !isxdigit((unsigned char)s[i])) { free(b.buf); return NULL; }
                    unsigned d = isdigit((unsigned char)s[i]) ? s[i] - '0'
                              : tolower((unsigned char)s[i]) - 'a' + 10;
                    cp = cp * 16 + d;
                }
                s += 5;
                if (!cp) { free(b.buf); return NULL; }
                if (cp < 0x80) jb_add(&b, "%c", (char)cp);
                else if (cp < 0x800)
                    jb_add(&b, "%c%c", (char)(0xC0 | cp >> 6), (char)(0x80 | (cp & 0x3F)));
                else
                    jb_add(&b, "%c%c%c", (char)(0xE0 | cp >> 12),
                           (char)(0x80 | ((cp >> 6) & 0x3F)), (char)(0x80 | (cp & 0x3F)));
                continue;
            }
            char out = c;
            switch (c) {
            case 'n': out = '\n'; break;
            case 't': out = '\t'; break;
            case 'r': out = '\r'; break;
            case 'b': out = '\b'; break;
            case 'f': out = '\f'; break;
            case '"': case '\\': case '/': break;
            default: free(b.buf); return NULL;
            }
            jb_add(&b, "%c", out);
            s++;
            continue;
        }
        if ((unsigned char)c<32) { free(b.buf); return NULL; }
        jb_add(&b, "%c", c);
        s++;
    }
    JV *v = jv_new(JV_STR);
    if (!v) { free(b.buf); return NULL; }
    v->str = b.buf ? b.buf : strdup("");
    *sp = s;
    return v;
}

static JV *jv_number(const char **sp) {
    char *end;
    double d = strtod(*sp, &end);
    if (end == *sp) return NULL;
    JV *v = jv_new(JV_NUM);
    if (!v) return NULL;
    v->num = d;
    *sp = end;
    return v;
}

static JV *jv_word(const char **sp, const char *word, JvType type, bool flag) {
    size_t n = strlen(word);
    if (strncmp(*sp, word, n)) return NULL;
    JV *v = jv_new(type);
    if (!v) return NULL;
    v->flag = flag;
    *sp += n;
    return v;
}

static JV *jv_array(const char **sp, unsigned depth) {
    const char *s = jws(*sp + 1);
    JV *v = jv_new(JV_ARR);
    if (!v) return NULL;
    if (*s == ']') { *sp = s + 1; return v; }
    JV *tail = NULL;
    for (;;) {
        s = jws(s);
        JV *kid = jv_value(&s, depth+1);
        if (!kid) { jv_free(v); return NULL; }
        if (tail) tail->next = kid; else v->kid = kid;
        tail = kid;
        s = jws(s);
        if (*s == ',') { s++; continue; }
        if (*s == ']') { *sp = s + 1; return v; }
        jv_free(v);
        return NULL;
    }
}

static JV *jv_object(const char **sp, unsigned depth) {
    const char *s = jws(*sp + 1);
    JV *v = jv_new(JV_OBJ);
    if (!v) return NULL;
    if (*s == '}') { *sp = s + 1; return v; }
    JV *tail = NULL;
    for (;;) {
        s = jws(s);
        if (*s != '"') { jv_free(v); return NULL; }
        JV *key = jv_string(&s);
        if (!key) { jv_free(v); return NULL; }
        s = jws(s);
        if (*s != ':') { jv_free(key); jv_free(v); return NULL; }
        s = jws(s + 1);
        JV *val = jv_value(&s, depth+1);
        if (!val) { jv_free(key); jv_free(v); return NULL; }
        val->key = key->str; /* the member takes over the key buffer */
        free(key);
        if (tail) tail->next = val; else v->kid = val;
        tail = val;
        s = jws(s);
        if (*s == ',') { s++; continue; }
        if (*s == '}') { *sp = s + 1; return v; }
        jv_free(v);
        return NULL;
    }
}

static JV *jv_value(const char **sp, unsigned depth) {
    if (depth > 48) return NULL;
    const char *s = jws(*sp);
    *sp = s;
    switch (*s) {
    case '{': return jv_object(sp,depth);
    case '[': return jv_array(sp,depth);
    case '"': return jv_string(sp);
    case 't': return jv_word(sp, "true", JV_BOOL, true);
    case 'f': return jv_word(sp, "false", JV_BOOL, false);
    case 'n': return jv_word(sp, "null", JV_NULL, false);
    default: return jv_number(sp);
    }
}

/* NULL on malformed input or trailing content. */
static JV *jv_parse(const char *text) {
    const char *s = text;
    JV *v = jv_value(&s,0);
    if (!v) return NULL;
    if (*jws(s)) { jv_free(v); return NULL; }
    return v;
}

static const JV *jv_get(const JV *obj, const char *key) {
    for (const JV *v = obj ? obj->kid : NULL; v; v = v->next)
        if (v->key && !strcmp(v->key, key)) return v;
    return NULL;
}

static const char *jv_str(const JV *obj, const char *key) {
    const JV *v = jv_get(obj, key);
    return v && v->type == JV_STR ? v->str : NULL;
}

/* ------------------------------------------------------------------ */
/* desired state — one atomic state.json, the wallfish pattern         */
/* ------------------------------------------------------------------ */

#define MAX_USERS 16
#define MAX_DISKS 8
#define MAX_SHARES 16

typedef struct {
    char name[40];
    char file[512];
    unsigned long long size;
    char loop[64];
    char fs[16];
    char mountpoint[512];
} Disk;

typedef struct {
    char name[40];
    char disk[40];
    bool smb_ro;
    bool imported;
    char group[40];
} Share;

static bool nas_group(const char *s);

typedef struct {
    char *user[MAX_USERS];
    int n_users;
    Disk disk[MAX_DISKS];
    int n_disks;
    Share share[MAX_SHARES];
    int n_shares;
} State;

static State STATE;

static const char *hemlin_setting(const char *key) {
    return getenv(key);
}

static const char *hemlin_env(const char *key, const char *fallback) {
    const char *value = hemlin_setting(key);
    return value && *value ? value : fallback;
}

static const char *state_dir(void) { return hemlin_env("HEMLIN_STATE", "/var/lib/hemlin"); }

static bool mkdir_p(const char *path) {
    char buf[512];
    size_t n = strlen(path);
    if (!n || n >= sizeof buf) return false;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (buf[i] == '/') {
            buf[i] = 0;
            if (mkdir(buf, 0755) < 0 && errno != EEXIST) return false;
            buf[i] = '/';
        }
    }
    return mkdir(buf, 0755) == 0 || errno == EEXIST;
}

static bool send_bytes(int fd, const char *data, size_t size);

/* Only fixed filenames in the daemon's private state directory. */
static bool checkpoint(const char *name, JBuf *j) {
    char path[600], tmp[620];
    if (!mkdir_p(state_dir())) return false;
    snprintf(path,sizeof path,"%s/%s",state_dir(),name);
    snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    int dir=open(state_dir(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if (dir<0) return false;
    int fd=mkstemp(tmp);
    bool ok=fd>=0 && send_bytes(fd,j->buf,j->len) && !fsync(fd);
    if (fd>=0 && close(fd)) ok=false;
    if (ok) ok=!rename(tmp,path);
    if (!ok && fd>=0) unlink(tmp);
    /* After rename the new state is visible. Never roll back data files
     * under that state; stop accepting jobs if durability is uncertain. */
    if (ok && fsync(dir)) journal_failed=true;
    close(dir);
    return ok;
}

static JV *checkpoint_read(const char *name, bool *missing) {
    char path[600];
    snprintf(path,sizeof path,"%s/%s",state_dir(),name);
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    *missing=fd<0 && errno==ENOENT;
    if (fd<0) return NULL;
    struct stat st;
    FILE *f=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size<OUT_BUF ? fdopen(fd,"rb") : NULL;
    if (!f) { close(fd); return NULL; }
    char *text=malloc(OUT_BUF);
    size_t n=text ? fread(text,1,OUT_BUF-1,f) : 0;
    bool ok=n && feof(f) && !ferror(f) && !memchr(text,0,n);
    fclose(f);
    if (text) text[n]=0;
    JV *root=ok ? jv_parse(text) : NULL;
    free(text);
    return root;
}

static bool jobs_save(void) {
    if (!durable || broker_worker) return true;
    JBuf j={0};
    jb_add(&j,"{\"version\":1,\"jobs\":[");
    int first=JOB_NEXT>MAX_JOBS ? JOB_NEXT-MAX_JOBS : 1;
    for (int id=first; id<JOB_NEXT; id++) {
        Job *job=&JOBS[(id-1)%MAX_JOBS];
        jb_add(&j,"%s{\"id\":%d,\"verb\":",id==first?"":",",id);
        jb_str(&j,job->verb);
        jb_add(&j,",\"target\":");
        jb_str(&j,job->target);
        jb_add(&j,",\"state\":\"%s\",\"ms\":%lld,\"output\":",job->state,
               job->ended_ms ? job->ended_ms-job->started_ms : 0);
        char preview[4097];
        snprintf(preview,sizeof preview,"%s",job->output ? job->output : "");
        jb_str(&j,preview);
        jb_add(&j,"}");
    }
    jb_add(&j,"]}");
    bool ok=checkpoint("jobs.json",&j) && !journal_failed;
    free(j.buf);
    return ok;
}

static bool jobs_load(void) {
    bool missing, interrupted=false;
    JV *root=checkpoint_read("jobs.json",&missing);
    const JV *v=jv_get(root,"version"), *rows=jv_get(root,"jobs");
    bool ok=v && v->type==JV_NUM && v->num==1 && rows && rows->type==JV_ARR;
    int count=0;
    for (const JV *row=ok ? rows->kid : NULL; row; row=row->next) {
        const JV *id=jv_get(row,"id"), *ms=jv_get(row,"ms");
        const char *verb=jv_str(row,"verb"), *state=jv_str(row,"state"),
                   *target=jv_str(row,"target"), *out=jv_str(row,"output");
        if (!id || id->type!=JV_NUM || !(id->num>=1 && id->num<INT_MAX) ||
            id->num!=(int)id->num || (count && id->num!=JOB_NEXT) || ++count>MAX_JOBS ||
            !ms || ms->type!=JV_NUM || !(ms->num>=0 && ms->num<1e14) ||
            !verb || strlen(verb)>=sizeof JOBS[0].verb || !target || strlen(target)>=sizeof JOBS[0].target ||
            !out || strlen(out)>4096 || !state || (strcmp(state,"done") && strcmp(state,"error") &&
            strcmp(state,"running") && strcmp(state,"interrupted"))) { ok=false; break; }
        JOB_NEXT=(int)id->num+1;
        Job *job=&JOBS[(JOB_NEXT-2)%MAX_JOBS];
        job->id=(int)id->num;
        strcpy(job->verb,verb);
        strcpy(job->target,target);
        if (!strcmp(state,"running")) {
            interrupted=true;
            state="interrupted";
            out="Outcome unknown. Inspect the host before retrying.";
        }
        strcpy(job->state,state);
        job->started_ms=1;
        job->ended_ms=1+(long long)ms->num;
        job->output=strdup(out);
        if (!job->output) { ok=false; break; }
    }
    jv_free(root);
    return missing || (ok && (!interrupted || jobs_save()));
}

static bool state_write(const char *name) {
    JBuf j = {0};
    jb_add(&j, "{\"users\":[");
    for (int i = 0; i < STATE.n_users; i++) {
        if (i) jb_add(&j, ",");
        jb_str(&j, STATE.user[i]);
    }
    jb_add(&j, "],\"disks\":[");
    for (int i = 0; i < STATE.n_disks; i++) {
        const Disk *d = &STATE.disk[i];
        if (i) jb_add(&j, ",");
        jb_add(&j, "{\"name\":");
        jb_str(&j, d->name);
        jb_add(&j, ",\"file\":");
        jb_str(&j, d->file);
        jb_add(&j, ",\"size\":%llu,\"loop\":", d->size);
        jb_str(&j, d->loop);
        jb_add(&j, ",\"fs\":");
        jb_str(&j, d->fs);
        jb_add(&j, ",\"mountpoint\":");
        jb_str(&j, d->mountpoint);
        jb_add(&j, "}");
    }
    jb_add(&j, "],\"shares\":[");
    for (int i = 0; i < STATE.n_shares; i++) {
        const Share *s = &STATE.share[i];
        if (i) jb_add(&j, ",");
        jb_add(&j, "{\"name\":");
        jb_str(&j, s->name);
        jb_add(&j, ",\"disk\":");
        jb_str(&j, s->disk);
        jb_add(&j, ",\"smb_read_only\":%s", s->smb_ro ? "true" : "false");
        jb_add(&j, ",\"imported\":%s", s->imported ? "true" : "false");
        jb_add(&j, ",\"smb_group\":");
        jb_str(&j, s->group);
        jb_add(&j, "}");
    }
    jb_add(&j, "]}");
    bool ok=checkpoint(name,&j);
    free(j.buf);
    return ok;
}

/* A missing state file is an empty state; malformed content is fatal so a
 * corrupt file is visible instead of silently discarded. */
static bool state_save(void) { return state_write("state.json"); }
static bool valid_name(const char *, bool);
static bool reserved_share(const char *);
static bool loop_device_ok(const char *);
static bool local_setup(void);
static int disk_index(const char *);
static int share_index(const char *);

static bool state_load(const char *filename) {
    bool missing;
    JV *jv=checkpoint_read(filename,&missing);
    if (missing) return !strcmp(filename,"state.json");
    if (!jv || jv->type != JV_OBJ) { jv_free(jv); return false; }
    const JV *users = jv_get(jv, "users");
    const JV *disks = jv_get(jv, "disks"), *shares = jv_get(jv, "shares");
    if (!users || users->type!=JV_ARR || !disks || disks->type!=JV_ARR ||
        !shares || shares->type!=JV_ARR) { jv_free(jv); return false; }
    if (users && users->type == JV_ARR) {
        for (const JV *u = users->kid; u; u = u->next) {
            if (u->type != JV_STR || !valid_name(u->str,false) || STATE.n_users == MAX_USERS ||
                (local_setup() && strcmp(u->str,"admin"))) { jv_free(jv); return false; }
            for (int i=0;i<STATE.n_users;i++)
                if (!strcmp(u->str,STATE.user[i])) { jv_free(jv); return false; }
            STATE.user[STATE.n_users++] = strdup(u->str);
            if (!STATE.user[STATE.n_users-1]) { jv_free(jv); return false; }
        }
    }
    if (disks && disks->type == JV_ARR) {
        for (const JV *d = disks->kid; d; d = d->next) {
            const char *name = jv_str(d, "name"), *file = jv_str(d, "file");
            const char *loop = jv_str(d, "loop"), *fs = jv_str(d, "fs");
            const char *mp = jv_str(d, "mountpoint");
            const JV *size = jv_get(d, "size");
            if (!name || !file || !loop || !fs || !mp ||
                !size || size->type != JV_NUM || !(size->num>0 && size->num<=9e15) ||
                size->num!=(unsigned long long)size->num || !valid_name(name,true) ||
                disk_index(name)>=0 || strcmp(fs,"ext4") || strlen(loop)>=64 ||
                strlen(file)>=512 || strlen(mp)>=512 ||
                STATE.n_disks == MAX_DISKS) { jv_free(jv); return false; }
            char image[600],mount[600];
            snprintf(image,sizeof image,"%s/disks/%s.img",state_dir(),name);
            snprintf(mount,sizeof mount,"%s/mnt/%s",state_dir(),name);
            if (local_setup() ? (strcmp(name,"state") || strcmp(file,"/dev/vdb") ||
                *loop || strcmp(mp,"/run/hemlin-data")) :
                (!loop_device_ok(loop) || strcmp(file,image) || strcmp(mp,mount))) {
                jv_free(jv); return false;
            }
            Disk *disk = &STATE.disk[STATE.n_disks++];
            snprintf(disk->name, sizeof(disk->name), "%s", name);
            snprintf(disk->file, sizeof(disk->file), "%s", file);
            snprintf(disk->loop, sizeof(disk->loop), "%s", loop);
            snprintf(disk->fs, sizeof(disk->fs), "%s", fs);
            snprintf(disk->mountpoint, sizeof(disk->mountpoint), "%s", mp);
            disk->size = (unsigned long long)size->num;
        }
    }
    if (shares && shares->type == JV_ARR) {
        for (const JV *s = shares->kid; s; s = s->next) {
            const char *name = jv_str(s, "name"), *disk = jv_str(s, "disk");
            if (!name || !disk || !valid_name(name,false) || reserved_share(name) ||
                disk_index(disk)<0 || share_index(name)>=0 || STATE.n_shares == MAX_SHARES) { jv_free(jv); return false; }
            Share *share = &STATE.share[STATE.n_shares++];
            const JV *ro = jv_get(s, "smb_read_only");
            if (ro && ro->type != JV_BOOL) { jv_free(jv); return false; }
            share->smb_ro = ro && ro->flag;
            const JV *imported=jv_get(s,"imported");
            if (imported && imported->type!=JV_BOOL) { jv_free(jv); return false; }
            share->imported=imported && imported->flag;
            const char *group = jv_str(s, "smb_group");
            if (jv_get(s,"smb_group") && (!group || (*group && !nas_group(group)))) {
                jv_free(jv); return false;
            }
            snprintf(share->group,sizeof share->group,"%s",group ? group : "");
            snprintf(share->name, sizeof(share->name), "%s", name);
            snprintf(share->disk, sizeof(share->disk), "%s", disk);
        }
    }
    jv_free(jv);
    return true;
}

/* ------------------------------------------------------------------ */
/* parameterised verbs — validated names join argv arrays              */
/* ------------------------------------------------------------------ */

/* Runs argv with stdout+stderr captured. Always returns the captured output
 * (NUL-terminated, no embedded NUL, under OUT_BUF) unless the pipe or memory
 * failed. *code receives the exit status, or -1 when the child could not be
 * waited for; 127 means the program itself is missing. Callers judge success
 * by the code, so the output doubles as the job's error text. */
static char *capture_with_timeout(char **argv, int *code, unsigned seconds) {
    int pipefd[2];
    if (pipe(pipefd) < 0) return NULL;
    pid_t pid = fork();
    if (pid == 0) {
        if (seconds) alarm(seconds);
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(126);
        if (dup2(pipefd[1], STDERR_FILENO) < 0) _exit(126);
        close(pipefd[1]);
        execvp(argv[0], argv);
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
    if (code) *code = (waited > 0 && WIFEXITED(status)) ? WEXITSTATUS(status) : -1;
    if (out && len == OUT_BUF) { free(out); out = NULL; }
    else if (out && memchr(out, '\0', len)) { free(out); out = NULL; }
    if (out) out[len] = 0;
    return out;
}

static char *argv_capture(char **argv, int *code) {
    return capture_with_timeout(argv,code,0);
}

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' ||
                 s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = 0;
    }
    return s;
}

static bool loop_device_ok(const char *s) {
    if (strncmp(s, "/dev/loop", 9)) return false;
    const char *rest = s + 9;
    return *rest != 0 && strspn(rest, "0123456789") == strlen(rest);
}

/* POSIX-ish name: letters/digits/underscore/dash. POSIX users and shares
 * start with a letter or underscore; disks may also start with a digit. */
static bool valid_name(const char *s, bool digit_first) {
    size_t n = strlen(s);
    if (!n || n > 32) return false;
    bool first = islower((unsigned char)s[0]) || s[0] == '_';
    if (!first && !(digit_first && isdigit((unsigned char)s[0]))) return false;
    for (size_t i = 1; i < n; i++) {
        char c = s[i];
        if (!isalnum((unsigned char)c) && c != '_' && c != '-') return false;
    }
    return true;
}

/* mkfs.ext4 leaves the filesystem unlabeled, and an enforcing host's
 * smbd/nfsd cannot traverse unlabeled_t. When HEMLIN_SELINUX_CONTEXT
 * names a context (samba_share_t on the Fedora guest), label the mount
 * root and each new share directory so both servers reach them; files
 * created later inherit the label. state_reconcile re-labels the managed
 * disks on start, healing disks labelled before this existed. */
static bool label_selinux(const char *path, char **out, int *code) {
    const char *ctx = hemlin_setting("HEMLIN_SELINUX_CONTEXT");
    *out = NULL;
    *code = 0;
    if (!ctx || !*ctx) return true;
    char *argv[] = {"chcon", "-R", "-t", (char *)ctx, "--", (char *)path, NULL};
    *out = argv_capture(argv, code);
    return *code == 0;
}

/* ------------------------------------------------------------------ */
/* passwd facts — the system view of a managed user                    */
/* ------------------------------------------------------------------ */

typedef struct {
    long uid;
    char home[256];
    char shell[64];
    bool found;
    bool complete;
} PasswdFact;

static PasswdFact passwd_lookup(const char *name) {
    PasswdFact f = {0};
    FILE *p = fopen(hemlin_env("HEMLIN_PASSWD", "/etc/passwd"), "r");
    if (!p) return f;
    char line[512];
    while (fgets(line, sizeof(line), p)) {
        /* fields: name:x:uid:gid:gecos:home:shell */
        char *fields[7];
        int nf = 0;
        char *s = line;
        for (;;) {
            char *colon = strchr(s, ':');
            if (nf == (int)(sizeof(fields) / sizeof(*fields))) break;
            fields[nf++] = s;
            if (!colon) break;
            *colon = 0;
            s = colon + 1;
        }
        if (nf == 7 && !strcmp(fields[0], name)) {
            f.uid = strtol(fields[2], NULL, 10);
            snprintf(f.home, sizeof(f.home), "%s", fields[5]);
            snprintf(f.shell, sizeof(f.shell), "%s", fields[6]);
            f.found = true;
            break;
        }
    }
    f.complete = feof(p) && !ferror(p);
    fclose(p);
    size_t n = strlen(f.shell);
    while (n && (f.shell[n - 1] == '\n' || f.shell[n - 1] == '\r')) f.shell[--n] = 0;
    return f;
}

/* A loop node that is already gone means reboot drift, not failure. The
 * device root is redirectable like passwd/mounts so tests exercise both
 * the detach and the drift paths. */
static bool devnode_exists(const char *dev) {
    char path[600];
    snprintf(path, sizeof(path), "%s%s", hemlin_env("HEMLIN_DEVS", "/"), dev);
    return access(path, F_OK) == 0;
}

/* ------------------------------------------------------------------ */
/* responses                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    int fd;
    JBuf body;
    const char *ctype;
    int status;
    char cookie[192];
} Resp;

static void resp_init(Resp *r, int fd) {
    r->fd = fd;
    r->body.buf = NULL;
    r->body.len = r->body.cap = 0;
    r->ctype = "application/json";
    r->status = 200;
    r->cookie[0]=0;
}

static void resp_free(Resp *r) { free(r->body.buf); }

static bool send_bytes(int fd, const char *data, size_t size) {
    while (size) {
        ssize_t n = write(fd, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data += n;
        size -= (size_t)n;
    }
    return true;
}

static void resp_send(Resp *r) {
    char head[512];
    int hn = snprintf(head, sizeof(head),
                      "HTTP/1.1 %d %s\r\nContent-Type: %s\r\n"
                      "Content-Length: %zu\r\nConnection: close\r\n"
                      "Cache-Control: no-store\r\nX-Frame-Options: DENY\r\n%s\r\n",
                      r->status, r->status == 200 ? "OK" : "Error", r->ctype, r->body.len,r->cookie);
    if (hn>0 && (size_t)hn<sizeof head && send_bytes(r->fd, head, (size_t)hn))
        send_bytes(r->fd, r->body.buf, r->body.len);
}

/* The job record every writer answers with. The captured output rides
 * along so a failure is legible from the portal without journal spelunking. */
static void job_reply(Resp *r, Job *j) {
    if (journal_failed) {
        r->status=503;
        jb_add(&r->body,"{\"error\":\"Journal failure. Inspect host before retrying.\"}");
        return;
    }
    jb_add(&r->body, "{\"id\":%d,\"verb\":", j->id);
    jb_str(&r->body, j->verb);
    jb_add(&r->body, ",\"state\":");
    jb_str(&r->body, j->state);
    jb_add(&r->body, ",\"ms\":%lld", (j->ended_ms ? j->ended_ms : now_ms()) - j->started_ms);
    if (j->output && j->output[0]) {
        jb_add(&r->body, ",\"output\":");
        jb_str(&r->body, j->output);
    }
    jb_add(&r->body, "}");
}

static Job *begin_job(Resp *r, const char *verb, const char *target) {
    Job *job=job_start(verb,target);
    if (!job) {
        r->status=503;
        jb_add(&r->body,"{\"error\":\"Job journal unavailable\"}");
    }
    return job;
}

/* ------------------------------------------------------------------ */
/* routes                                                              */
/* ------------------------------------------------------------------ */

/* Boot metadata (Phase A1): read-only facts the initramfs records under
 * /run (HEMLIN_RUN_DIR overrides the directory for tests). Nothing here
 * is written after boot, and no privilege boundary changes: the portal
 * only reads them to tell installer boots from installed systems. */
static bool run_read(const char *name, char *out, size_t cap) {
    char path[640];
    int len=snprintf(path,sizeof path,"%s/%s",hemlin_env("HEMLIN_RUN_DIR","/run"),name);
    if (len<0 || (size_t)len>=sizeof path) return false;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return false;
    struct stat st;
    ssize_t n=!fstat(fd,&st) && S_ISREG(st.st_mode)?read(fd,out,cap):-1;
    close(fd);
    if (n<=0 || (size_t)n>=cap || memchr(out,0,(size_t)n)) return false;
    out[n] = 0;
    return true;
}

static bool run_exists(const char *name) {
    char path[640];
    snprintf(path, sizeof(path), "%s/%s",
             hemlin_env("HEMLIN_RUN_DIR", "/run"), name);
    struct stat st;
    return lstat(path,&st)==0;
}

/* mode: "installer" on live/install boots, "installed" once an installed
 * slot exists, the HEMLIN_ROLE otherwise. installed mirrors /run/slot;
 * copytoram mirrors the initramfs RAM-copy flag; boot_source is the
 * trimmed boot media source recorded at boot, when present. */
static void boot_metadata(JBuf *j) {
    char value[256];
    bool installed = run_exists("slot");
    bool installer = false;
    if (run_read("hemlin-mode", value, sizeof(value))) {
        char *mode = trim(value);
        installer = !strcmp(mode, "live") || !strcmp(mode, "install");
    }
    jb_add(j, ",\"mode\":");
    if (installed)
        jb_add(j, "\"installed\"");
    else if (installer)
        jb_add(j, "\"installer\"");
    else
        jb_str(j, hemlin_env("HEMLIN_ROLE", "unknown"));
    jb_add(j, ",\"installed\":%s", installed ? "true" : "false");
    bool copytoram = run_read("hemlin-copytoram", value, sizeof(value)) &&
                     !strcmp(trim(value),"1");
    jb_add(j, ",\"copytoram\":%s", copytoram ? "true" : "false");
    jb_add(j, ",\"boot_source\":");
    if (run_read("hemlin-live-source", value, sizeof(value)) && *trim(value))
        jb_str(j, trim(value));
    else
        jb_add(j, "null");
}

static void route_health(Resp *r) {
    jb_add(&r->body, "{\"ok\":true,\"name\":\"hemlin\",\"version\":\"%s\"",
           HEMLIN_VERSION);
    boot_metadata(&r->body);
    jb_add(&r->body, "}");
}

/* util-linux --pairs hex-escapes unsafe characters. Keep that representation
 * for display. Consume every field in order, without truncating long values. */
typedef struct {
    char *name;
    unsigned long long size;
    char *type;
    char *mountpoint;
    char *tran;
    char *model;
    char *parent;
    bool read_only;
} Device;

static void device_free(Device *d) {
    free(d->name);
    free(d->type);
    free(d->mountpoint);
    free(d->tran);
    free(d->model);
    free(d->parent);
    d->name = d->type = d->mountpoint = d->tran = d->model = d->parent = NULL;
}

static bool device_row(Device *d, char *line) {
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
    unsigned long long bytes = strtoull(size, NULL, 10);
    if (errno || (strcmp(ro, "0") && strcmp(ro, "1"))) return false;

    /* Fill only after every field validated; a failure frees nothing. */
    char *copies[6] = {0};
    const char *sources[6] = {values[0], values[2], values[3], values[4], values[5], values[6]};
    bool ok = true;
    for (int i = 0; i < 6 && ok; i++) {
        copies[i] = strdup(sources[i]);
        ok = copies[i] != NULL;
    }
    if (!ok) {
        for (int i = 0; i < 6; i++) free(copies[i]);
        return false;
    }
    d->name = copies[0];
    d->type = copies[1];
    d->mountpoint = copies[2];
    d->tran = copies[3];
    d->model = copies[4];
    d->parent = copies[5];
    d->size = bytes;
    d->read_only = *ro == '1';
    return true;
}

/* NULL on failure. *error: NULL = success, "disk inventory unavailable" =
 * the command failed (or memory ran out), "invalid disk inventory" = a row
 * did not parse — including an unterminated tail, exactly as before. */
static Device *inventory_scan(int *count, const char **error) {
    char *out = verb_run(verb_find("lsblk"));
    if (!out) {
        *error = "disk inventory unavailable";
        return NULL;
    }
    *error = "invalid disk inventory";
    int n = 0;
    Device *devs = NULL;
    bool ok = true;
    for (char *line = out; ok && *line;) {
        char *nl = strchr(line, '\n');
        if (!nl) {
            ok = false; /* an unterminated tail is not a row */
            break;
        }
        *nl = 0;
        Device *grown = realloc(devs, sizeof(Device) * (size_t)(n + 1));
        if (!grown) {
            *error = "disk inventory unavailable";
            ok = false;
            break;
        }
        devs = grown;
        memset(&devs[n], 0, sizeof(Device));
        if (device_row(&devs[n], line)) n++;
        else ok = false;
        line = nl + 1;
    }
    free(out);
    if (!ok) {
        for (int i = 0; i < n; i++) device_free(&devs[i]);
        free(devs);
        return NULL;
    }
    *count = n;
    *error = NULL;
    return devs;
}

static void device_fields(JBuf *j, const Device *d) {
    jb_add(j, "\"name\":");
    jb_str(j, d->name);
    jb_add(j, ",\"size\":%llu,\"type\":", d->size);
    jb_str(j, d->type);
    jb_add(j, ",\"mountpoint\":");
    jb_str(j, d->mountpoint);
    jb_add(j, ",\"tran\":");
    jb_str(j, d->tran);
    jb_add(j, ",\"model\":");
    jb_str(j, d->model);
    jb_add(j, ",\"parent\":");
    jb_str(j, d->parent);
    jb_add(j, ",\"read_only\":%s", d->read_only ? "true" : "false");
}

static void device_json(JBuf *j, const Device *d) {
    jb_add(j, "{");
    device_fields(j, d);
    jb_add(j, "}");
}

static void route_inventory(Resp *r) {
    int n = 0;
    const char *error = NULL;
    Device *devs = inventory_scan(&n, &error);
    if (error) {
        r->status = 503;
        jb_add(&r->body, "{\"error\":\"%s\"}", error);
        return;
    }
    jb_add(&r->body, "{\"devices\":[");
    for (int i = 0; i < n; i++) {
        if (i) jb_add(&r->body, ",");
        device_json(&r->body, &devs[i]);
    }
    jb_add(&r->body, "]}");
    for (int i = 0; i < n; i++) device_free(&devs[i]);
    free(devs);
}

/* One primary reason per row — the same engine cli/inventory.blood audits
 * with, so the portal and the offline audit never disagree. Advisory only:
 * never a free disk, never authorises a write. The rule that matters:
 * an unmounted writable disk may host the OS or a pool ("unverified
 * ownership"); only the desired state we create ourselves is known. */
static const char *disk_reason(const Device *d, const Device *rows, int n) {
    if (!d->name[0] || !d->size) return "incomplete";
    bool child = false;
    int seen = 0;
    for (int i = 0; i < n; i++) {
        if (!strcmp(rows[i].name, d->name)) {
            if (++seen > 1) return "ambiguous_name";
        }
        if (!strcmp(rows[i].parent, d->name)) child = true;
    }
    if (!strcmp(d->mountpoint, "/")) return "system_root";
    if (d->mountpoint[0]) return "mounted_or_active";
    if (d->read_only) return "read_only";
    if (strcmp(d->type, "disk") || d->parent[0]) return "not_whole_disk";
    if (child) return "has_dependents";
    return "unverified_ownership";
}

/* The kernel mount table is the truth about "mounted"; state.json is the
 * truth about what was wanted. Drift between them is visible, not hidden. */
static bool loop_attached(const char *dev, const char *file);

static bool mount_matches(const char *mp, const char *source) {
    FILE *f = fopen(hemlin_env("HEMLIN_MOUNTS", "/proc/mounts"), "r");
    if (!f) return false;
    char line[2048];
    bool found = false;
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s && *s != ' ' && *s != '\t') s++;
        size_t device_len = (size_t)(s - line);
        while (*s == ' ' || *s == '\t') s++;
        char *end = s;
        while (*end && *end != ' ' && *end != '\t' && *end != '\n') end++;
        size_t len = (size_t)(end - s);
        if (len == strlen(mp) && !strncmp(s, mp, len)) {
            if (!source) { found = true; break; }
            if (device_len != strlen(source) || memcmp(line, source, device_len)) {
                found = false;
                break;
            }
            /* Identical duplicate rows are normal: a mount made in PID 1's
             * namespace propagates into the service namespace as a second
             * row for the same target (seen live on a fresh guest, where
             * the old any-duplicate guard reported mounted:false forever).
             * Keep scanning so a conflicting later row still fails. */
            found = true;
        }
    }
    fclose(f);
    return found;
}

static bool mountpoint_active(const char *mp) { return mount_matches(mp, NULL); }

static bool local_setup(void) {
    return !strcmp(hemlin_env("HEMLIN_LOCAL_SETUP", ""), "1");
}

static bool local_user(void) {
    PasswdFact f = passwd_lookup("admin");
    return f.found && f.uid == 2000 && !strcmp(f.shell, "/bin/false");
}

/* Only init can supply this bind mount. Never trust a state-file path or
 * ask the portal to mount, format or open a raw block device. */
static bool local_disk(const Disk *d) {
    struct stat volume, state;
    return local_setup() && !strcmp(d->name, "state") &&
        !strcmp(d->mountpoint, "/run/hemlin-data") &&
        mount_matches(d->mountpoint, "/dev/vdb") &&
        !lstat(d->mountpoint, &volume) && S_ISDIR(volume.st_mode) &&
        !stat("/var/lib", &state) && volume.st_dev == state.st_dev;
}

static bool disk_ready(const Disk *d) {
    if (local_setup()) return local_disk(d);
#ifdef __linux__
    if (!hemlin_setting("HEMLIN_MOUNTS")) {
        /* The service may see propagated mounts under a different device
         * spelling, or multiple rows for a single target. Verify the
         * filesystem actually visible at the target against the loop node. */
        struct stat mounted, device;
        if (!mountpoint_active(d->mountpoint) ||
            lstat(d->mountpoint, &mounted) || !S_ISDIR(mounted.st_mode) ||
            stat(d->loop, &device) || !S_ISBLK(device.st_mode) ||
            mounted.st_dev != device.st_rdev) return false;
        return loop_attached(d->loop, d->file);
    }
#endif
    return mount_matches(d->mountpoint, d->loop) && loop_attached(d->loop, d->file);
}

/* Offline diagnostics use exactly the same snapshot as the portal. */
uint8_t hemlin_srv_inventory(void) {
    Resp r;
    resp_init(&r, -1);
    route_inventory(&r);
    bool written = puts(r.body.buf) >= 0 && fflush(stdout) == 0;
    resp_free(&r);
    return r.status == 200 && written ? 0 : 1;
}

/* The supervisor writes these PIDs. Check the process name too, as a
 * stale pid file can outlive a restart. Running does not imply readiness. */
static const char *process_status(const char *file, const char *name) {
    long pid = 0;
    FILE *f = fopen(file, "r");
    if (!f) return errno == ENOENT ? "stopped" : "unknown";
    int parsed = fscanf(f, "%ld", &pid);
    fclose(f);
    if (parsed != 1 || pid <= 1) return "unknown";
    char path[64], comm[32] = "";
    snprintf(path, sizeof(path), "/proc/%ld/comm", pid);
    f = fopen(path, "r");
    if (!f) return errno == ENOENT ? "stopped" : "unknown";
    if (!fgets(comm, sizeof(comm), f)) comm[0] = 0;
    fclose(f);
    comm[strcspn(comm, "\n")] = 0;
    return !strcmp(comm, name) || (!strcmp(name, "k3s") && !strcmp(comm, "k3s-server"))
        ? "running" : "unknown";
}

static bool portal_readonly(void);
static bool viewer;

/* Check absolute PATH entries without launching privileged programs. */
static bool portal_tool(const char *name) {
    const char *dir = getenv("PATH");
    while (dir && *dir) {
        size_t len = strcspn(dir, ":");
        char path[4096];
        struct stat st;
        if (*dir == '/' && len < sizeof(path) &&
            snprintf(path, sizeof(path), "%.*s/%s", (int)len, dir, name) < (int)sizeof(path) &&
            !stat(path, &st) && S_ISREG(st.st_mode) && !access(path, X_OK)) return true;
        dir += len;
        if (*dir) dir++;
    }
    return false;
}

/* Aggregate Linux CPU counters. Exclude guest ticks already included in user. */
typedef struct { unsigned long long total,idle; int last; } CpuCounters;
static int cpu_usage(CpuCounters *prev) {
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return -1;
    unsigned long long u,n,s,idle,wait,irq,soft,steal;
    int fields = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                        &u,&n,&s,&idle,&wait,&irq,&soft,&steal);
    fclose(f);
    if (fields != 8) return -1;
    unsigned long long total = u+n+s+idle+wait+irq+soft+steal;
    idle += wait;
    if (total == prev->total) return prev->total ? prev->last : -1;
    unsigned long long dt = total - prev->total, di = idle - prev->idle;
    int last = prev->total && total > prev->total && di <= dt ? (int)(100 * (dt-di) / dt) : -1;
    *prev=(CpuCounters){total,idle,last};
    return last;
}

static void memory_bytes(long long *total,long long *available) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char l[256];
        while (fgets(l, sizeof(l), f)) {
            long long v;
            if (sscanf(l, "MemTotal: %lld", &v) == 1) *total = v * 1024;
            else if (sscanf(l, "MemAvailable: %lld", &v) == 1) *available = v * 1024;
        }
        fclose(f);
    }
}

/* History samples are independent of /api/system polling. Only aggregate
 * rates for identical device sets; hotplug and counter resets leave gaps. */
typedef struct {
    char name[64];
    unsigned long long a,b,ops;
} Counters;
typedef struct { Counters row[128]; size_t count; } Devices;

static bool read_counters(FILE *f,bool disk,Devices *devices,const char *block) {
    char line[1024];
    while (fgets(line,sizeof line,f)) {
        Counters c={0};
        if (disk) {
            unsigned long long reads,writes;
            if (sscanf(line,"%*u %*u %63s %llu %*u %llu %*u %llu %*u %llu",
                       c.name,&reads,&c.a,&writes,&c.b)!=5) return false;
            char physical[640];
            snprintf(physical,sizeof physical,"%s/%s/device",block,c.name);
            if (strchr(c.name,'/') || access(physical,F_OK)) continue;
            c.ops=reads+writes;
        } else {
            if (!strchr(line,':')) continue;
            if (sscanf(line," %63[^:]: %llu %*s %*s %*s %*s %*s %*s %*s %llu",
                       c.name,&c.a,&c.b)!=3) return false;
            if (!strcmp(c.name,"lo")) continue;
        }
        if (devices->count>=128) return false;
        devices->row[devices->count++]=c;
    }
    return devices->count && !ferror(f);
}

static bool rates(const Devices *prev,const Devices *next,long long ms,bool disk,long long *out) {
    if (ms<=0 || ms>30000 || !next->count || next->count!=prev->count) return false;
    double a=0,b=0,ops=0;
    for (size_t i=0;i<next->count;i++) {
        const Counters *n=&next->row[i],*p=&prev->row[i];
        if (strcmp(n->name,p->name) || n->a<p->a || n->b<p->b || n->ops<p->ops) return false;
        a+=n->a-p->a; b+=n->b-p->b; ops+=n->ops-p->ops;
    }
    double scale=(disk?512000.:1000.)/ms;
    if (a*scale>9e15 || b*scale>9e15 || ops*1000./ms>9e15) return false;
    out[0]=(long long)(a*scale+.5);
    out[1]=(long long)(b*scale+.5);
    if (disk) out[2]=(long long)(ops*1000./ms+.5);
    return true;
}

static long long sensor_max(const char *pattern,long long limit) {
    glob_t paths={0};
    long long max=-1;
    if (!glob(pattern,GLOB_NOSORT,NULL,&paths)) {
        for (size_t i=0;i<paths.gl_pathc && i<64;i++) {
            FILE *f=fopen(paths.gl_pathv[i],"r");
            if (!f) continue;
            long long val;
            if (fscanf(f,"%lld",&val)==1 && val>max && val<=limit) max=val;
            fclose(f);
        }
    }
    globfree(&paths);
    return max;
}

enum { STAMP,CPU,RAM,RX,TX,DISK_READ,DISK_WRITE,IOPS,ARC,TEMP,FAN,METRIC_COUNT };
static const char *metric_keys[METRIC_COUNT]={"time","cpu","ram","rx","tx","read","write","iops","arc","temp","fan"};
typedef struct { long long value[METRIC_COUNT]; } Sample;
static Sample history[360];
static size_t history_count;
static bool history_saved;
static void history_append(Sample s) {
    size_t drop=0;
    while (drop<history_count && (history_count-drop>=360 ||
           history[drop].value[STAMP]<=s.value[STAMP]-3600000)) drop++;
    history_count-=drop;
    if (drop) memmove(history,history+drop,history_count*sizeof *history);
    if (history_count && history[history_count-1].value[STAMP]>=s.value[STAMP]) history_count=0;
    history[history_count++]=s;
}

static void history_json(JBuf *out) {
    jb_add(out,"{\"persistent\":%s,\"samples\":[",history_saved?"true":"false");
    for (size_t i=0;i<history_count;i++) {
        jb_add(out,"%s{",i?",":"");
        for (int k=0;k<METRIC_COUNT;k++) {
            jb_add(out,"%s\"%s\":",k?",":"",metric_keys[k]);
            if (history[i].value[k]<0) jb_add(out,"null");
            else jb_add(out,"%lld",history[i].value[k]);
        }
        jb_add(out,"}");
    }
    jb_add(out,"]}");
}

static void history_load(void) {
    bool missing;
    JV *j=checkpoint_read("metrics.json",&missing);
    const JV *rows=jv_get(j,"samples");
    for (const JV *row=rows && rows->type==JV_ARR ? rows->kid : NULL;row;row=row->next) {
        Sample s;
        for (int k=0;k<METRIC_COUNT;k++) {
            const JV *v=jv_get(row,metric_keys[k]);
            s.value[k]=v && v->type==JV_NUM && v->num>=0 && v->num<9e15 ? (long long)v->num : -1;
        }
        if (s.value[STAMP]>0) history_append(s);
    }
    jv_free(j);
}

static void history_save(void) {
    if (!durable || !history_count) return;
    JBuf out={0};
    history_json(&out);
    history_saved=checkpoint("metrics.json",&out);
    free(out.buf);
}

static void sample_host(void) {
    static long long last,save_at;
    static CpuCounters cpu;
    static Devices prev[2];
    long long now=now_ms();
    if (last && now-last<10000) return;
    Sample sample;
    long long *v=sample.value,total=0,avail=-1;
    for (int k=0;k<METRIC_COUNT;k++) v[k]=-1;
    v[STAMP]=(long long)time(NULL)*1000;
    v[CPU]=cpu_usage(&cpu);
    memory_bytes(&total,&avail);
    if (total>0 && avail>=0 && avail<=total) v[RAM]=(total-avail)*100/total;
    for (int disk=0;disk<2;disk++) {
        Devices next={0};
        FILE *f=fopen(disk?"/proc/diskstats":"/proc/net/dev","r");
        if (f && read_counters(f,disk,&next,"/sys/block"))
            rates(&prev[disk],&next,now-last,disk,v+(disk?DISK_READ:RX));
        else next.count=0;
        if (f) fclose(f);
        prev[disk]=next;
    }
    FILE *arc=fopen("/proc/spl/kstat/zfs/arcstats","r");
    if (arc) {
        char line[256];
        while (fgets(line,sizeof line,arc))
            if (sscanf(line,"size %*u %lld",&v[ARC])==1) break;
        fclose(arc);
    }
    v[TEMP]=sensor_max("/sys/class/hwmon/hwmon*/temp*_input",200000);
    v[FAN]=sensor_max("/sys/class/hwmon/hwmon*/fan*_input",100000);
    history_append(sample);
    last=now;
    if (now>=save_at) { history_save(); save_at=now+60000; }
}

/* Walk even the configured parent directories without following links. */
static int generation_open(const char *path, bool directory) {
    char buf[PATH_MAX];
    if (*path != '/' || strlen(path) >= sizeof buf) return -1;
    strcpy(buf, path);
    int flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
    int fd = open("/", flags | O_DIRECTORY);
    char *rest = buf + 1, *name;
    while (fd >= 0 && (name = strsep(&rest, "/"))) {
        if (!*name || !strcmp(name, ".") || !strcmp(name, "..")) {
            close(fd);
            return -1;
        }
        int child = openat(fd, name, flags | (rest || directory ? O_DIRECTORY : 0));
        close(fd);
        fd = child;
    }
    return fd;
}

static bool generation_id(const char *s) {
    return s && strlen(s) == 64 && strspn(s, "0123456789abcdef") == 64;
}

/* Boot snapshot, not the privileged selection.json. The optional fourth
 * field is the previous confirmed ID, never inferred from directory order. */
static bool generation_selection(JBuf *body) {
    int fd = generation_open(hemlin_env("HEMLIN_SELECTION_FILE", "/run/hemlin-selection"), false);
    if (fd < 0) return false;
    char buf[160];
    struct stat st;
    bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 &&
              st.st_size < (off_t)sizeof buf && read(fd, buf, sizeof buf) == st.st_size;
    close(fd);
    if (!ok || memchr(buf, 0, st.st_size)) return false;
    buf[st.st_size] = 0;
    if (buf[st.st_size - 1] == '\n') buf[st.st_size - 1] = 0;
    char *rest = buf;
    char *active = strsep(&rest, " ");
    char *role = strsep(&rest, " ");
    char *trial = strsep(&rest, " ");
    if (!generation_id(active) || !role || (strcmp(role, "reference") && strcmp(role, "runtime")) ||
        !trial || (strcmp(trial, "true") && strcmp(trial, "false")) ||
        (rest && (!generation_id(rest) || !strcmp(active, rest)))) return false;
    jb_add(body, "\"active\":\"%s\",\"role\":\"%s\",\"trial\":%s,\"previous\":", active, role, trial);
    if (rest) jb_str(body, rest);
    else jb_add(body, "null");
    return true;
}

static int generation_compare(const void *a, const void *b) {
    return strcmp(a, b);
}

static void route_generations(Resp *r) {
    JBuf *body = &r->body;
    jb_add(body, "{");
    if (!generation_selection(body))
        jb_add(body, "\"active\":null,\"role\":null,\"trial\":null,\"previous\":null");
    jb_add(body, ",\"available\":");
    int fd = generation_open(hemlin_env("HEMLIN_GENERATIONS_DIR", "/var/lib/thorn/system/generations"), true);
    DIR *dir = fd < 0 ? NULL : fdopendir(fd);
    if (!dir) {
        if (fd >= 0) close(fd);
        jb_add(body, "null}");
        return;
    }
    /* Bound work on the synchronous request path. Never report a partial
     * scan as complete, and never open any generation's contents. */
    char ids[256][65];
    size_t count = 0;
    bool complete = false;
    for (int scanned = 0; scanned < 4096; scanned++) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) { complete = !errno; break; }
        if (!generation_id(entry->d_name)) continue;
        struct stat st;
        if (fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW)) break;
        if (!S_ISDIR(st.st_mode)) continue;
        if (count == sizeof ids / sizeof *ids) break;
        strcpy(ids[count++], entry->d_name);
    }
    closedir(dir);
    if (!complete) {
        jb_add(body, "null}");
        return;
    }
    qsort(ids, count, sizeof *ids, generation_compare);
    jb_add(body, "[");
    for (size_t i = 0; i < count; i++) jb_add(body, "%s\"%s\"", i ? "," : "", ids[i]);
    jb_add(body, "]}");
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool url_decode(const char *src, size_t n, char *dst, size_t cap) {
    size_t out = 0;
    for (size_t i = 0; i < n; i++) {
        char c = src[i];
        if (c == '+') c = ' ';
        else if (c == '%') {
            if (i + 2 >= n) return false;
            int hi = hex_val(src[i + 1]), lo = hex_val(src[i + 2]);
            if (hi < 0 || lo < 0) return false;
            c = (char)((hi << 4) | lo);
            i += 2;
        }
        if (c == '\0' || out + 1 >= cap) return false;
        dst[out++] = c;
    }
    dst[out] = '\0';
    return true;
}

static bool contains_ci(const char *hay, const char *needle) {
    if (!*needle) return true;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nlen) return true;
    }
    return false;
}

static bool log_query_param(const char *query, const char *key, char *out, size_t cap) {
    if (!query) return false;
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t len = amp ? (size_t)(amp - p) : strlen(p);
        if (len > klen && !strncmp(p, key, klen) && p[klen] == '=') {
            return url_decode(p + klen + 1, len - klen - 1, out, cap);
        }
        if (!amp) break;
        p = amp + 1;
    }
    return false;
}

static void nas_error(Resp *r, int status, const char *error);

static void route_logs(Resp *r, const char *query) {
    char source[16] = "all";
    char needle[129] = "";
    char limit_s[16] = "";
    int limit = 50;
    if (query) {
        if (strstr(query, "source=") && !log_query_param(query, "source", source, sizeof source)) {
            nas_error(r, 400, "Invalid log source"); return;
        }
        if (strstr(query, "q=") && !log_query_param(query, "q", needle, sizeof needle)) {
            nas_error(r, 400, "Invalid log query"); return;
        }
        if (log_query_param(query, "limit", limit_s, sizeof limit_s) && limit_s[0]) {
            char *end = NULL;
            long v = strtol(limit_s, &end, 10);
            if (*end || v < 1 || v > 200) {
                nas_error(r, 400, "Invalid log limit"); return;
            }
            limit = (int)v;
        }
    }
    if (strcmp(source, "all") && strcmp(source, "system") &&
        strcmp(source, "auth") && strcmp(source, "service") && strcmp(source, "storage")) {
        nas_error(r, 400, "Invalid log source"); return;
    }
    struct { const char *name; const char *env; const char *def; bool ok; } srcs[4] = {
        { "system",  "HEMLIN_LOG_SYSTEM",  "/var/log/messages",        false },
        { "auth",    "HEMLIN_LOG_AUTH",    "/var/log/auth.log",        false },
        { "service", "HEMLIN_LOG_SERVICE", "/var/log/hemlin-nasd.log", false },
        { "storage", "HEMLIN_LOG_STORAGE", "/var/log/storage.log",     false },
    };
    struct LogEntry { const char *source; char line[513]; };
    struct LogEntry *ring = calloc((size_t)limit, sizeof *ring);
    if (!ring) { nas_error(r, 500, "Out of memory"); return; }
    size_t total = 0;
    for (int s = 0; s < 4; s++) {
        if (strcmp(source, "all") && strcmp(source, srcs[s].name)) continue;
        int fd = generation_open(hemlin_env(srcs[s].env, srcs[s].def), false);
        if (fd < 0) continue;
        struct stat st;
        if (fstat(fd, &st) || !S_ISREG(st.st_mode)) { close(fd); continue; }
        srcs[s].ok = true;
        const off_t cap = 65536;
        bool skipped = false;
        if (st.st_size > cap) {
            if (lseek(fd, st.st_size - cap, SEEK_SET) < 0) { close(fd); srcs[s].ok = false; continue; }
            skipped = true;
        }
        char buf[65537];
        size_t got = 0;
        while (got < (size_t)cap) {
            ssize_t n = read(fd, buf + got, (size_t)cap - got);
            if (n <= 0) break;
            got += (size_t)n;
        }
        close(fd);
        for (size_t i = 0; i < got; i++) if (buf[i] == '\0') buf[i] = ' ';
        buf[got] = '\0';
        char *cursor = buf;
        if (skipped) {
            char *nl = strchr(cursor, '\n');
            if (!nl) continue;
            cursor = nl + 1;
        }
        while (*cursor) {
            char *nl = strchr(cursor, '\n');
            if (nl) *nl = '\0';
            size_t len = strlen(cursor);
            if (len > 0 && cursor[len - 1] == '\r') cursor[--len] = '\0';
            if (len > 0 && contains_ci(cursor, needle)) {
                size_t idx = total++ % (size_t)limit;
                ring[idx].source = srcs[s].name;
                size_t copy = len < sizeof ring[idx].line - 1 ? len : sizeof ring[idx].line - 1;
                memcpy(ring[idx].line, cursor, copy);
                ring[idx].line[copy] = '\0';
            }
            if (!nl) break;
            cursor = nl + 1;
        }
    }
    JBuf *body = &r->body;
    jb_add(body, "{\"source\":");
    jb_str(body, source);
    jb_add(body, ",\"query\":");
    jb_str(body, needle);
    jb_add(body, ",\"limit\":%d,\"sources\":{", limit);
    for (int s = 0; s < 4; s++) {
        jb_add(body, "%s\"%s\":%s", s ? "," : "", srcs[s].name, srcs[s].ok ? "true" : "false");
    }
    jb_add(body, "},\"entries\":[");
    size_t count = total < (size_t)limit ? total : (size_t)limit;
    size_t start = total > (size_t)limit ? total - (size_t)limit : 0;
    for (size_t i = 0; i < count; i++) {
        size_t idx = (start + i) % (size_t)limit;
        jb_add(body, "%s{\"source\":", i ? "," : "");
        jb_str(body, ring[idx].source);
        jb_add(body, ",\"line\":");
        jb_str(body, ring[idx].line);
        jb_add(body, "}");
    }
    jb_add(body, "]}");
    free(ring);
}

static void route_system(Resp *r) {
    static CpuCounters cpu;
    long long mem_total=0, mem_avail=0;
    memory_bytes(&mem_total,&mem_avail);
    double up = 0;
    FILE *f = fopen("/proc/uptime", "r");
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
    jb_add(&r->body,",\"kernel\":");
    jb_str(&r->body,un.release);
    jb_add(&r->body,
           ",\"mem_total\":%lld,\"mem_avail\":%lld,"
           "\"uptime_s\":%.0f,\"load\":[%.2f,%.2f,%.2f],\"version\":\"%s\"",
           mem_total, mem_avail, up, l1, l5, l15, HEMLIN_VERSION);
    const char *role = hemlin_env("HEMLIN_ROLE", "unknown");
    bool runtime = !strcmp(role, "runtime");
    const char *inactive = !strcmp(role, "nas-full") ? "disabled" : "unknown";
    jb_add(&r->body, ",\"role\":");
    jb_str(&r->body, role);
    boot_metadata(&r->body);
    jb_add(&r->body, ",\"cpu_percent\":%d,\"cores\":%ld,\"arch\":",
           cpu_usage(&cpu), sysconf(_SC_NPROCESSORS_ONLN));
    jb_str(&r->body, un.machine);
    jb_add(&r->body, ",\"writes_allowed\":%s,\"tools\":{\"lsblk\":%s,\"zfs\":%s,\"smbd\":%s,\"hemvm\":%s}",
           portal_readonly() || viewer ? "false" : "true", portal_tool("lsblk") ? "true" : "false",
           portal_tool("zfs") && portal_tool("zpool") ? "true" : "false",
           portal_tool("smbd") ? "true" : "false", portal_tool("hemvm") ? "true" : "false");
    jb_add(&r->body, ",\"local_setup\":%s,\"services\":{\"docker\":\"%s\",\"k3s\":\"%s\"}}",
           local_setup() ? "true" : "false",
           runtime ? process_status("/run/dockerd.pid", "dockerd") : inactive,
           runtime ? process_status("/run/k3s.pid", "k3s") : inactive);
}

static void route_jobs(Resp *r, const char *verb) {
    if (verb) {
        const Verb *v = verb_find(verb);
        if (!v) {
            r->status = 404;
            jb_add(&r->body, "{\"error\":\"unknown verb\"}");
            return;
        }
        Job *j = begin_job(r,verb,"");
        if (!j) return;
        char *out = strcmp(verb, "meminfo") == 0 ? meminfo_run() : verb_run(v);
        job_finish(j, out, out != NULL);
        job_reply(r,j);
        return;
    }
    jb_add(&r->body, "{\"jobs\":[");
    bool first = true;
    for (int id=JOB_NEXT-1; id>0 && JOB_NEXT-id<=MAX_JOBS; id--) {
        int i=(id-1)%MAX_JOBS;
        if (!first) jb_add(&r->body, ",");
        first = false;
        jb_add(&r->body, "{\"id\":%d,\"verb\":", JOBS[i].id);
        jb_str(&r->body, JOBS[i].verb);
        jb_add(&r->body,",\"target\":");
        jb_str(&r->body,JOBS[i].target);
        jb_add(&r->body, ",\"state\":");
        jb_str(&r->body, JOBS[i].state);
        if (!strcmp(JOBS[i].verb,"run_install") && JOBS[i].output) {
            jb_add(&r->body,",\"output\":");
            jb_str(&r->body,JOBS[i].output);
        }
        jb_add(&r->body, ",\"ms\":%lld}",
               (JOBS[i].ended_ms ? JOBS[i].ended_ms - JOBS[i].started_ms : 0));
    }
    jb_add(&r->body, "]}");
}

/* ------------------------------------------------------------------ */
/* users — managed names in state, facts from passwd                   */
/* ------------------------------------------------------------------ */

static void route_users(Resp *r) {
    jb_add(&r->body, "{\"users\":[");
    for (int i = 0; i < STATE.n_users; i++) {
        const char *name = STATE.user[i];
        PasswdFact fact = passwd_lookup(name);
        if (i) jb_add(&r->body, ",");
        jb_add(&r->body, "{\"name\":");
        jb_str(&r->body, name);
        if (fact.found) {
            jb_add(&r->body, ",\"uid\":%ld,\"home\":", fact.uid);
            jb_str(&r->body, fact.home);
            jb_add(&r->body, ",\"shell\":");
            jb_str(&r->body, fact.shell);
            jb_add(&r->body, ",\"exists\":true}");
        } else {
            jb_add(&r->body, ",\"exists\":false}");
        }
    }
    jb_add(&r->body, "]}");
}

static void route_user_add(Resp *r, const char *body) {
    JV *jv = jv_parse(body);
    const char *name = jv ? jv_str(jv, "name") : NULL;
    if (!name) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"user name required\"}");
        jv_free(jv);
        return;
    }
    if (!valid_name(name, false)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"invalid user name\"}");
        jv_free(jv);
        return;
    }
    for (int i = 0; i < STATE.n_users; i++) {
        if (!strcmp(STATE.user[i], name)) {
            r->status = 409;
            jb_add(&r->body, "{\"error\":\"user already managed\"}");
            jv_free(jv);
            return;
        }
    }
    if (local_setup() && (strcmp(name, "admin") || !local_user())) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"Only the locked NAS account can be enrolled\"}");
        jv_free(jv);
        return;
    }
    if (!local_setup() && passwd_lookup(name).found) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"name exists on the system\"}");
        jv_free(jv);
        return;
    }
    if (STATE.n_users == MAX_USERS) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"user capacity reached\"}");
        jv_free(jv);
        return;
    }
    /* The name must outlive the parse tree: it joins the argv array. */
    char *owned = strdup(name);
    jv_free(jv);
    if (!owned) {
        r->status = 500;
        jb_add(&r->body, "{\"error\":\"out of memory\"}");
        return;
    }
    char *argv[] = {"useradd", "-m", owned, NULL};
    Job *job = begin_job(r,local_setup() ? "user-enroll" : "user-add",owned);
    if (!job) { free(owned); return; }
    int code = -1;
    char *out = local_setup() ? NULL : argv_capture(argv, &code);
    bool ok = local_setup() || (out != NULL && code == 0);
    if (ok) {
        char *copy = strdup(owned);
        if (!copy) {
            ok = false;
        } else {
            STATE.user[STATE.n_users++] = copy;
            if (!state_save()) {
                free(STATE.user[--STATE.n_users]);
                STATE.user[STATE.n_users] = NULL;
                ok = false;
            }
        }
    }
    job_finish(job, out, ok);
    job_reply(r, job);
    free(owned);
}

static void route_user_remove(Resp *r, const char *name) {
    if (local_setup()) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"The NAS account is managed at boot\"}");
        return;
    }
    if (!valid_name(name, false)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"invalid user name\"}");
        return;
    }
    int idx = -1;
    for (int i = 0; i < STATE.n_users; i++)
        if (!strcmp(STATE.user[i], name)) { idx = i; break; }
    if (idx < 0) {
        r->status = 404;
        jb_add(&r->body, "{\"error\":\"unknown user\"}");
        return;
    }
    char *argv[] = {"userdel", "-r", (char *)name, NULL};
    Job *job = begin_job(r,"user-del",name);
    if (!job) return;
    int code = -1;
    char *out = argv_capture(argv, &code);
    bool ok = out != NULL && code == 0;
    /* shadow-utils: account absent (6) or home cleanup failed (12).
     * Keep the diagnostic, but avoid recreating a deleted account. */
    if (out && (code == 6 || code == 12)) {
        PasswdFact after = passwd_lookup(name);
        ok = after.complete && !after.found;
    }
    if (ok) {
        char *saved = STATE.user[idx];
        for (int i = idx; i < STATE.n_users - 1; i++) STATE.user[i] = STATE.user[i + 1];
        STATE.user[--STATE.n_users] = NULL;
        if (!state_save()) {
            for (int i = STATE.n_users; i > idx; i--) STATE.user[i] = STATE.user[i - 1];
            STATE.user[idx] = saved;
            STATE.n_users++;
            ok = false;
        } else {
            free(saved);
        }
    }
    job_finish(job, out, ok);
    job_reply(r, job);
}

/* ------------------------------------------------------------------ */
/* disks — loop-file data disks: candidates + desired state            */
/* ------------------------------------------------------------------ */

static int disk_index(const char *name) {
    for (int i = 0; i < STATE.n_disks; i++)
        if (!strcmp(STATE.disk[i].name, name)) return i;
    return -1;
}

/* Failed-step job output: the step name plus whatever the verb captured.
 * Takes ownership of out. */
static char *step_failure(const char *step, char *out) {
    char msg[768];
    int mn = snprintf(msg, sizeof(msg), "failed at %s", step);
    if (out && mn > 0 && (size_t)mn < sizeof(msg) - 2)
        snprintf(msg + mn, sizeof(msg) - (size_t)mn, ": %s", out);
    free(out);
    return strdup(msg);
}

static void route_disks(Resp *r) {
    jb_add(&r->body, "{\"disks\":[");
    for (int i = 0; i < STATE.n_disks; i++) {
        const Disk *d = &STATE.disk[i];
        if (i) jb_add(&r->body, ",");
        jb_add(&r->body, "{\"name\":");
        jb_str(&r->body, d->name);
        jb_add(&r->body, ",\"file\":");
        jb_str(&r->body, d->file);
        jb_add(&r->body, ",\"size\":%llu,\"loop\":", d->size);
        jb_str(&r->body, d->loop);
        jb_add(&r->body, ",\"fs\":");
        jb_str(&r->body, d->fs);
        jb_add(&r->body, ",\"mountpoint\":");
        jb_str(&r->body, d->mountpoint);
        bool mounted = disk_ready(d);
        struct statvfs fs;
        if (mounted && !statvfs(d->mountpoint, &fs) && fs.f_blocks && fs.f_frsize &&
            fs.f_bfree <= fs.f_blocks) {
            jb_add(&r->body, ",\"available_bytes\":%llu,\"used_percent\":%d",
                   (unsigned long long)fs.f_bavail * fs.f_frsize,
                   (int)(100.0 * (fs.f_blocks - fs.f_bfree) / fs.f_blocks));
        }
        int refs = 0;
        for (int k = 0; k < STATE.n_shares; k++)
            if (!strcmp(STATE.share[k].disk, d->name)) refs++;
        jb_add(&r->body, ",\"share_count\":%d,\"mounted\":%s}", refs, mounted ? "true" : "false");
    }
    jb_add(&r->body, "],\"candidates\":[");
    int n = 0;
    const char *error = NULL;
    Device *devs = inventory_scan(&n, &error);
    if (error) {
        jb_add(&r->body, "],\"candidates_error\":");
        jb_str(&r->body, error);
        jb_add(&r->body, "}");
        return;
    }
    for (int i = 0; i < n; i++) {
        if (i) jb_add(&r->body, ",");
        jb_add(&r->body, "{");
        device_fields(&r->body, &devs[i]);
        jb_add(&r->body, ",\"reason\":");
        jb_str(&r->body, disk_reason(&devs[i], devs, n));
        jb_add(&r->body, "}");
    }
    for (int i = 0; i < n; i++) device_free(&devs[i]);
    free(devs);
    jb_add(&r->body, "],\"candidates_error\":null}");
}

/* Routes own validation, jobs and persistence. A zeroed transaction tracks
 * partial creation until state_save commits it. Output belongs to the caller. */
typedef struct {
    Disk disk;
    bool created, mounted;
} DiskCreate;

typedef struct {
    bool (*create)(DiskCreate *, const char *, unsigned long long, char **);
    void (*rollback)(DiskCreate *);
    bool (*remove)(Disk, char **);
    void (*restore)(Disk *);
} StorageHost;

static bool ext4_create(DiskCreate *txn, const char *owned, unsigned long long mb,
                        char **output) {
    Disk *disk = &txn->disk;
    char disks_dir[512], mount_root[512];
    char *file = disk->file, *mountpoint = disk->mountpoint;
    snprintf(disks_dir, sizeof(disks_dir), "%s/disks", state_dir());
    snprintf(mount_root, sizeof(mount_root), "%s/mnt", state_dir());
    snprintf(file, sizeof(disk->file), "%s/disks/%s.img", state_dir(), owned);
    snprintf(mountpoint, sizeof(disk->mountpoint), "%s/%s", mount_root, owned);
    unsigned long long bytes = mb * (1024ULL * 1024ULL);

    char step[32] = "state";
    char *out = NULL;
    int code = -1;
    char *loop = disk->loop;
    bool ok = mkdir_p(state_dir()) && mkdir_p(disks_dir) && mkdir_p(mount_root);
    if (ok) {
        strcpy(step, "exclusive image creation");
        int fd = open(file, O_WRONLY | O_CREAT | O_EXCL, 0600);
        txn->created = fd >= 0;
        ok = fd >= 0 && ftruncate(fd, (off_t)bytes) == 0;
        if (fd >= 0 && close(fd) != 0) ok = false;
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "losetup");
        char *argv[] = {"losetup", "--find", "--show", file, NULL};
        free(out);
        out = argv_capture(argv, &code);
        char *dev = out ? trim(out) : NULL;
        ok = dev && code == 0 && loop_device_ok(dev) && strlen(dev) < sizeof(disk->loop);
        if (ok) strcpy(loop, dev);
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "mkfs");
        char *argv[] = {"mkfs.ext4", "-q", loop, NULL};
        free(out);
        out = argv_capture(argv, &code);
        ok = out != NULL && code == 0;
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "mountpoint");
        ok = mkdir_p(mountpoint);
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "mount");
        /* The service's private mount namespace (ProtectSystem +
         * ReadWritePaths) would hide the mount from NFS/SMB clients and
         * from the host. Mount through PID 1's namespace instead: the
         * loop device and the mountpoint exist in both trees, and the
         * service namespace is a slave of the host's, so the mount also
         * propagates back in — the daemon sees what clients see. */
        char *argv[] = {"nsenter", "--mount=/proc/1/ns/mnt", "mount",
                        loop, mountpoint, NULL};
        free(out);
        out = argv_capture(argv, &code);
        ok = out != NULL && code == 0;
        txn->mounted = code == 0;
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "ownership");
        /* mkfs.ext4 leaves the fs root and lost+found root-owned, and
         * the label step below sets the security xattr on them — hand
         * both to the daemon's own user first (needs CAP_CHOWN). The step
         * also permits creating shares without SELinux publication. */
        if (getuid() != 0) {
            char own[32], lost[512];
            snprintf(own, sizeof(own), "%lu:%lu",
                     (unsigned long)getuid(), (unsigned long)getgid());
            snprintf(lost, sizeof(lost), "%s/lost+found", mountpoint);
            char *argv[] = {"chown", own, mountpoint, lost, NULL};
            free(out);
            out = argv_capture(argv, &code);
            ok = out != NULL && code == 0;
        }
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "label");
        free(out);
        ok = label_selinux(mountpoint, &out, &code);
    }
    if (ok) {
        snprintf(disk->name, sizeof(disk->name), "%s", owned);
        disk->size = bytes;
        snprintf(disk->fs, sizeof(disk->fs), "%s", "ext4");
    }
    *output = ok ? out : step_failure(step, out);
    return ok;
}

static void ext4_rollback(DiskCreate *txn) {
    Disk *d = &txn->disk;
    int code = -1;
    if (txn->mounted) {
        char *undo[] = {"nsenter", "--mount=/proc/1/ns/mnt", "umount", d->mountpoint, NULL};
        free(argv_capture(undo, &code));
        if (code != 0) return; /* Keep the mounted image and attachment. */
        txn->mounted = false;
    }
    if (*d->loop) {
        char *argv[] = {"losetup", "-d", d->loop, NULL};
        free(argv_capture(argv, &code));
        if (code != 0) return;
        d->loop[0] = 0;
    }
    if (txn->created && !unlink(d->file)) txn->created = false;
}

static bool ext4_remove(Disk disk, char **output) {
    char step[32] = "umount";
    char *out = NULL;
    int code = -1;
    bool ok = true;
    bool attached = devnode_exists(disk.loop);
    if ((attached && !loop_attached(disk.loop, disk.file)) ||
        (mountpoint_active(disk.mountpoint) && !disk_ready(&disk))) {
        *output = step_failure("loop ownership", NULL);
        return false;
    }
    if (mountpoint_active(disk.mountpoint)) {
        /* Host namespace, like the disk-add mount: clients must see it. */
        char *argv[] = {"nsenter", "--mount=/proc/1/ns/mnt", "umount",
                        disk.mountpoint, NULL};
        out = argv_capture(argv, &code);
        ok = out != NULL && code == 0;
    }
    /* A loop device that is already gone means reboot drift, not failure. */
    if (ok && attached) {
        snprintf(step, sizeof(step), "%s", "losetup");
        char *argv[] = {"losetup", "-d", disk.loop, NULL};
        free(out);
        out = argv_capture(argv, &code);
        ok = out != NULL && code == 0;
    }
    *output = ok ? out : step_failure(step, out);
    return ok;
}

static void ext4_restore(Disk *d);

static const StorageHost storage_host = {
    .create = ext4_create,
    .rollback = ext4_rollback,
    .remove = ext4_remove,
    .restore = ext4_restore,
};

static void route_disk_add(Resp *r, const char *body) {
    JV *jv = jv_parse(body);
    const char *name = jv ? jv_str(jv, "name") : NULL;
    const JV *size = jv ? jv_get(jv, "size_mb") : NULL;
    if (!name) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"disk name and size_mb required\"}");
        jv_free(jv);
        return;
    }
    if (!valid_name(name, true)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"invalid disk name\"}");
        jv_free(jv);
        return;
    }
    if (local_setup()) {
        const char *source = jv_str(jv, "source");
        Disk d = {.name = "state", .file = "/dev/vdb", .fs = "ext4", .mountpoint = "/run/hemlin-data"};
        struct statvfs fs;
        bool valid = !strcmp(name, d.name) && source && !strcmp(source, "state") && !size &&
            !STATE.n_disks && STATE.n_users && local_user() && local_disk(&d) &&
            !statvfs(d.mountpoint, &fs);
        jv_free(jv);
        if (!valid) {
            r->status = 409;
            jb_add(&r->body, "{\"error\":\"Enroll admin and select the available state volume\"}");
            return;
        }
        Job *job = begin_job(r,"disk-enroll",d.name);
        if (!job) return;
        d.size = (unsigned long long)fs.f_blocks * fs.f_frsize;
        STATE.disk[STATE.n_disks++] = d;
        bool saved = state_save();
        if (!saved) STATE.n_disks--;
        job_finish(job, NULL, saved);
        job_reply(r, job);
        return;
    }
    unsigned long long mb = 0;
    if (!size || size->type != JV_NUM || size->num < 1 ||
        size->num > (double)MAX_DISK_MB ||
        size->num != (double)(unsigned long long)size->num) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"size_mb must be a positive integer\"}");
        jv_free(jv);
        return;
    }
    mb = (unsigned long long)size->num;
    if (disk_index(name) >= 0) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"disk already managed\"}");
        jv_free(jv);
        return;
    }
    /* A name the collector already sees belongs to the hardware, not to us. */
    int seen = 0;
    const char *scan_error = NULL;
    Device *devs = inventory_scan(&seen, &scan_error);
    if (devs) {
        bool clash = false;
        for (int i = 0; i < seen; i++)
            if (!strcmp(devs[i].name, name)) clash = true;
        for (int i = 0; i < seen; i++) device_free(&devs[i]);
        free(devs);
        if (clash) {
            r->status = 409;
            jb_add(&r->body, "{\"error\":\"inventory device with this name\"}");
            jv_free(jv);
            return;
        }
    }
    if (STATE.n_disks == MAX_DISKS) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"disk capacity reached\"}");
        jv_free(jv);
        return;
    }
    char *owned = strdup(name);
    jv_free(jv);
    if (!owned) {
        r->status = 500;
        jb_add(&r->body, "{\"error\":\"out of memory\"}");
        return;
    }
    Job *job = begin_job(r,"disk-create",owned);
    if (!job) { free(owned); return; }
    DiskCreate txn = {0};
    char *output = NULL;
    bool ok = storage_host.create(&txn, owned, mb, &output);
    if (ok) {
        STATE.disk[STATE.n_disks++] = txn.disk;
        if (!state_save()) {
            STATE.n_disks--;
            output = step_failure("state", output);
            ok = false;
        }
    }
    if (!ok) storage_host.rollback(&txn);
    job_finish(job, output, ok);
    job_reply(r, job);
    free(owned);
}

static void route_disk_remove(Resp *r, const char *name) {
    if (local_setup()) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"The state volume cannot be removed\"}");
        return;
    }
    if (!valid_name(name, true)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"invalid disk name\"}");
        return;
    }
    int idx = disk_index(name);
    if (idx < 0) {
        r->status = 404;
        jb_add(&r->body, "{\"error\":\"unknown disk\"}");
        return;
    }
    for (int i = 0; i < STATE.n_shares; i++) {
        if (!strcmp(STATE.share[i].disk, name)) {
            r->status = 409;
            jb_add(&r->body, "{\"error\":\"disk still has shares\"}");
            return;
        }
    }
    Disk disk = STATE.disk[idx]; /* a snapshot; state shrinks only on success */
    Job *job = begin_job(r,"disk-remove",name);
    if (!job) return;
    char *output = NULL;
    bool ok = storage_host.remove(disk, &output);
    if (ok) {
        Disk saved = disk;
        for (int i = idx; i < STATE.n_disks - 1; i++) STATE.disk[i] = STATE.disk[i + 1];
        STATE.n_disks--;
        if (!state_save()) {
            for (int i = STATE.n_disks; i > idx; i--) STATE.disk[i] = STATE.disk[i - 1];
            STATE.disk[idx] = saved;
            STATE.n_disks++;
            output = step_failure("state", output);
            ok = false;
        } else {
            /* Make the state rename durable before destroying the image.
             * An interrupted cleanup leaves an exclusively reserved file. */
            int dir = open(state_dir(), O_RDONLY | O_DIRECTORY);
            if (dir < 0 || fsync(dir) != 0 || unlink(disk.file) != 0) {
                output = step_failure("image cleanup", output);
                ok = false;
            } else {
                rmdir(disk.mountpoint);
            }
            if (dir >= 0) close(dir);
        }
    }
    job_finish(job, output, ok);
    job_reply(r, job);
}

/* ------------------------------------------------------------------ */
/* shares — an exported directory on a managed disk                    */
/* ------------------------------------------------------------------ */

static int share_index(const char *name) {
    for (int i = 0; i < STATE.n_shares; i++)
        if (!strcmp(STATE.share[i].name, name)) return i;
    return -1;
}

static bool reserved_share(const char *name) {
    return !strcasecmp(name, "global") || !strcasecmp(name, "homes") ||
           !strcasecmp(name, "printers");
}

/* The published copies must be world-readable: mkstemp's 0600 hides them
 * from smbd's root-side readers — samba-dcerpcd (the srvsvc pipe) runs
 * under an SELinux domain without dac_override, and its config load dies
 * on a 0600 include, leaving `smbclient -L` empty. The private copies in
 * the state directory keep 0600: only the daemon (owner) reads them. */
static bool write_fragment(const char *dir, const char *file, const JBuf *j,
                           bool published) {
    char path[1024], tmp[1040];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof(path)) return false;
    snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path);
    int fd = mkstemp(tmp);
    if (fd < 0) return false;
    bool ok = true;
    if (published && fchmod(fd, 0644) != 0) ok = false;
    FILE *f = ok ? fdopen(fd, "wb") : NULL;
    if (!f) close(fd);
    else {
        ok = fwrite(j->buf, 1, j->len, f) == j->len &&
             fflush(f) == 0 && fsync(fd) == 0;
        if (fclose(f) != 0) ok = false;
    }
    if (ok && rename(tmp, path) == 0) return true;
    unlink(tmp);
    return false;
}

static bool publish_fragment(const char *env, const char *file, const JBuf *j,
                             char **argv) {
    const char *dir = hemlin_setting(env);
    if (!dir || !*dir) return true;
    if (*dir != '/' || !write_fragment(dir, file, j, true)) return false;
    int code = -1;
    free(argv_capture(argv, &code));
    return code == 0;
}

static bool publication_ok;

static bool apply_share_acl(char *path, char **out) {
    const char *group = hemlin_setting("HEMLIN_ACL_GROUP");
    if (!group || !*group) return true;
    if (!valid_name(group, false)) return false;
    char acl[128];
    snprintf(acl, sizeof(acl), "g:%s:rwx,d:g:%s:rwx", group, group);
    char *argv[] = {"setfacl", "-m", acl, "--", path, NULL};
    int code = -1;
    *out = argv_capture(argv, &code);
    return *out && code == 0;
}
static bool publishing(void) {
    return *hemlin_env("HEMLIN_NFS_DIR", "") || *hemlin_env("HEMLIN_SAMBA_DIR", "");
}

/* Walk one component at a time, never following links or nested mounts. */
static int open_child(int dir,const char *name,bool directory) {
    struct stat parent,st;
    if (fstat(dir,&parent) || fstatat(dir,name,&st,AT_SYMLINK_NOFOLLOW) ||
        st.st_dev!=parent.st_dev || (!S_ISDIR(st.st_mode) &&
        (directory || !S_ISREG(st.st_mode) || st.st_nlink!=1))) return -1;
    int flags=O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC|(S_ISDIR(st.st_mode)?O_DIRECTORY:0);
#ifdef __linux__
    struct open_how how={.flags=(uint64_t)flags,.resolve=RESOLVE_NO_XDEV|RESOLVE_NO_SYMLINKS|RESOLVE_BENEATH};
    int fd=(int)syscall(SYS_openat2,dir,name,&how,sizeof how);
#else
    int fd=openat(dir,name,flags);
#endif
    struct stat opened;
    if (fd>=0 && (fstat(fd,&opened) || st.st_dev!=opened.st_dev || st.st_ino!=opened.st_ino ||
        (S_ISREG(opened.st_mode) && opened.st_nlink!=1))) { close(fd); return -1; }
    return fd;
}

static int share_open(const Share *share) {
    int di=disk_index(share->disk);
    if (di<0 || !disk_ready(&STATE.disk[di])) return -1;
    int dir=open(STATE.disk[di].mountpoint,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if (dir<0) return -1;
    int fd=open_child(dir,share->name,true);
    close(dir);
    return fd;
}

static bool share_ready(const Share *share) {
    int fd=share_open(share);
    if (fd<0) return false;
    close(fd);
    return true;
}

/* Desired state is committed before publication. Always attempt both services. */
static char *exports_apply(bool reconcile) {
    publication_ok = false;
    char dir[1024];
    int n = snprintf(dir, sizeof(dir), "%s/exports", state_dir());
    if (n < 0 || (size_t)n >= sizeof(dir) || !mkdir_p(dir))
        return step_failure("exports directory", NULL);
    JBuf nfs = {0}, smb = {0};
    bool smb_valid = true, complete = true;
    jb_add(&nfs, "# hemlin generated exports — do not edit\n");
    jb_add(&smb, "# hemlin generated shares — do not edit\n");
    for (int i = 0; i < STATE.n_shares; i++) {
        const Share *s = &STATE.share[i];
        int di = disk_index(s->disk);
        if (!share_ready(s)) { complete = false; continue; }
        const char *mount = STATE.disk[di].mountpoint;
        if (reconcile && !s->imported) {
            char path[600], *out = NULL;
            snprintf(path, sizeof(path), "%s/%s", mount, s->name);
            bool ok = apply_share_acl(path, &out);
            free(out);
            if (!ok) { complete = false; continue; }
        }
        if (reserved_share(s->name)) smb_valid = false;
        for (int k = 0; k < i; k++)
            if (!strcasecmp(STATE.share[k].name, s->name)) smb_valid = false;
        jb_add(&nfs, "%s/%s *(rw,sync,no_subtree_check)\n", mount, s->name);
        jb_add(&smb, "[%s]\n    path = %s/%s\n    read only = %s\n    guest ok = no\n",
               s->name, mount, s->name, s->smb_ro ? "yes" : "no");
        if (*s->group) jb_add(&smb,"    valid users = +%s\n",s->group);
    }
    char *exportfs[] = {"exportfs", "-r", NULL};
    char *reload[] = {"smbcontrol", "smbd", "reload-config", NULL};
    bool a = write_fragment(dir, "hemlin.exports", &nfs, false) &&
             publish_fragment("HEMLIN_NFS_DIR", "hemlin.exports", &nfs, exportfs);
    bool b = smb_valid && write_fragment(dir, "hemlin.conf", &smb, false) &&
             publish_fragment("HEMLIN_SAMBA_DIR", "hemlin.conf", &smb, reload);
    free(nfs.buf);
    free(smb.buf);
    if (!complete) return step_failure("share mount or ACL verification", NULL);
    publication_ok = a && b;
    if (publication_ok) return NULL;
    return step_failure(!a && !b ? "NFS and Samba" : !a ? "NFS" : "Samba",
                        strdup("state saved, check fragment and reload"));
}

static void route_shares(Resp *r) {
    jb_add(&r->body, "{\"shares\":[");
    for (int i = 0; i < STATE.n_shares; i++) {
        const Share *s = &STATE.share[i];
        int di = disk_index(s->disk);
        if (i) jb_add(&r->body, ",");
        jb_add(&r->body, "{\"name\":");
        jb_str(&r->body, s->name);
        jb_add(&r->body, ",\"disk\":");
        jb_str(&r->body, s->disk);
        jb_add(&r->body,",\"imported\":%s",s->imported?"true":"false");
        jb_add(&r->body,",\"smb_group\":");
        jb_str(&r->body,s->group);
        jb_add(&r->body, ",\"smb_read_only\":%s,\"ready\":%s,\"smb_status\":\"%s\"",
               s->smb_ro ? "true" : "false", share_ready(s) ? "true" : "false",
               !*hemlin_env("HEMLIN_SAMBA_DIR", "") ? "local only" :
               publication_ok ? "reload accepted" : "check exports");
        jb_add(&r->body, ",\"path\":");
        if (di >= 0) {
            char path[600];
            snprintf(path, sizeof(path), "%s/%s", STATE.disk[di].mountpoint, s->name);
            jb_str(&r->body, path);
        } else {
            jb_str(&r->body, "");
        }
        jb_add(&r->body, "}");
    }
    jb_add(&r->body, "]}");
}

static void route_share_add(Resp *r, const char *body, bool importing) {
    JV *jv = jv_parse(body);
    const char *name = jv ? jv_str(jv, "name") : NULL;
    const char *disk = jv ? jv_str(jv, "disk") : NULL;
    if (!name) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"share name required\"}");
        jv_free(jv);
        return;
    }
    if (!valid_name(name, false)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"invalid share name\"}");
        jv_free(jv);
        return;
    }
    if (!disk) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"disk required\"}");
        jv_free(jv);
        return;
    }
    int di = disk_index(disk);
    if (di < 0) {
        r->status = 404;
        jb_add(&r->body, "{\"error\":\"unknown disk\"}");
        jv_free(jv);
        return;
    }
    if (reserved_share(name)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"reserved share name\"}");
        jv_free(jv);
        return;
    }
    bool duplicate = false;
    for (int i = 0; i < STATE.n_shares; i++)
        if (!strcasecmp(name, STATE.share[i].name)) duplicate = true;
    if (duplicate) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"share already exists\"}");
        jv_free(jv);
        return;
    }
    if (STATE.n_shares == MAX_SHARES) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"share capacity reached\"}");
        jv_free(jv);
        return;
    }
    if (!disk_ready(&STATE.disk[di])) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"disk mount unavailable or mismatched\"}");
        jv_free(jv);
        return;
    }
    const JV *mode = jv_get(jv, "smb_read_only");
    if (mode && mode->type != JV_BOOL) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"smb_read_only must be a boolean\"}");
        jv_free(jv);
        return;
    }
    bool smb_ro = importing || (mode && mode->flag);
    char *owned = strdup(name);
    char *diskcopy = strdup(disk);
    jv_free(jv);
    if (!owned || !diskcopy) {
        free(owned);
        free(diskcopy);
        r->status = 500;
        jb_add(&r->body, "{\"error\":\"out of memory\"}");
        return;
    }
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", STATE.disk[di].mountpoint, owned);

    Job *job = begin_job(r,importing?"share-import":"share-add",owned);
    if (!job) { free(owned); free(diskcopy); return; }
    char step[32] = "mkdir";
    char *out = NULL;
    int code = -1;
    Share *share = &STATE.share[STATE.n_shares];
    *share=(Share){.smb_ro=smb_ro,.imported=importing};
    strcpy(share->name,owned);
    strcpy(share->disk,diskcopy);
    bool created = !importing && mkdir(path, 0755) == 0;
    if (importing) strcpy(step,"verify existing directory");
    bool ok = importing ? share_ready(share) : created;
    if (ok && !importing) {
        strcpy(step, "setfacl");
        ok = apply_share_acl(path, &out);
    }
    if (ok && !importing) {
        strcpy(step, "label");
        free(out);
        ok = label_selinux(path, &out, &code);
    }
    if (ok) {
        snprintf(step, sizeof(step), "%s", "state");
        STATE.n_shares++;
        if (!state_save()) {
            STATE.n_shares--;
            ok = false;
        }
    }
    if (!ok && created) rmdir(path);
    char *output = ok ? exports_apply(false) : step_failure(step, out);
    job_finish(job, output, ok && !output);
    job_reply(r, job);
    free(owned);
    free(diskcopy);
}

static void route_smb_mode(Resp *r, const char *name, const char *body) {
    int idx = valid_name(name, false) ? share_index(name) : -1;
    if (idx < 0) {
        r->status = 404;
        jb_add(&r->body, "{\"error\":\"unknown share\"}");
        return;
    }
    JV *j = jv_parse(body);
    const JV *ro = j ? jv_get(j, "read_only") : NULL;
    if (!ro || ro->type != JV_BOOL) {
        jv_free(j);
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"read_only must be a boolean\"}");
        return;
    }
    Share *share = &STATE.share[idx];
    bool old = share->smb_ro;
    Job *job = begin_job(r,"smb-mode",name);
    if (!job) { jv_free(j); return; }
    share->smb_ro = ro->flag;
    jv_free(j);
    bool saved = state_save();
    if (!saved) share->smb_ro = old;
    char *error = saved ? exports_apply(false) : strdup("could not save share settings");
    job_finish(job, error, saved && !error);
    job_reply(r, job);
}

static void route_share_remove(Resp *r, const char *name) {
    if (!valid_name(name, false)) {
        r->status = 400;
        jb_add(&r->body, "{\"error\":\"invalid share name\"}");
        return;
    }
    int idx = share_index(name);
    if (idx < 0) {
        r->status = 404;
        jb_add(&r->body, "{\"error\":\"unknown share\"}");
        return;
    }
    Share saved = STATE.share[idx];
    int di = disk_index(saved.disk);
    if (di < 0 || !disk_ready(&STATE.disk[di])) {
        r->status = 409;
        jb_add(&r->body, "{\"error\":\"disk mount unavailable or mismatched\"}");
        return;
    }
    char path[600] = "";
    if (di >= 0) snprintf(path, sizeof(path), "%s/%s", STATE.disk[di].mountpoint, saved.name);
    Job *job = begin_job(r,"share-del",name);
    if (!job) return;
    char step[32] = "rmdir";
    char *out = NULL;
    bool ok = true;
    if (!saved.imported && path[0] && rmdir(path) != 0 && errno != ENOENT) ok = false;
    if (ok) {
        snprintf(step, sizeof(step), "%s", "state");
        for (int i = idx; i < STATE.n_shares - 1; i++) STATE.share[i] = STATE.share[i + 1];
        STATE.n_shares--;
        if (!state_save()) {
            for (int i = STATE.n_shares; i > idx; i--) STATE.share[i] = STATE.share[i - 1];
            STATE.share[idx] = saved;
            STATE.n_shares++;
            ok = false;
        }
    }
    char *output = ok ? exports_apply(false) : step_failure(step, out);
    job_finish(job, output, ok && !output);
    job_reply(r, job);
}

/* ------------------------------------------------------------------ */
/* onboarding — the first-boot sequence, derived from state            */
/* ------------------------------------------------------------------ */

/* No writes here: onboarding is a view of the same state the users, disks
 * and shares routes mutate. The portal and the CLI script the steps in
 * this order; each step is done when its state exists. */
static void route_onboarding(Resp *r) {
    bool user_done = false, disk_done = false, share_done = false;
    for (int i = 0; i < STATE.n_users && !user_done; i++)
        user_done = passwd_lookup(STATE.user[i]).found;
    for (int i = 0; i < STATE.n_disks && !disk_done; i++)
        disk_done = disk_ready(&STATE.disk[i]);
    for (int i = 0; i < STATE.n_shares && !share_done; i++)
        share_done = share_ready(&STATE.share[i]);
    if (publishing() && !publication_ok) share_done = false;
    jb_add(&r->body, "{\"complete\":%s,\"next\":",
           (user_done && disk_done && share_done) ? "true" : "false");
    if (!user_done) jb_str(&r->body, "user");
    else if (!disk_done) jb_str(&r->body, "disk");
    else if (!share_done) jb_str(&r->body, "share");
    else jb_add(&r->body, "null");
    jb_add(&r->body, ",\"publication\":\"%s\",\"steps\":[",
           !publishing() ? "disabled" : publication_ok && (!STATE.n_shares || share_done) ? "ready" : "error");
    jb_add(&r->body, "{\"name\":\"user\",\"done\":%s,\"detail\":",
           user_done ? "true" : "false");
    jb_str(&r->body, user_done ? "a managed user exists" : "create the first user");
    jb_add(&r->body, "},{\"name\":\"disk\",\"done\":%s,\"detail\":",
           disk_done ? "true" : "false");
    jb_str(&r->body, disk_done ? "a data disk is mounted" : "create a data disk");
    jb_add(&r->body, "},{\"name\":\"share\",\"done\":%s,\"detail\":",
           share_done ? "true" : "false");
    jb_str(&r->body, share_done ? (publishing() ? "share configuration applied" : "local share directory ready") : "create or repair a share");
    jb_add(&r->body, "}]}");
}

/* ------------------------------------------------------------------ */
/* server loop                                                         */
/* ------------------------------------------------------------------ */

static int LISTEN_FD = -1;
static bool STOPPED = false;
static char *WEB_HTML = NULL;
/* Directory of the served HTML: the asset routes resolve /portal/ paths under it. */
static char WEB_ROOT[512] = "";

static char *web_load(void) {
    const char *cands[] = {hemlin_setting("HEMLIN_WEB"), "web/portal/index.html",
                           "web/index.html", "/usr/share/hemlin/web/portal/index.html",
                           "/usr/share/hemlin/web/index.html"};
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
        if (!cands[i]) continue;
        FILE *f = fopen(cands[i], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n <= 0 || n > (4 << 20)) { fclose(f); continue; }
        char *buf = malloc((size_t)n + 1);
        if (!buf) { fclose(f); continue; }
        size_t rd = fread(buf, 1, (size_t)n, f);
        buf[rd] = 0;
        fclose(f);
        /* dirname(cand): the asset routes resolve /portal/ paths under it */
        snprintf(WEB_ROOT, sizeof(WEB_ROOT), "%s", cands[i]);
        char *slash = strrchr(WEB_ROOT, '/');
        if (slash) *slash = '\0'; else WEB_ROOT[0] = '\0';
        return buf;
    }
    return NULL;
}

static const char *ctype_of(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".js")) return "text/javascript; charset=utf-8";
    if (!strcmp(dot, ".css")) return "text/css; charset=utf-8";
    if (!strcmp(dot, ".wasm")) return "application/wasm";
    if (!strcmp(dot, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

/* GET /portal/<rel> — the blood-web build under the served HTML's
 * directory. The site emits hashed asset names, so nothing is listed
 * here; a traversal or a miss is a plain 404. */
static void web_serve_asset(Resp *r, const char *rel) {
    for (const char *p = rel; *p; p++) {
        if (p[0] == '.' && p[1] == '.') {
            r->status = 404;
            jb_add(&r->body, "{\"error\":\"not found\"}");
            return;
        }
    }
    const char *pages[] = {"inventory", "disks", "shares", "users", "jobs", "manage", "login"};
    char index[64];
    int allowed = !strcmp(rel, "index.html");
    for (size_t i = 0; i < sizeof pages / sizeof pages[0]; i++) {
        snprintf(index, sizeof index, "%s/index.html", pages[i]);
        size_t n = strlen(pages[i]);
        if (!strcmp(rel, index) || (!strncmp(rel, pages[i], n) &&
            (!rel[n] || !strcmp(rel + n, "/")))) {
            rel = index;
            allowed = 1;
            break;
        }
    }
    if (!strncmp(rel, "assets/", 7) && rel[7] && rel[7] != '.' &&
        !strchr(rel + 7, '/')) allowed = 1;
    /* Every allowed relative path has at most one directory component.
     * Hold that directory open while resolving its final filename. */
    int dir=allowed && WEB_ROOT[0]?open(WEB_ROOT,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC):-1;
    const char *slash=strchr(rel,'/');
    if (dir>=0 && slash) {
        char sub[32];
        size_t n=(size_t)(slash-rel);
        int child=-1;
        if (n<sizeof sub) {
            memcpy(sub,rel,n);
            sub[n]=0;
            child=openat(dir,sub,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        }
        close(dir);
        dir=child;
        rel=slash+1;
    }
    int fd=dir>=0?openat(dir,rel,O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC):-1;
    if (dir>=0) close(dir);
    struct stat st;
    FILE *f = fd>=0 && !fstat(fd,&st) && S_ISREG(st.st_mode) ? fdopen(fd,"rb") : NULL;
    if (!f) {
        if (fd>=0) close(fd);
        r->status = 404;
        jb_add(&r->body, "{\"error\":\"not found\"}");
        return;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > (4 << 20)) { fclose(f); r->status = 404; jb_add(&r->body, "{\"error\":\"not found\"}"); return; }
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); r->status=503; return; }
    size_t rd = fread(buf, 1, (size_t)n, f);
    buf[rd] = 0;
    fclose(f);
    r->ctype = ctype_of(rel);
    jb_ensure(&r->body, (size_t)rd + 1);
    memcpy(r->body.buf, buf, (size_t)rd + 1);
    r->body.len = (size_t)rd;
    free(buf);
}

static bool portal_readonly(void) {
    const char *role = hemlin_env("HEMLIN_ROLE", "");
    if (!strcmp(hemlin_env("HEMLIN_READONLY",""),"1")) return true;
    return *role && strcmp(role, "nas-full") && strcmp(role, "runtime");
}

/* Management extensions run with nasd's existing privileges. Never use a
 * shell, accept raw argv, or pass credentials via argv, logs or job output. */
static bool admin_token(const char *req) {
    const char *path = hemlin_env("HEMLIN_ADMIN_TOKEN_FILE", "");
    if (*path != '/' || portal_readonly() || strcmp(hemlin_env("HEMLIN_ROLE", ""), "nas-full"))
        return false;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    struct stat st;
    char secret[130];
    ssize_t n = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && !(st.st_mode & 0077) &&
        (st.st_uid == geteuid() || st.st_uid == 0) ? read(fd, secret, sizeof(secret)) : -1;
    close(fd);
    if (n > 0 && secret[n-1] == '\n') n--;
    if (n < 32 || n > 128) return false;
    for (ssize_t i=0; i<n; i++)
        if ((unsigned char)secret[i] < 33 || (unsigned char)secret[i] > 126) return false;
    if (!req) return true;
    const char *key = "Authorization: Bearer ";
    const char *p = strstr(req, "\r\n");
    while (p && p[2] && strncmp(p+2, "\r\n", 2)) {
        p += 2;
        const char *end = strstr(p, "\r\n");
        if (!end) break;
        if ((size_t)(end-p) == strlen(key)+(size_t)n && !strncasecmp(p, key, strlen(key))) {
            unsigned diff = 0;
            for (ssize_t i=0; i<n; i++) diff |= (unsigned char)(secret[i] ^ p[strlen(key)+i]);
            return diff == 0;
        }
        p = end;
    }
    return false;
}

static void nas_error(Resp *r, int status, const char *error) {
    r->status = status;
    jb_add(&r->body, "{\"error\":");
    jb_str(&r->body, error);
    jb_add(&r->body, "}");
}

/* Named sessions replace bearer authorization when configured. nasd
 * processes one request at a time. Only the HTTP process reads credentials. */
typedef struct {
    char name[33], secret[129];
    unsigned char key[20];
    bool admin;
    long long used;
} Operator;
typedef struct {
    char token[65];
    int account;
    long long expires;
} Session;
static Operator operators[16];
static Session sessions[32], *current;
static int noperators;
static const char *operator_file(void) { return getenv("HEMLIN_OPERATORS_FILE"); }
static bool seeded_login(void) {
#if defined(HEMLIN_ISO) || defined(HEMLIN_INSTALLER_TEST)
    return operator_file() && !strcmp(operator_file(),"/run/hemlin-admin");
#else
    return false;
#endif
}

static bool load_seed_admin(FILE *f) {
    char line[192];
    if (!fgets(line,sizeof line,f) || !strchr(line,'\n') || fgetc(f)!=EOF || ferror(f)) return false;
    line[strcspn(line,"\n")]=0;
    char *hash=line,*name=strsep(&hash,":");
    if (!valid_name(name,false) || !hash || strncmp(hash,"$y$",3) ||
        strlen(hash)<32 || strlen(hash)>=sizeof operators[0].secret ||
        strspn(hash,"$./0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")!=strlen(hash)) return false;
    operators[0]=(Operator){.admin=true};
    strcpy(operators[0].name,name);
    strcpy(operators[0].secret,hash);
    noperators=1;
    return true;
}
static bool administrator(const char *req) {
    if (!operator_file()) return admin_token(req);
    return current && operators[current->account].admin &&
        !strcmp(hemlin_env("HEMLIN_ROLE",""),"nas-full");
}

static bool decode_key(const char *base32,unsigned char key[20]) {
    const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    if (!base32 || strlen(base32)!=32) return false;
    unsigned bits=0,n=0;
    for (int i=0;i<32;i++) {
        const char *p=strchr(alphabet,base32[i]);
        if (!p) return false;
        bits=(bits<<5)|(unsigned)(p-alphabet);
        n+=5;
        if (n>=8) { n-=8; *key++=(unsigned char)(bits>>n); }
    }
    return true;
}

/* RFC 6238 with the platform crypto provider. No seed in argv or env. */
static bool totp(const unsigned char key[20],long long step,char code[7]) {
    unsigned char counter[8],digest[20];
    for (int i=7;i>=0;i--) { counter[i]=(unsigned char)step; step>>=8; }
#ifdef __APPLE__
    CCHmac(kCCHmacAlgSHA1,key,20,counter,8,digest);
#elif defined(__linux__)
    void *lib=dlopen("libcrypto.so.3",RTLD_NOW|RTLD_LOCAL);
    if (!lib) return false;
    const void *(*sha1)(void)=dlsym(lib,"EVP_sha1");
    unsigned char *(*hmac)(const void *,const void *,int,const unsigned char *,
                           size_t,unsigned char *,unsigned *)=dlsym(lib,"HMAC");
    unsigned len=0;
    bool ok=sha1 && hmac && hmac(sha1(),key,20,counter,8,digest,&len) && len==20;
    dlclose(lib);
    if (!ok) return false;
#else
    return false;
#endif
    unsigned char *p=digest+(digest[19]&15);
    unsigned value=((unsigned)(p[0]&127)<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
    snprintf(code,7,"%06u",value%1000000);
    return true;
}

static bool load_operators(void) {
    const char *file=operator_file();
    if (!file) return true;
    if (*file!='/' || strcmp(hemlin_env("HEMLIN_ROLE",""),"nas-full")) return false;
    int fd=open(file,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return false;
    struct stat st;
    FILE *f=!fstat(fd,&st) && S_ISREG(st.st_mode) && !(st.st_mode&0077) &&
        (st.st_uid==0 || st.st_uid==geteuid()) ? fdopen(fd,"r") : NULL;
    if (!f) { close(fd); return false; }
    bool admin=false,ok=true;
    char line[256];
    noperators=0;
    memset(sessions,0,sizeof sessions);
    if (seeded_login()) {
        bool loaded=load_seed_admin(f);
        fclose(f);
        return loaded;
    }
    while (fgets(line,sizeof line,f)) {
        if (!strchr(line,'\n') || noperators==16) { ok=false; break; }
        line[strcspn(line,"\r\n")]=0;
        char *rest=line,*name=strsep(&rest,":"),*role=strsep(&rest,":"),
             *secret=strsep(&rest,":");
        Operator *op=&operators[noperators];
        *op=(Operator){0};
        if (!valid_name(name,false) || !role || (strcmp(role,"admin") && strcmp(role,"viewer")) ||
            !secret || strlen(secret)<32 || strlen(secret)>128 ||
            strspn(secret,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=strlen(secret) ||
            !decode_key(rest,op->key)) { ok=false; break; }
        for (int i=0;i<noperators;i++)
            if (!strcmp(name,operators[i].name) || !strcmp(secret,operators[i].secret) ||
                !memcmp(op->key,operators[i].key,20)) ok=false;
        strcpy(op->name,name);
        strcpy(op->secret,secret);
        op->admin=!strcmp(role,"admin");
        admin|=op->admin;
        noperators++;
    }
    ok=ok && admin && feof(f) && !ferror(f);
    fclose(f);
    char probe[7];
    if (!ok || !totp(operators[0].key,1,probe)) return false;
    bool missing;
    JV *seen=checkpoint_read("mfa.json",&missing);
    ok=missing || (seen && seen->type==JV_OBJ);
    for (int i=0;ok && i<noperators;i++) {
        const JV *v=jv_get(seen,operators[i].name);
        if (!v) continue;
        if (v->type!=JV_NUM || !(v->num>=0 && v->num<1e12)) ok=false;
        else operators[i].used=(long long)v->num;
    }
    jv_free(seen);
    return ok;
}

static bool same_secret(const char *a,const char *b,size_t n) {
    volatile unsigned diff=0;
    for (size_t i=0;i<n;i++) diff|=(unsigned char)(a[i]^b[i]);
    return !diff;
}

/* Browsers must use the public authority of the TLS proxy or a loopback
 * forward. Never infer transport security from X-Forwarded-* headers. */
static bool trusted_origin(const char *host,const char *origin) {
    if (!*host || strspn(host,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:[]")!=strlen(host))
        return false;
    const char *port=*host=='[' ? strchr(host,']') : strchr(host,':');
    if (*host=='[') {
        if (!port) return false;
        port++;
    }
    size_t n=port?(size_t)(port-host):strlen(host);
    if (!n || (port && *port && (*port!=':' || !port[1] || strlen(port+1)>5 ||
        strspn(port+1,"0123456789")!=strlen(port+1) || !atoi(port+1) || atoi(port+1)>65535))) return false;
    if (!strncasecmp(origin,"https://",8)) return !strcasecmp(origin+8,host);
    bool local=(n==9 && (!strncasecmp(host,"localhost",n) || !strncmp(host,"127.0.0.1",n))) ||
        (n==5 && !strncmp(host,"[::1]",n));
    return local && (!*origin || (!strncasecmp(origin,"http://",7) && !strcasecmp(origin+7,host)));
}

static bool session_headers(const char *req) {
    bool csrf=false;
    char host[272]="",origin[280]="";
    const char *line=strstr(req,"\r\n");
    while (line && line[2] && strncmp(line+2,"\r\n",2)) {
        line+=2;
        const char *end=strstr(line,"\r\n");
        if (!end) break;
        if (!strncasecmp(line,"Host:",5) || !strncasecmp(line,"Origin:",7)) {
            bool is_host=tolower((unsigned char)*line)=='h';
            char *value=is_host?host:origin;
            const char *start=line+(is_host?5:7);
            while (start<end && (*start==' ' || *start=='\t')) start++;
            size_t size=(size_t)(end-start);
            if (*value || !size || size>=(is_host?sizeof host:sizeof origin)) {
                current=NULL;
                return false;
            }
            memcpy(value,start,size);
        }
        if (end-line==11 && !strncasecmp(line,"X-Hemlin: 1",11)) csrf=true;
        if (!strncasecmp(line,"Cookie:",7)) {
            const char *p=line+7;
            while (p<end) {
                while (p<end && (*p==' ' || *p==';')) p++;
                const char *stop=memchr(p,';',(size_t)(end-p));
                if (!stop) stop=end;
                static const char key[]="__Host-hemlin=";
                if (stop-p==sizeof key-1+64 && !strncmp(p,key,sizeof key-1)) {
                    for (size_t i=0;i<32;i++)
                        if (sessions[i].expires>now_ms() &&
                            same_secret(sessions[i].token,p+sizeof key-1,64)) current=&sessions[i];
                }
                p=stop;
            }
        }
        line=end;
    }
    viewer=current && !operators[current->account].admin;
    return csrf && trusted_origin(host,origin);
}

static void session_status(Resp *r) {
    jb_add(&r->body,"{\"required\":%s",operator_file()?"true":"false");
    if (seeded_login()) jb_add(&r->body,",\"password\":true");
    if (current) {
        Operator *op=&operators[current->account];
        jb_add(&r->body,",\"name\":\"%s\",\"role\":\"%s\"",op->name,op->admin?"admin":"viewer");
    }
    jb_add(&r->body,"}");
}

static void session_login(Resp *r,const char *body) {
    static long long window;
    static unsigned attempts;
    long long now=now_ms(),step=(long long)time(NULL)/30;
    if (now-window>=60000) { attempts=0; window=now; }
    if (++attempts>10) { nas_error(r,429,"Too many attempts. Wait a minute."); return; }
    JV *j=jv_parse(body);
    const char *name=jv_str(j,"name"), *secret=jv_str(j,"secret"), *code=jv_str(j,"code");
    int account=-1;
    for (int i=0;name && secret && i<noperators;i++) {
        Operator *op=&operators[i];
        char expected[7];
#if defined(HEMLIN_ISO) || defined(HEMLIN_INSTALLER_TEST)
        if (seeded_login()) {
            if (!strcmp(op->name,name) && strlen(secret)<=128) {
                const char *hash=crypt(secret,op->secret);
                if (hash && strlen(hash)==strlen(op->secret) && same_secret(hash,op->secret,strlen(hash))) account=i;
            }
            continue;
        }
#endif
        if (code && !strcmp(op->name,name) && strlen(secret)==strlen(op->secret) &&
            same_secret(secret,op->secret,strlen(secret)) && strlen(code)==6 &&
            step>op->used && totp(op->key,step,expected) && same_secret(code,expected,6)) account=i;
    }
    jv_free(j);
    if (account<0) {
        nas_error(r,401,seeded_login()?"Sign-in failed. Check account and password.":
                  "Sign-in failed. Check credentials and use a new code.");
        return;
    }
    unsigned char random[32];
    int fd=open("/dev/urandom",O_RDONLY|O_CLOEXEC);
    bool ok=fd>=0 && read(fd,random,sizeof random)==sizeof random;
    if (fd>=0) close(fd);
    operators[account].used=step;
    JBuf seen={0};
    jb_add(&seen,"{");
    for (int i=0;i<noperators;i++) jb_add(&seen,"%s\"%s\":%lld",i?",":"",operators[i].name,operators[i].used);
    jb_add(&seen,"}");
    ok=ok && checkpoint("mfa.json",&seen) && !journal_failed;
    free(seen.buf);
    if (!ok) { nas_error(r,503,"Session storage unavailable"); return; }
    attempts=0;
    if (current) *current=(Session){0};
    current=&sessions[0];
    for (size_t i=1;i<32;i++) if (sessions[i].expires<current->expires) current=&sessions[i];
    current->account=account;
    current->expires=now+3600000;
    for (int i=0;i<32;i++) snprintf(current->token+i*2,3,"%02x",random[i]);
    snprintf(r->cookie,sizeof r->cookie,"Set-Cookie: __Host-hemlin=%s; Path=/; Max-Age=3600; Secure; HttpOnly; SameSite=Strict\r\n",current->token);
    session_status(r);
}

static bool safe_id(const char *s) {
    return *s && strlen(s) <= 80 && isalnum((unsigned char)*s) &&
        strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") == strlen(s);
}

static int broker_fd = -1;

static bool nas_user(const char *name) {
    if (local_setup() || !valid_name(name, false)) return false;
    if (broker_worker) return true; /* broker_policy has checked name and UID */
    for (int i=0; i<STATE.n_users; i++) {
        if (strcmp(STATE.user[i], name)) continue;
        PasswdFact f = passwd_lookup(name);
        return f.found && f.uid >= 1000 && f.uid != 65534;
    }
    return false;
}

static void nas_capabilities(Resp *r) {
    const char *tools[] = {"smartctl","lsblk","findmnt","zpool","zfs","ip","nmcli","systemctl",
        "udisksctl","groupadd","gpasswd","smbpasswd","getent","smbd","usermod",
        "timedatectl","hostnamectl","journalctl","upsc","syncoid","certbot","systemd-inhibit",
        "wipefs","sfdisk","e2fsck","rsync","testparm","smbstatus","zfs-auto-snapshot","getfacl","setfacl"};
    jb_add(&r->body, "{\"admin\":%s,\"accounts\":%s,\"tools\":{",
           administrator(NULL) ? "true":"false", local_setup() ? "false":"true");
    for (size_t i=0; i<sizeof tools / sizeof tools[0]; i++)
        jb_add(&r->body, "%s\"%s\":%s", i ? "," : "", tools[i], portal_tool(tools[i]) ? "true":"false");
    jb_add(&r->body, "},\"worker\":\"%s\",\"actions\":",
           broker_fd>=0 ? "connected" : broker_fd==-2 ? "disconnected" : "local");
    jb_str(&r->body,broker_fd>=0 ? hemlin_env("HEMLIN_BROKER_ACTIONS","") : "");
    jb_add(&r->body, ",\"pool\":");
    jb_str(&r->body, hemlin_env("HEMLIN_ZFS_POOL",""));
    jb_add(&r->body,",\"recovery\":");
    jb_str(&r->body,hemlin_env("HEMLIN_RECOVERY_DATASET",""));
    jb_add(&r->body,",\"browse\":%s",*hemlin_env("HEMLIN_RECOVERY_MOUNT","")?"true":"false");
    jb_add(&r->body, ",\"volume\":");
    jb_str(&r->body, hemlin_env("HEMLIN_VOLUME_UUID",""));
    jb_add(&r->body, ",\"connection\":");
    jb_str(&r->body, hemlin_env("HEMLIN_CONNECTION_UUID",""));
    jb_add(&r->body,",\"disk\":");
    jb_str(&r->body,hemlin_env("HEMLIN_DISK_ID",""));
    jb_add(&r->body,",\"replica\":");
    jb_str(&r->body,hemlin_env("HEMLIN_REPLICA_DATASET",""));
    jb_add(&r->body,",\"replica_source\":");
    jb_str(&r->body,hemlin_env("HEMLIN_REPLICA_SOURCE",""));
    jb_add(&r->body,",\"mount_unit\":");
    jb_str(&r->body,hemlin_env("HEMLIN_MOUNT_UNIT",""));
    jb_add(&r->body, "}");
}

/* Only issue SMART reads for whole disks from a fresh inventory. Standby
 * disks stay asleep. smartctl exit bits 3-7 carry health information. */
static void nas_smart(Resp *r, const char *name) {
    if (!safe_id(name) || !portal_tool("smartctl")) {
        nas_error(r, 404, "SMART unavailable"); return;
    }
    int n=0;
    const char *err=NULL;
    Device *devs=inventory_scan(&n,&err);
    bool found=false;
    for (int i=0; devs && i<n; i++) {
        if (!strcmp(devs[i].type,"disk") && !strcmp(devs[i].name,name)) found=true;
        device_free(&devs[i]);
    }
    free(devs);
    if (!found || err) { nas_error(r,404,"Whole disk not found"); return; }
    char device[96];
    snprintf(device,sizeof device,"/dev/%s",name);
    char *args[]={"smartctl","-n","standby","-j","-H","-A","-l","selftest",device,NULL};
    int code=-1;
    char *raw=capture_with_timeout(args,&code,12);
    JV *j=raw && code>=0 && !(code&3) ? jv_parse(raw) : NULL;
    const JV *health=jv_get(jv_get(j,"smart_status"),"passed");
    const JV *temp=jv_get(jv_get(j,"temperature"),"current");
    jb_add(&r->body,"{\"health\":\"%s\",\"temperature\":",
        !health || health->type!=JV_BOOL ? "unavailable" : health->flag ? "passed":"failed");
    if (temp && temp->type==JV_NUM && temp->num>=-50 && temp->num<=200)
        jb_add(&r->body,"%.0f",temp->num);
    else jb_add(&r->body,"null");
    if (j) {
        jb_add(&r->body,",\"detail\":");
        jb_str(&r->body,raw);
    }
    jb_add(&r->body,"}");
    jv_free(j);
    free(raw);
}

static int folder_fd(const char *name) {
    int i=valid_name(name,false) ? share_index(name) : -1;
    return i<0 ? -1 : share_open(&STATE.share[i]);
}

/* The adapter inherits a duplicate of the checked inode, never a pathname
 * supplied by a client or a directory entry that could have been replaced. */
static char *acl_tool(int fd,const char *mode,char *entry) {
    int copy=fcntl(fd,F_DUPFD,3);
    if (copy<0) return NULL;
    char path[64];
    snprintf(path,sizeof path,"/dev/fd/%d",copy);
    char *get[]={"getfacl","-p","--",path,NULL};
    char *set[]={"setfacl",(char *)mode,entry,"--",path,NULL};
    int code=-1;
    char *out=capture_with_timeout(mode ? set : get,&code,5);
    close(copy);
    if (code) { free(out); return NULL; }
    return out;
}

static bool nas_dataset(const char *,const char *);
static bool recovery_dataset(const char *name) {
    const char *pool=hemlin_env("HEMLIN_ZFS_POOL","");
    return nas_dataset(name,pool) && strcmp(name,pool) &&
        !strcmp(name,hemlin_env("HEMLIN_RECOVERY_DATASET",""));
}

/* Directory metadata only. The configured ZFS mount supplies .zfs, never
 * a client path. The snapshot itself is a mount boundary; descendants
 * must stay inside it. */
static void browse_snapshot(Resp *r,char *path) {
    const char *mount=hemlin_env("HEMLIN_RECOVERY_MOUNT","");
    const char *dataset=hemlin_env("HEMLIN_RECOVERY_DATASET","");
    char *name=strsep(&path,"/");
    if (!safe_id(name) || !recovery_dataset(dataset) || *mount!='/' ||
        !mount_matches(mount,dataset)) { nas_error(r,409,"Recovery mount unavailable"); return; }
    int flags=O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC;
    int fd=open(mount,flags);
    const char *components[]={".zfs","snapshot",name};
    for (int i=0;fd>=0 && i<3;i++) {
        int next=openat(fd,components[i],flags);
        close(fd);
        fd=next;
    }
    while (fd>=0 && path) {
        char *part=strsep(&path,"/");
        int next=safe_id(part) ? open_child(fd,part,true) : -1;
        close(fd);
        fd=next;
    }
    DIR *dir=fd>=0 ? fdopendir(fd) : NULL;
    if (!dir) {
        if (fd>=0) close(fd);
        nas_error(r,404,"Snapshot directory unavailable");
        return;
    }
    jb_add(&r->body,"{\"entries\":[");
    int count=0;
    bool more=false;
    for (;;) {
        errno=0;
        struct dirent *ent=readdir(dir);
        if (!ent) { more=errno!=0; break; }
        const char *item=ent->d_name;
        if (!strcmp(item,".") || !strcmp(item,"..")) continue;
        struct stat st;
        if (count>=256 || fstatat(fd,item,&st,AT_SYMLINK_NOFOLLOW)) { more=true; break; }
        jb_add(&r->body,"%s{\"name\":",count++?",":"");
        jb_str(&r->body,item);
        jb_add(&r->body,",\"directory\":%s,\"size\":%lld}",S_ISDIR(st.st_mode) && safe_id(item) ?
               "true":"false",(long long)st.st_size);
    }
    closedir(dir);
    jb_add(&r->body,"],\"partial\":%s}",more?"true":"false");
}

static void nas_report(Resp *r, const char *report) {
    static const struct { const char *key; char *argv[10]; } reports[] = {
        {"storage", {"lsblk","-J","-b","-o","NAME,TYPE,SIZE,FSTYPE,LABEL,UUID,MOUNTPOINT,RO,WWN,SERIAL,MODEL,PARTUUID,TRAN"}},
        {"imports", {"zpool","import"}},
        {"timers", {"systemctl","list-timers","--no-pager","--all","--no-legend","hemlin-*"}},
        {"clients", {"smbstatus","--shares"}},
        {"clock", {"timedatectl","status"}},
        {"power", {"systemd-inhibit","--list","--no-pager"}},
        {"ups", {"upsc","ups@localhost"}},
        {"arc", {"cat","/proc/spl/kstat/zfs/arcstats"}},
        {"io", {"cat","/proc/diskstats"}},
        {"traffic", {"cat","/proc/net/dev"}},
        {"filesystems", {"findmnt","-J","--list","-o","TARGET,SOURCE,FSTYPE,SIZE,AVAIL,USE%","--real"}},
        {"pools", {"zpool","list","-H","-p","-o","name,size,alloc,free,health"}},
        {"datasets", {"zfs","list","-H","-p","-o","name,used,avail,mountpoint"}},
        {"snapshots", {"zfs","list","-H","-p","-t","snapshot","-o","name,used,creation,guid,userrefs,clones"}},
        {"retention", {"zfs","list","-H","-o","name,hemlin:keep,mounted"}},
        {"scrubs", {"zpool","status"}},
        {"network", {"ip","-j","address","show"}},
        {"routes", {"ip","-j","route","show"}},
        {"services", {"systemctl","show","--property=Id,LoadState,ActiveState,SubState,CPUUsageNSec,MemoryCurrent,TasksCurrent","smbd.service","nfs-server.service","smartd.service"}},
        {"connections", {"nmcli","-t","-f","UUID,TYPE,DEVICE","connection","show"}},
    };
    if (!strcmp(report,"capabilities")) { nas_capabilities(r); return; }
    if (!strcmp(report,"history")) { history_json(&r->body); return; }
    if (!strncmp(report,"acl/",4)) {
        int fd=folder_fd(report+4);
        char *out=fd<0 ? NULL : acl_tool(fd,NULL,NULL);
        if (fd>=0) close(fd);
        if (!out) nas_error(r,503,"Folder or ACL unavailable");
        else {
            jb_add(&r->body,"{\"output\":");
            jb_str(&r->body,out);
            jb_add(&r->body,"}");
            free(out);
        }
        return;
    }
    if (!strcmp(report,"signatures") || !strcmp(report,"partitions")) {
        const char *disk=hemlin_env("HEMLIN_DISK_ID","");
        if (!safe_id(disk)) { nas_error(r,404,"No approved disk ID"); return; }
        char device[128];
        snprintf(device,sizeof device,"/dev/disk/by-id/%s",disk);
        char *sigs[]={"wipefs","--no-act",device,NULL};
        char *parts[]={"sfdisk","--json",device,NULL};
        int code=-1;
        char *out=capture_with_timeout(!strcmp(report,"signatures") ? sigs:parts,&code,8);
        if (!out || code) nas_error(r,503,"Disk metadata unavailable");
        else { jb_add(&r->body,"{\"output\":"); jb_str(&r->body,out); jb_add(&r->body,"}"); }
        free(out);
        return;
    }
    if (!strncmp(report,"smart/",6)) { nas_smart(r,report+6); return; }
    if (!strcmp(report,"groups")) {
        FILE *f=fopen(hemlin_env("HEMLIN_GROUP_FILE","/etc/group"),"r");
        if (!f) { nas_error(r,503,"Group database unavailable"); return; }
        char line[4096];
        bool first=true;
        jb_add(&r->body,"{\"groups\":[");
        while (fgets(line,sizeof line,f)) {
            if (strncmp(line,"nas_",4) || !strchr(line,'\n')) continue;
            char *sep=strchr(line,':'), *members=strrchr(line,':');
            if (!sep || members==sep) continue;
            *sep=0;
            if (!valid_name(line,false)) continue;
            jb_add(&r->body,"%s{\"name\":",first?"":",");
            first=false;
            jb_str(&r->body,line);
            jb_add(&r->body,",\"members\":");
            jb_str(&r->body,trim(members+1));
            jb_add(&r->body,"}");
        }
        fclose(f);
        jb_add(&r->body,"]}");
        return;
    }
    for (size_t i=0; i<sizeof reports/sizeof reports[0]; i++) {
        if (strcmp(report,reports[i].key)) continue;
        if (!portal_tool(reports[i].argv[0])) break;
        int code=-1;
        char *out=capture_with_timeout((char **)reports[i].argv,&code,8);
        if (!out || code) nas_error(r,503,"Host could not read this report");
        else {
            jb_add(&r->body,"{\"output\":");
            jb_str(&r->body,out);
            jb_add(&r->body,"}");
        }
        free(out);
        return;
    }
    nas_error(r,404,"Report unavailable on this host");
}

static bool smb_password(const char *user, const char *password) {
    int p[2];
    if (pipe(p)) return false;
    /* The bounded input fits a pipe even before the reader starts. */
    bool ok = dprintf(p[1],"%s\n%s\n",password,password) == (int)(2*strlen(password)+2);
    close(p[1]);
    pid_t pid = ok ? fork() : -1;
    if (!pid) {
        alarm(12);
        int sink=open("/dev/null",O_WRONLY);
        if (dup2(p[0],0)<0 || dup2(sink,1)<0 || dup2(sink,2)<0) _exit(126);
        close(p[0]);
        close(sink);
        execlp("smbpasswd","smbpasswd","-s","-a",user,(char *)NULL);
        _exit(127);
    }
    close(p[0]);
    if (pid<0) return false;
    int status;
    pid_t waited;
    do { waited=waitpid(pid,&status,0); } while (waited<0 && errno==EINTR);
    return waited==pid && WIFEXITED(status) && !WEXITSTATUS(status);
}

static bool nas_group(const char *s) {
    return !strncmp(s,"nas_",4) && s[4] && valid_name(s,false);
}

static bool nas_dataset(const char *s, const char *pool) {
    if (!safe_id(pool) || strncmp(s,pool,strlen(pool)) || strlen(s)>160) return false;
    const char *p=s+strlen(pool);
    while (*p) {
        if (*p++!='/' || !isalnum((unsigned char)*p)) return false;
        p+=strspn(p,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-");
    }
    return true;
}

static bool zfs_snapshot_id(char *s, const char *pool) {
    char *sep=strchr(s,'@');
    if (!sep || !safe_id(sep+1)) return false;
    *sep=0;
    bool ok=nas_dataset(s,pool);
    *sep='@';
    return ok;
}

static bool approved_mount(const char *unit) {
    size_t n=strlen(unit);
    if (n<=6) return false;
    size_t stem=n-6;
    bool valid=stem>0 && isalnum((unsigned char)unit[0]);
    for (size_t i=1; valid && i<n; i++)
        valid=isalnum((unsigned char)unit[i]) || unit[i]=='_' || unit[i]=='-' || unit[i]=='.';
    return valid && !strcmp(unit+stem,".mount") &&
        !strcmp(hemlin_env("HEMLIN_MOUNT_UNIT",""),unit);
}

static bool policy_has(const char *,const char *);

static bool decimal_id(const char *s) {
    return *s && strlen(s)<=20 && strspn(s,"0123456789")==strlen(s);
}

static bool zfs_property(char *dataset,char *property,const char *expected) {
    char *args[]={"zfs","get","-Hp","-o","value",property,dataset,NULL};
    int code=-1;
    char *raw=capture_with_timeout(args,&code,8);
    bool ok=raw && !code && !strcmp(trim(raw),expected);
    free(raw);
    return ok;
}

static bool keep_count(const char *n) {
    return decimal_id(n) && strlen(n)<=3 && *n!='0' && atoi(n)>=2 && atoi(n)<=365;
}

/* One explicitly requested rotation. Only remove older exact-dataset
 * snapshots in our reserved namespace bearing a local management tag.
 * No deferred deletion, recursion, forced unmount or hold release. */
static bool rotate_snapshots(char *dataset,char *keep) {
    if (!zfs_property(dataset,"hemlin:keep",keep)) return false;
    char prefix[192],created[224];
    snprintf(prefix,sizeof prefix,"%s@hemlin-",dataset);
    snprintf(created,sizeof created,"%s%lld",prefix,(long long)time(NULL));
    char *create[]={"zfs","snapshot","-o","hemlin:managed=yes",created,NULL};
    int code=-1;
    char *out=capture_with_timeout(create,&code,12);
    bool ok=out && !code;
    free(out);
    if (!ok) return false;
    char *list[]={"zfs","list","-H","-t","snapshot","-d","1","-S","createtxg",
                  "-o","name,hemlin:managed",dataset,NULL};
    out=capture_with_timeout(list,&code,12);
    if (!out || code) { free(out); return false; }
    char *cursor=out,*line;
    int seen=0,limit=atoi(keep);
    while ((line=strsep(&cursor,"\n"))) {
        if (strncmp(line,prefix,strlen(prefix))) continue;
        char *tag=strchr(line,'\t');
        if (!tag || strcmp(tag+1,"yes")) continue;
        *tag=0;
        if (!decimal_id(line+strlen(prefix))) continue;
        if (!seen && strcmp(line,created)) { ok=false; break; }
        if (++seen<=limit) continue;
        if (seen>limit+32) { ok=false; break; }
        char *verify[]={"zfs","get","-H","-s","local","-o","value","hemlin:managed",line,NULL};
        char *raw=capture_with_timeout(verify,&code,8);
        ok=raw && !code && !strcmp(trim(raw),"yes");
        free(raw);
        if (!ok) break;
        char *destroy[]={"zfs","destroy",line,NULL};
        raw=capture_with_timeout(destroy,&code,12);
        ok=raw && !code;
        free(raw);
        if (!ok) break;
    }
    free(out);
    return ok && seen>0;
}
static bool folder_op(const char *op) {
    return !strcmp(op,"owner") || !strcmp(op,"owner-tree") ||
        !strcmp(op,"acl") || !strcmp(op,"acl-tree");
}
typedef struct {
    bool owner,defaults,recursive,remove;
    unsigned count;
    uid_t uid;
    gid_t gid;
    char entry[96];
} FolderChange;

static long folder_identity(const char *name,bool group) {
    long id;
    if (group) {
        if (!nas_group(name)) return -1;
        struct group *g=getgrnam(name);
        if (!g) return -1;
        id=g->gr_gid;
    } else {
        if (!nas_user(name)) return -1;
        PasswdFact f=passwd_lookup(name);
        if (!f.found) return -1;
        id=f.uid;
    }
    if (id<1000 || id==65534 || id>=UINT32_MAX) return -1;
    char pin[64];
    snprintf(pin,sizeof pin,"%s:%ld",name,id);
    if (broker_worker && !policy_has(group?"HEMLIN_BROKER_GIDS":"HEMLIN_BROKER_USERS",pin)) return -1;
    return id;
}

static bool folder_change(FolderChange *c,const char *op,char *value) {
    c->recursive=strstr(op,"-tree")!=NULL;
    c->owner=!strncmp(op,"owner",5);
    char *part=value;
    if (c->owner) {
        char *user=strsep(&part,":");
        if (!part) return false;
        long uid=folder_identity(user,false),gid=folder_identity(part,true);
        if (uid<0 || gid<0) return false;
        c->uid=(uid_t)uid;
        c->gid=(gid_t)gid;
        return true;
    }
    c->defaults=!strncmp(part,"d:",2);
    if (c->defaults) part+=2;
    char *kind=strsep(&part,":"),*name=strsep(&part,":");
    if (!part || (strcmp(kind,"u") && strcmp(kind,"g"))) return false;
    long id=folder_identity(name,*kind=='g');
    if (id<0) return false;
    c->remove=!strcmp(part,"remove");
    if (!c->remove && (strlen(part)!=3 || !strchr("r-",part[0]) ||
        !strchr("w-",part[1]) || !strchr("x-",part[2]))) return false;
    snprintf(c->entry,sizeof c->entry,"%s%s:%ld%s%s",c->defaults?"d:":"",kind,id,
             c->remove?"":":",c->remove?"":part);
    return true;
}

static bool change_inode(int fd,FolderChange *c,unsigned depth) {
    struct stat st;
    if (fstat(fd,&st) || depth>32 || ++c->count>1024) return false;
    if (S_ISDIR(st.st_mode) && c->recursive) {
        int copy=openat(fd,".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
        DIR *dir=copy<0 ? NULL : fdopendir(copy);
        if (!dir) { if (copy>=0) close(copy); return false; }
        bool ok=true;
        while (ok) {
            errno=0;
            struct dirent *e=readdir(dir);
            if (!e) { ok=!errno; break; }
            if (!strcmp(e->d_name,".") || !strcmp(e->d_name,"..")) continue;
            int child=open_child(fd,e->d_name,false);
            ok=child>=0 && change_inode(child,c,depth+1);
            if (child>=0) close(child);
        }
        closedir(dir);
        if (!ok) return false;
    }
    if (c->owner) return !fchown(fd,c->uid,c->gid);
    if (c->defaults && !S_ISDIR(st.st_mode)) return true;
    char *out=acl_tool(fd,c->remove?"-x":"-m",c->entry);
    if (!out) return false;
    free(out);
    return true;
}

static int pinned_folder=-1;
static void nas_execute(Resp *r, const char *op, char *target, char *value) {
    char *args[16]={0}, path[256];
    const char *pool=hemlin_env("HEMLIN_ZFS_POOL","");
    if (!op || !target || !value || !*target) goto invalid;
    if (folder_op(op)) {
        FolderChange change={0};
        if (!folder_change(&change,op,value)) goto invalid;
        int fd=broker_worker ? dup(pinned_folder) : folder_fd(target);
        if (fd<0) goto invalid;
        Job *j=begin_job(r,op,target);
        if (j) {
            bool ok=change_inode(fd,&change,0);
            job_finish(j,ok ? NULL : strdup("Permission change failed; inspect for partial changes"),ok);
            job_reply(r,j);
        }
        close(fd);
        return;
    }
    if (!strcmp(op,"automount") && approved_mount(target) &&
        (!strcmp(value,"enable") || !strcmp(value,"disable"))) {
        args[0]="systemctl"; args[1]="--no-ask-password"; args[2]=value; args[3]=target;
    } else if (!strcmp(op,"checkfs") && safe_id(target) &&
               !strcmp(target,hemlin_env("HEMLIN_VOLUME_UUID",""))) {
        snprintf(path,sizeof path,"/dev/disk/by-uuid/%s",target);
        args[0]="e2fsck"; args[1]="-fn"; args[2]=path;
    } else if (!strcmp(op,"pool-import") && safe_id(target) && !strcmp(target,pool)) {
        args[0]="zpool"; args[1]="import"; args[2]="-N"; args[3]="-o";
        args[4]="readonly=on"; args[5]="-o"; args[6]="cachefile=none"; args[7]=target;
    } else if (!strcmp(op,"pool-export") && safe_id(target) && !strcmp(target,pool)) {
        args[0]="zpool"; args[1]="export"; args[2]=target;
    } else if (!strcmp(op,"rollback") && zfs_snapshot_id(target,pool) && decimal_id(value)) {
        char dataset[192];
        snprintf(dataset,sizeof dataset,"%.*s",(int)strcspn(target,"@"),target);
        if (!recovery_dataset(dataset) || !zfs_property(dataset,"mounted","no") ||
            !zfs_property(target,"guid",value)) goto invalid;
        args[0]="zfs"; args[1]="rollback"; args[2]=target;
    } else if (!strcmp(op,"retention") && recovery_dataset(target) && keep_count(value)) {
        snprintf(path,sizeof path,"hemlin:keep=%s",value);
        args[0]="zfs"; args[1]="set"; args[2]=path; args[3]=target;
    } else if (!strcmp(op,"rotate") && recovery_dataset(target) && keep_count(value)) {
        Job *j=begin_job(r,op,target);
        if (!j) return;
        bool ok=rotate_snapshots(target,value);
        job_finish(j,ok ? NULL : strdup("Rotation incomplete. Check snapshots, holds and policy."),ok);
        job_reply(r,j);
        return;
    } else if (!strcmp(op,"clone") && zfs_snapshot_id(target,pool) && safe_id(value)) {
        snprintf(path,sizeof path,"%s/%s",pool,value);
        args[0]="zfs"; args[1]="clone"; args[2]="-o"; args[3]="mountpoint=none";
        args[4]="-o"; args[5]="canmount=off"; args[6]=target; args[7]=path;
    } else if ((!strcmp(op,"hold") || !strcmp(op,"release")) && zfs_snapshot_id(target,pool)) {
        args[0]="zfs"; args[1]=!strcmp(op,"hold")?"hold":"release";
        args[2]="hemlin-retain"; args[3]=target;
    } else if (!strcmp(op,"replicate") && nas_dataset(target,pool) &&
               !strcmp(target,hemlin_env("HEMLIN_REPLICA_SOURCE","")) &&
               !strcmp(value,hemlin_env("HEMLIN_REPLICA_DATASET","")) &&
               nas_dataset(value,hemlin_env("HEMLIN_REPLICA_POOL","")) &&
               strcmp(pool,hemlin_env("HEMLIN_REPLICA_POOL",""))) {
        args[0]="syncoid"; args[1]="--no-rollback"; args[2]="--no-sync-snap";
        args[3]=target; args[4]=value;
    } else if (!strcmp(op,"quota") && nas_dataset(target,pool) && strcmp(target,pool) &&
               *value && strlen(value)<=7 && strspn(value,"0123456789")==strlen(value) && atoi(value)>0) {
        snprintf(path,sizeof path,"quota=%sG",value);
        args[0]="zfs"; args[1]="set"; args[2]=path; args[3]=target;
    } else if (!strcmp(op,"scrub") && safe_id(target) && !strcmp(target,pool)) {
        args[0]="zpool"; args[1]="scrub"; args[2]=target;
    } else if ((!strcmp(op,"dataset") || !strcmp(op,"snapshot")) &&
               nas_dataset(target,pool) && safe_id(value)) {
        bool snap=!strcmp(op,"snapshot");
        snprintf(path,sizeof path,"%s%c%s",target,snap?'@':'/',value);
        args[0]="zfs";
        if (snap) { args[1]="snapshot"; args[2]=path; }
        else { args[1]="create"; args[2]="-o"; args[3]="mountpoint=none"; args[4]=path; }
    } else if ((!strcmp(op,"mount") || !strcmp(op,"unmount")) && safe_id(target) &&
               !strcmp(target,hemlin_env("HEMLIN_VOLUME_UUID",""))) {
        snprintf(path,sizeof path,"/dev/disk/by-uuid/%s",target);
        args[0]="udisksctl"; args[1]=!strcmp(op,"mount")?"mount":"unmount";
        args[2]="--no-user-interaction"; args[3]="-b"; args[4]=path;
        if (!strcmp(op,"mount")) { args[5]="-o"; args[6]="ro,nosuid,nodev,noexec"; }
    } else if ((!strcmp(op,"ipv4") || !strcmp(op,"dhcp")) && safe_id(target) &&
               !strcmp(target,hemlin_env("HEMLIN_CONNECTION_UUID",""))) {
        bool manual=!strcmp(op,"ipv4");
        char *gateway="";
        if (manual) {
            gateway=strchr(value,',');
            if (!gateway) goto invalid;
            *gateway++=0;
            char *slash=strchr(value,'/');
            if (!slash || !slash[1] || strlen(slash+1)>2 ||
                strspn(slash+1,"0123456789")!=strlen(slash+1) ||
                atoi(slash+1)<1 || atoi(slash+1)>32) goto invalid;
            *slash=0;
            struct in_addr ip;
            if (inet_pton(AF_INET,value,&ip)!=1 || inet_pton(AF_INET,gateway,&ip)!=1) goto invalid;
            *slash='/';
        }
        args[0]="nmcli"; args[1]="connection"; args[2]="modify"; args[3]="uuid";
        args[4]=target; args[5]="ipv4.method"; args[6]=manual?"manual":"auto";
        args[7]="ipv4.addresses"; args[8]=manual?value:""; args[9]="ipv4.gateway"; args[10]=gateway;
    } else if (!strcmp(op,"dns") && safe_id(target) &&
               !strcmp(target,hemlin_env("HEMLIN_CONNECTION_UUID",""))) {
        struct in_addr ip;
        if (inet_pton(AF_INET,value,&ip)!=1) goto invalid;
        args[0]="nmcli"; args[1]="connection"; args[2]="modify"; args[3]="uuid";
        args[4]=target; args[5]="ipv4.dns"; args[6]=value;
    } else if (!strcmp(op,"service") && (!strcmp(target,"smbd.service") ||
               !strcmp(target,"nfs-server.service") || !strcmp(target,"smartd.service")) &&
               (!strcmp(value,"start") || !strcmp(value,"stop") || !strcmp(value,"restart"))) {
        args[0]="systemctl"; args[1]="--no-ask-password"; args[2]=value; args[3]=target;
    } else if ((!strcmp(op,"lock") || !strcmp(op,"unlock")) && nas_user(target)) {
        args[0]="smbpasswd"; args[1]=!strcmp(op,"lock")?"-d":"-e"; args[2]=target;
    } else if (!strcmp(op,"comment") && nas_user(target) && *value && strlen(value)<=96 &&
               !strpbrk(value,":\n\r") && *value!='-') {
        args[0]="usermod"; args[1]="-c"; args[2]=value; args[3]=target;
    } else if (!strcmp(op,"group") && !local_setup() && nas_group(target)) {
        args[0]="groupadd"; args[1]=target;
    } else if ((!strcmp(op,"join") || !strcmp(op,"leave")) && nas_user(target) && nas_group(value)) {
        args[0]="gpasswd"; args[1]=!strcmp(op,"join")?"-a":"-d"; args[2]=target; args[3]=value;
    } else if (!strcmp(op,"password") && nas_user(target) && strlen(value)>=12 &&
               strlen(value)<=200 && !strpbrk(value,"\r\n") && portal_tool("smbpasswd")) {
        Job *job=begin_job(r,"smb-password",target);
        if (!job) goto done;
        bool ok=smb_password(target,value);
        job_finish(job,NULL,ok);
        job_reply(r,job);
        goto done;
    } else if (!strcmp(op,"permission") && valid_name(target,false) &&
               (!*value || nas_group(value))) {
        int idx=share_index(target);
        if (idx<0 || !share_ready(&STATE.share[idx])) goto invalid;
        Share *s=&STATE.share[idx], old=*s;
        Job *job=begin_job(r,"smb-access",target);
        if (!job) goto done;
        snprintf(s->group,sizeof s->group,"%s",value);
        bool saved=state_save();
        if (!saved) *s=old;
        char *err=saved ? exports_apply(false) : strdup("Could not save permissions");
        job_finish(job,err,saved && !err);
        job_reply(r,job);
        goto done;
    } else goto invalid;
    if (!portal_tool(args[0])) { nas_error(r,503,"Required host utility unavailable"); goto done; }
    Job *job=begin_job(r,op,target);
    if (!job) goto done;
    int code=-1;
    char *out=capture_with_timeout(args,&code,!strcmp(op,"replicate")?3600:12);
    job_finish(job,out,out && !code);
    job_reply(r,job);
    goto done;
invalid:
    nas_error(r,400,"Invalid action, account or unapproved target");
done:
    return;
}

/* The worker never accepts JSON, command lines, arbitrary paths or argv.
 * Both ends use one fixed-size record over an inherited, private socket.
 * Nothing listens on a filesystem path or TCP port as root. */
typedef struct {
    char op[24], target[192], value[256];
    dev_t device;
    ino_t inode;
} NasRequest;

typedef struct {
    uint8_t status;
    uint32_t length;
} NasReply;

static bool policy_has(const char *key, const char *item) {
    const char *p = hemlin_env(key,"");
    if (!*item || strchr(item,',')) return false;
    while (*p) {
        size_t n = strcspn(p,",");
        if (n == strlen(item) && !memcmp(p,item,n)) return true;
        p += n;
        if (*p) p++;
    }
    return false;
}

static bool broker_policy(const NasRequest *q) {
    if (!memchr(q->op,0,sizeof q->op) || !memchr(q->target,0,sizeof q->target) ||
        !memchr(q->value,0,sizeof q->value) || !*q->target ||
        !policy_has("HEMLIN_BROKER_ACTIONS",q->op)) return false;
    /* Never let the worker consume the portal's writable state, including
     * share paths. Privileged accounts require an independent name:uid pin. */
    if (!strcmp(q->op,"permission")) return false;
    if (folder_op(q->op)) {
        struct stat st;
        const char *path=hemlin_env("HEMLIN_BROKER_FOLDER","");
        const char *leaf=strrchr(path,'/');
        return leaf && !strcmp(leaf+1,q->target) && !fstat(pinned_folder,&st) &&
            st.st_nlink && st.st_dev==q->device && st.st_ino==q->inode;
    }
    if (!strcmp(q->op,"password") || !strcmp(q->op,"join") || !strcmp(q->op,"leave") ||
        !strcmp(q->op,"lock") || !strcmp(q->op,"unlock") || !strcmp(q->op,"comment")) {
        if (local_setup() || !valid_name(q->target,false)) return false;
        PasswdFact fact = passwd_lookup(q->target);
        if (!fact.found || fact.uid < 1000 || fact.uid == 65534) return false;
        char pin[64];
        snprintf(pin,sizeof pin,"%s:%ld",q->target,fact.uid);
        if (!policy_has("HEMLIN_BROKER_USERS",pin)) return false;
    }
    if ((!strcmp(q->op,"join") || !strcmp(q->op,"leave")) &&
        !policy_has("HEMLIN_BROKER_GROUPS",q->value)) return false;
    if (!strcmp(q->op,"group") && !policy_has("HEMLIN_BROKER_GROUPS",q->target)) return false;
    return true;
}

static bool read_exact(int fd, void *buf, size_t n) {
    char *p=buf;
    while (n) {
        ssize_t got=read(fd,p,n);
        if (got<0 && errno==EINTR) continue;
        if (got<=0) return false;
        p+=got;
        n-=(size_t)got;
    }
    return true;
}

/* A bounded, append-only audit trail on the worker's filesystem. The
 * operator supplies the path; no request can choose a path or clear it. */
static bool broker_audit(const NasRequest *q, unsigned status) {
    const char *path=hemlin_env("HEMLIN_BROKER_AUDIT","");
    if (!*path) return true;
    if (path[0] != '/') return false;
    struct stat file;
    int fd=open(path,O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
    if (fd<0) perror("hemlin: audit open");
    if (fd<0) return false;
    if (fstat(fd,&file) || !S_ISREG(file.st_mode) || file.st_uid!=geteuid() ||
        (file.st_mode&0077) || file.st_nlink!=1) { close(fd); return false; }
    time_t now=time(NULL);
    struct tm stamp;
    char clock[40];
    if (!gmtime_r(&now,&stamp)) { close(fd); return false; }
    int written=snprintf(clock,sizeof clock,"%04d-%02d-%02dT%02d:%02d:%02dZ",
        stamp.tm_year+1900,stamp.tm_mon+1,stamp.tm_mday,
        stamp.tm_hour,stamp.tm_min,stamp.tm_sec);
    if (written<=0 || (size_t)written>=sizeof clock) { close(fd); return false; }
    JBuf line={0};
    jb_add(&line,"{\"time\":\"%s\",\"action\":",clock);
    jb_str(&line,memchr(q->op,0,sizeof q->op) ? q->op : "invalid");
    jb_add(&line,",\"target\":");
    jb_str(&line,memchr(q->target,0,sizeof q->target) ? q->target : "invalid");
    jb_add(&line,",\"result\":%u}\n",status);
    bool ok=send_bytes(fd,line.buf,line.len);
    free(line.buf);
    if (ok && fsync(fd)!=0) { perror("hemlin: audit fsync"); ok=false; }
    if (close(fd)!=0) ok=false;
    return ok;
}

static void broker_loop(int fd) {
    NasRequest q;
    broker_worker=true;
    const char *folder=hemlin_env("HEMLIN_BROKER_FOLDER","");
    if (*folder=='/') {
#ifdef __linux__
        struct open_how how={.flags=O_RDONLY|O_DIRECTORY|O_CLOEXEC,.resolve=RESOLVE_NO_SYMLINKS};
        pinned_folder=(int)syscall(SYS_openat2,AT_FDCWD,folder,&how,sizeof how);
#else
        pinned_folder=open(folder,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
#endif
    }
    while (read_exact(fd,&q,sizeof q)) {
        unsigned char status=1;
        NasReply reply={2,0};
        bool allowed=broker_policy(&q);
        if (allowed) {
            Resp response;
            resp_init(&response,-1);
            int before=JOB_NEXT;
            nas_execute(&response,q.op,q.target,q.value);
            bool done=response.status==200 && JOB_NEXT==before+1 &&
                !strcmp(JOBS[(before-1)%MAX_JOBS].state,"done");
            status=done ? 0 : 2;
            reply.status=status;
            const char *output=response.status==200 && JOB_NEXT==before+1 ?
                JOBS[(before-1)%MAX_JOBS].output : response.body.buf;
            reply.length=output ? (uint32_t)strlen(output) : 0;
            if (!broker_audit(&q,status) || !send_bytes(fd,(char *)&reply,sizeof reply) ||
                (reply.length && !send_bytes(fd,output,reply.length))) break;
            resp_free(&response);
            fprintf(stderr,"hemlin management action %.23s result %u\n",q.op,status);
        } else if (!broker_audit(&q,status)) {
            perror("hemlin: management audit");
            break;
        } else {
            reply.status=status;
            if (!send_bytes(fd,(char *)&reply,sizeof reply)) break;
        }
        memset(&q,0,sizeof q);
    }
    close(fd);
    if (pinned_folder>=0) close(pinned_folder);
}

/* Called only from the explicit --managed entry point before HTTP starts. */
uint8_t hemlin_srv_manage(void) {
#ifdef __linux__
    if (getuid()!=0 || geteuid()!=0 || strcmp(hemlin_env("HEMLIN_ROLE",""),"nas-full") ||
        !*hemlin_env("HEMLIN_BROKER_ACTIONS","") || (!operator_file() && !*hemlin_env("HEMLIN_ADMIN_TOKEN_FILE","")) ||
        hemlin_setting("HEMLIN_CONTAINER")) return 1;
    struct passwd *pw=getpwnam(hemlin_env("HEMLIN_WEB_USER","hemlin"));
    if (!pw || !pw->pw_uid || !pw->pw_gid) return 1;
    uid_t uid=pw->pw_uid;
    gid_t gid=pw->pw_gid;
    int pair[2];
    if (socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair)) return 1;
    signal(SIGPIPE,SIG_IGN);
    pid_t pid=fork();
    if (!pid) {
        close(pair[0]);
        if (chdir("/") || setenv("PATH","/usr/sbin:/usr/bin:/sbin:/bin",1)) _exit(1);
        umask(077);
        broker_loop(pair[1]);
        _exit(0);
    }
    close(pair[1]);
    if (pid<0 || setgroups(0,NULL) || setgid(gid) || setuid(uid) ||
        getuid()!=uid || geteuid()!=uid || getgid()!=gid || getegid()!=gid ||
        prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) || (!operator_file() && !admin_token(NULL))) {
        close(pair[0]);
        return 1;
    }
    broker_fd=pair[0];
    return 0;
#else
    return 1;
#endif
}

static void state_free(State *s) {
    for (int i=0;i<s->n_users;i++) free(s->user[i]);
    *s=(State){0};
}

/* Online restore only rebinds existing directories to the same host
 * identities. Never adopt a different account, image or loop from a backup. */
static bool restore_matches(const State *old) {
    if (old->n_users!=STATE.n_users || old->n_disks!=STATE.n_disks) return false;
    for (int i=0;i<old->n_users;i++)
        if (strcmp(old->user[i],STATE.user[i])) return false;
    for (int i=0;i<old->n_disks;i++) {
        const Disk *d=&STATE.disk[i], *prev=&old->disk[i];
        if (strcmp(d->file,prev->file) || strcmp(d->loop,prev->loop) ||
            d->size!=prev->size || !disk_ready(d)) return false;
    }
    for (int i=0;i<STATE.n_shares;i++) if (!share_ready(&STATE.share[i])) return false;
    return true;
}

static void config_job(Resp *r,const char *op) {
    Job *job=begin_job(r,op,"portal");
    if (!job) return;
    char *error=NULL;
    if (!strcmp(op,"config-backup")) {
        if (!state_write("backup.json")) error=strdup("Backup failed");
    } else {
        State old=STATE;
        STATE=(State){0};
        if (!state_load("backup.json") || !restore_matches(&old) || !state_save()) {
            state_free(&STATE);
            STATE=old;
            error=strdup("Backup missing, invalid, changed identities, offline share or commit failed");
        } else {
            state_free(&old);
            error=exports_apply(true);
        }
    }
    job_finish(job,error,!error);
    job_reply(r,job);
}

static void nas_action(Resp *r, const char *req, const char *body) {
    if (!administrator(req)) { nas_error(r,403,"NAS administrator authorization required"); return; }
    JV *j=jv_parse(body);
    const char *op=jv_str(j,"action");
    char *target=(char *)jv_str(j,"target"), *value=(char *)jv_str(j,"value");
    NasRequest q={0};
    if (!op || !target || !value || !*target || strlen(op)>=sizeof q.op ||
        strlen(target)>=sizeof q.target || strlen(value)>=sizeof q.value) {
        nas_error(r,400,"Invalid management request");
    } else if (!strcmp(op,"import") && valid_name(target,false) && valid_name(value,true)) {
        char share[160];
        snprintf(share,sizeof share,"{\"name\":\"%s\",\"disk\":\"%s\"}",target,value);
        route_share_add(r,share,true);
    } else if ((!strcmp(op,"config-backup") || !strcmp(op,"config-restore")) &&
               !strcmp(target,"portal") && !*value) {
        config_job(r,op);
    } else if (broker_fd==-1 || !strcmp(op,"permission")) {
        nas_execute(r,op,target,value);
    } else if (broker_fd<0) {
        nas_error(r,503,"Privileged worker unavailable");
    } else {
        strcpy(q.op,op);
        strcpy(q.target,target);
        strcpy(q.value,value);
        if (folder_op(op)) {
            int fd=folder_fd(target);
            struct stat st;
            bool ok=fd>=0 && !fstat(fd,&st);
            if (fd>=0) close(fd);
            if (!ok) { nas_error(r,409,"Share unavailable"); jv_free(j); return; }
            q.device=st.st_dev;
            q.inode=st.st_ino;
        }
        Job *job=begin_job(r,op,target);
        if (!job) { jv_free(j); return; }
        NasReply reply;
        memset(&reply,0,sizeof reply);
        char *output=NULL;
        if (!send_bytes(broker_fd,(char *)&q,sizeof q) || !read_exact(broker_fd,&reply,sizeof reply) ||
            reply.length>OUT_BUF || reply.status>2 ||
            (reply.length && (!(output=malloc(reply.length+1)) || !read_exact(broker_fd,output,reply.length)))) {
            free(output);
            close(broker_fd);
            broker_fd=-2;
            job_finish(job,strdup("Worker disconnected; outcome unknown"),false);
            nas_error(r,503,"Worker disconnected. Inspect host state before retrying.");
        } else if (reply.status==1) {
            free(output);
            job_finish(job,strdup("Operation outside host policy"),false);
            nas_error(r,403,"Operation outside host policy");
        } else {
            if (output) output[reply.length]=0;
            job_finish(job,output,reply.status==0);
            job_reply(r,job);
        }
    }
    jv_free(j);
}

#include "installer.h"

static void handle_client(int fd, const char *req, size_t reqlen) {
    installer_poll();
    Resp r;
    resp_init(&r, fd);
    /* request line */
    char method[8] = "", path[512] = "";
    sscanf(req, "%7s %511s", method, path);
    /* body after headers */
    const char *body = strstr(req, "\r\n\r\n");
    body = body ? body + 4 : "";

    if (!strncmp(path,"/portal/",8) || !strncmp(path,"/portal?",8) || !strncmp(path,"/?",2))
        path[strcspn(path,"?")]=0;
    current=NULL;
    viewer=false;
    bool named=operator_file()!=NULL, write=strcmp(method,"GET")!=0;
    bool csrf=named && session_headers(req);
    if (memchr(req,0,reqlen)) nas_error(&r,400,"Invalid request");
    else if (!strncmp(path,"/api/installer/",15)) {
        installer_route(&r,method,path+15,body,!named && session_headers(req));
    } else if (!write && !strcmp(path,"/api/session")) {
        session_status(&r);
    } else if (named && write && !csrf) {
        nas_error(&r,403,"Missing same-origin request header");
    } else if (named && !strcmp(method,"POST") && !strcmp(path,"/api/login")) {
        session_login(&r,body);
    } else if (named && !strcmp(method,"POST") && !strcmp(path,"/api/logout")) {
        if (current) *current=(Session){0};
        current=NULL;
        strcpy(r.cookie,"Set-Cookie: __Host-hemlin=; Path=/; Max-Age=0; Secure; HttpOnly; SameSite=Strict\r\n");
        session_status(&r);
    } else if (named && !current && !strncmp(path,"/api/",5) && strcmp(path,"/api/health")) {
        nas_error(&r,401,"Sign in required");
    } else if ((portal_readonly() || viewer) && write) {
        r.status = 403;
        jb_add(&r.body, "{\"error\":\"Read-only portal on this image\"}");
    } else if (write && *hemlin_env("HEMLIN_ADMIN_TOKEN_FILE","") && !administrator(req)) {
        nas_error(&r,403,"NAS administrator authorization required");
    } else if (!strcmp(method,"GET") && !strncmp(path,"/api/jobs/",10)) {
        char *end;
        long id=strtol(path+10,&end,10);
        if (!administrator(req)) nas_error(&r,403,"NAS administrator authorization required");
        else if (*end || id<=0 || id>=JOB_NEXT || JOB_NEXT-id>MAX_JOBS)
            nas_error(&r,404,"Unknown job");
        else job_reply(&r,&JOBS[(id-1)%MAX_JOBS]);
    } else if (!write && !strncmp(path,"/api/nas/browse/",16)) {
        if (!administrator(req)) nas_error(&r,403,"NAS administrator authorization required");
        else browse_snapshot(&r,path+16);
    } else if (!strcmp(method,"GET") && !strncmp(path,"/api/nas/",9)) {
        nas_report(&r,path+9);
    } else if (!strcmp(method,"POST") && !strcmp(path,"/api/nas/action")) {
        nas_action(&r,req,body);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/health") == 0) {
        route_health(&r);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/inventory") == 0) {
        route_inventory(&r);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/system") == 0) {
        route_system(&r);
    } else if (!write && !strcmp(path, "/api/generations")) {
        route_generations(&r);
    } else if (!write && (!strcmp(path, "/api/logs") || !strncmp(path, "/api/logs?", 10))) {
        if (*hemlin_env("HEMLIN_ADMIN_TOKEN_FILE", "") && !administrator(req))
            nas_error(&r, 403, "NAS administrator authorization required");
        else
            route_logs(&r, path[9] == '?' ? path + 10 : NULL);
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
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/users") == 0) {
        route_users(&r);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/users") == 0) {
        /* body: {"name":"alice"} */
        route_user_add(&r, body);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/users/", 11) == 0) {
        route_user_remove(&r, path + 11);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/disks") == 0) {
        route_disks(&r);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/disks") == 0) {
        /* body: {"name":"data0","size_mb":1024} */
        route_disk_add(&r, body);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/disks/", 11) == 0) {
        route_disk_remove(&r, path + 11);
    } else if (!strcmp(method, "POST") && !strncmp(path, "/api/smb/", 9)) {
        route_smb_mode(&r, path + 9, body);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/shares") == 0) {
        route_shares(&r);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/shares") == 0) {
        /* body: {"name":"data","disk":"data0"} */
        route_share_add(&r, body,false);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/shares/", 12) == 0) {
        route_share_remove(&r, path + 12);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/onboarding") == 0) {
        route_onboarding(&r);
    } else if (!strcmp(method, "GET") && WEB_HTML &&
               (!strcmp(path, "/") || !strcmp(path, "/portal") || !strcmp(path, "/portal/"))) {
        r.ctype = "text/html; charset=utf-8";
        jb_ensure(&r.body, strlen(WEB_HTML) + 1);
        memcpy(r.body.buf, WEB_HTML, strlen(WEB_HTML) + 1);
        r.body.len = strlen(WEB_HTML);
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/portal/", 8) == 0) {
        web_serve_asset(&r, path + 8);
    } else {
        r.status = 404;
        jb_add(&r.body, "{\"error\":\"not found\"}");
    }
    resp_send(&r);
    resp_free(&r);
    close(fd);
}

/* Identify the backing file by device+inode, never by its path string:
 * losetup reports BACK-FILE as the kernel renders it in the caller's mount
 * namespace, and after a service restart the same file renders as
 * "/disks/data0.img" instead of "/var/lib/hemlin/disks/data0.img" (the
 * state directory is a subdir bind in the new namespace), which deadlocked
 * reconcile — mount active, restore skipped, ready never true. Device and
 * inode are namespace-independent. Empty, blank or multi-row answers fail. */
static bool loop_attached(const char *dev, const char *file) {
    struct stat st;
    if (stat(file, &st)) return false;
    char *argv[] = {"losetup", "--list", "--noheadings", "--output",
                    "NAME,BACK-MAJ,BACK-MIN,BACK-INO", (char *)dev, NULL};
    int code = -1;
    char *out = argv_capture(argv, &code);
    if (!out || code) { free(out); return false; }
    size_t n = strlen(out);
    if (n && out[n - 1] == '\n') out[--n] = 0;
    char name[64], extra;
    unsigned long long maj, min, ino;
    bool ok = n && !strchr(out, '\n') &&
              sscanf(out, "%63s %llu %llu %llu %c", name, &maj, &min, &ino, &extra) == 4 &&
              !strcmp(name, dev) &&
              maj == (unsigned long long)major(st.st_dev) &&
              min == (unsigned long long)minor(st.st_dev) &&
              ino == (unsigned long long)st.st_ino;
    free(out);
    return ok;
}

static void ext4_restore(Disk *d) {
    if (!devnode_exists(d->loop) || !loop_attached(d->loop, d->file)) {
        char *attach[] = {"losetup", d->loop, d->file, NULL};
        int code;
        char *out = argv_capture(attach, &code);
        free(out);
        if (code != 0) return;
    }
    mkdir_p(d->mountpoint);
    /* Host namespace, like route_disk_add: clients must see it. */
    char *argv[] = {"nsenter", "--mount=/proc/1/ns/mnt", "mount",
                    d->loop, d->mountpoint, NULL};
    int code;
    char *out = argv_capture(argv, &code);
    free(out);
}

/* Mount half of reconcile: re-attach and re-mount every disk the kernel
 * mount table does not list yet. Returns true when all disks are mounted. */
static bool reconcile_mount_pass(void) {
    bool all = true;
    for (int i = 0; i < STATE.n_disks; i++) {
        Disk *d = &STATE.disk[i];
        if (disk_ready(d)) continue;
        all = false;
        if (local_setup() || mountpoint_active(d->mountpoint)) continue;
        storage_host.restore(d);
    }
    return all;
}

/* Label half: the SELinux context is desired state too — heal a disk
 * labelled before HEMLIN_SELINUX_CONTEXT existed, or by hand outside
 * the jobs. */
static void reconcile_labels(void) {
    for (int i = 0; i < STATE.n_disks; i++) {
        char *out = NULL;
        int code = -1;
        label_selinux(STATE.disk[i].mountpoint, &out, &code);
        free(out);
    }
}

/* Cold boot races device registration: devtmpfs and udev settle the loop
 * nodes (and later mdadm/ZFS members) after the first reconcile pass, so
 * an unmounted disk would otherwise stay unmounted until the next restart
 * (seen live on 2026-12-27: the loop module loaded in the same second the
 * service started and the nodes were still missing). Retry the mount pass
 * until every disk is mounted, then label; give up after the attempt
 * budget. HEMLIN_RECONCILE_ATTEMPTS / _DELAY_US tune it (tests shrink
 * both). */
static void state_reconcile(void) {
    long attempts = atol(hemlin_env("HEMLIN_RECONCILE_ATTEMPTS", "60"));
    long delay_us = atol(hemlin_env("HEMLIN_RECONCILE_DELAY_US", "500000"));
    if (attempts < 1) attempts = 1;
    if (delay_us < 0) delay_us = 0;
    for (long attempt = 0;; attempt++) {
        bool all = reconcile_mount_pass();
        if (all || attempt + 1 >= attempts) {
            if (all) reconcile_labels();
            return;
        }
        usleep((useconds_t)delay_us);
    }
}

static int state_lock=-1;

uint64_t hemlin_srv_start(int port) {
    /* HEMLIN_PORT overrides the listen port: tests and side-by-side
     * serves must not collide with the fleet's :8199 (the onboarding
     * stage proved this the hard way). */
    const char *port_env = getenv("HEMLIN_PORT");
    if (port_env && *port_env) {
        int parsed = atoi(port_env);
        if (parsed > 0 && parsed < 65536) port = parsed;
    }
    signal(SIGPIPE, SIG_IGN);
    if (!portal_readonly() && !mkdir_p(state_dir())) { perror("hemlin: state directory"); return 0; }
    if (!portal_readonly()) {
        state_lock=open(state_dir(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        durable=true;
        if (state_lock<0 || flock(state_lock,LOCK_EX|LOCK_NB) ||
            !state_load("state.json") || !jobs_load() || !load_operators()) {
            fprintf(stderr,"hemlin: locked state or unreadable configuration/job history\n");
            return 0;
        }
    }
    /* Listen before reconcile: the mount pass retries for its whole
     * budget — the cold-boot loop-node race, and on this profile a mount
     * that can never succeed without the privileged helper — and a
     * portal that cannot answer yet takes the host script's readiness
     * loop down with it. */
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    fcntl(fd,F_SETFD,FD_CLOEXEC);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    const char *bind_env = hemlin_setting("HEMLIN_BIND");
    bool bind_all = hemlin_setting("HEMLIN_CONTAINER") ||
        (bind_env && (!strcmp(bind_env, "0.0.0.0") || !strcmp(bind_env, "any")));
    sa.sin_addr.s_addr = bind_all ? INADDR_ANY : htonl(INADDR_LOOPBACK);
    sa.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) { perror("bind"); close(fd); return 0; }
    if (listen(fd, 16) < 0) { close(fd); return 0; }
    LISTEN_FD = fd;
    if (durable) history_load();
    if (!portal_readonly()) state_reconcile();
    if (!portal_readonly() && (publishing() || STATE.n_shares)) {
        char *failure = exports_apply(true);
        if (failure) fprintf(stderr, "hemlin: %s\n", failure);
        free(failure);
    }
    WEB_HTML = web_load();
    return (uint64_t)(intptr_t)0x1e77; /* non-zero handle */
}

/* One bounded request per connection. Reject ambiguous framing and partial
 * bodies before any route (including the privileged worker) sees them. */
static bool read_request(int fd,char req[REQ_BUF],size_t *length) {
    long long deadline=now_ms()+3000;
    size_t n=0;
    while (n<REQ_BUF-1) {
        struct pollfd more={fd,POLLIN,0};
        long long left=deadline-now_ms();
        if (left<=0 || poll(&more,1,(int)left)<=0) return false;
        ssize_t nr=read(fd,req+n,REQ_BUF-1-n);
        if (nr<=0 || memchr(req+n,0,(size_t)nr)) return false;
        n+=(size_t)nr;
        req[n]=0;
        const char *sep=strstr(req,"\r\n\r\n");
        if (!sep) continue;
        size_t size=0;
        bool seen=false;
        for (const char *line=strstr(req,"\r\n");line<sep;) {
            line+=2;
            const char *end=strstr(line,"\r\n");
            if (!strncasecmp(line,"Transfer-Encoding:",18) || *line==' ' || *line=='\t') return false;
            if (!strncasecmp(line,"Content-Length:",15)) {
                if (seen) return false;
                seen=true;
                const char *p=line+15;
                while (*p==' ' || *p=='\t') p++;
                if (p==end) return false;
                for (;p<end;p++) {
                    if (!isdigit((unsigned char)*p)) return false;
                    size=size*10+(size_t)(*p-'0');
                    if (size>=REQ_BUF) return false;
                }
            }
            line=end;
        }
        size_t total=(size_t)(sep+4-req)+size;
        if (total>=REQ_BUF || n>total) return false;
        if (n==total) { *length=n; return true; }
    }
    return false;
}

uint32_t hemlin_srv_tick(uint64_t handle) {
    (void)handle;
    if (STOPPED) return 0;
    installer_poll();
    sample_host();
    struct pollfd pfd = {LISTEN_FD, POLLIN, 0};
    int pr = poll(&pfd, 1, 50);
    if (pr <= 0) return 1;
    int cfd = accept(LISTEN_FD, NULL, NULL);
    if (cfd < 0) return 1;
    fcntl(cfd,F_SETFD,FD_CLOEXEC);
    char req[REQ_BUF];
    struct timeval timeout={3,0};
    size_t n;
    if (setsockopt(cfd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout) ||
        !read_request(cfd,req,&n)) close(cfd);
    else handle_client(cfd,req,n);
    clear_secret(req,sizeof req);
    return 1;
}

void hemlin_srv_stop(uint64_t handle) {
    (void)handle;
    installer_disconnect();
    if (broker_fd>=0) { close(broker_fd); broker_fd=-2; }
    STOPPED = true;
    history_save();
    if (LISTEN_FD >= 0) close(LISTEN_FD);
    if (state_lock>=0) close(state_lock);
    free(WEB_HTML);
}
