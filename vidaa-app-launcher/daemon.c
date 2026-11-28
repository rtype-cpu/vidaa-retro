/* vidaa-app-launcher — minimal loopback launch daemon.
 * One route: POST /launch {"token":"<const>","program":"<key>"}
 * Executes /APPS/launcher/bin/<Launcher-name> with fixed args from
 * /APPS/launcher/allowlist. No paths from the caller, ever.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/input.h>

/* The token is the shared secret between this daemon and the tile pages. It is read from TOKENFILE
 * on the TV at every launch request, so one built daemon can be shared: each TV has its own token.
 * (A token can still be compiled in with -DTOKEN="..."; then the file is not used.) */
#ifndef TOKEN
#define TOKEN ""
#endif
#ifndef TOKENFILE
#define TOKENFILE "/APPS/launcher/token"
#endif

#ifndef PORT
#define PORT 8008
#endif
#define BIN_DIR "/APPS/launcher/bin"
#define MANIFEST "/APPS/launcher/allowlist"
#define PIDFILE "/APPS/launcher/game.pid"
#define LOGFILE "/var/local/vidaa-app-launcher.log"
#define MAX_ENTRIES 32
#define BUF 8192

static void logmsg(const char *fmt, ...) {
    FILE *f = fopen(LOGFILE, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

struct entry {
    char key[33];
    char base[64];
    char args[512];
};
static struct entry entries[MAX_ENTRIES];
static int n_entries;

static int valid_key(const char *s) {
    if (!s || !*s) return 0;
    int n = 0;
    for (const char *p = s; *p; p++, n++) {
        if (n >= 32) return 0;
        if (!isalnum((unsigned char)*p) && *p != '-') return 0;
    }
    return 1;
}
static int valid_base(const char *s) {
    if (strncmp(s, "Launcher-", 9) != 0) return 0;
    const char *p = s + 9;
    if (!*p) return 0;
    int n = 0;
    for (; *p; p++, n++) {
        if (n >= 32) return 0;
        if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_') return 0;
    }
    return 1;
}

/* The token a launch request must carry: the compiled-in one, or the first line of TOKENFILE if that
 * is 16 to 60 letters and digits. Returns 0 if there is none, and then nothing can be launched. */
static int current_token(char *out, size_t size) {
    if (TOKEN[0]) { snprintf(out, size, "%s", TOKEN); return 1; }
    FILE *f = fopen(TOKENFILE, "r");
    size_t n = 0;
    int c;
    if (!f) return 0;
    while ((c = fgetc(f)) != EOF && c != 10 && c != 13 && n + 1 < size) {     /* up to the end of the first line */
        if (!isalnum(c)) { fclose(f); return 0; }
        out[n++] = (char)c;
    }
    fclose(f);
    out[n] = 0;
    return n >= 16 && n <= 60;
}

static void load_manifest(void) {
    n_entries = 0;
    FILE *f = fopen(MANIFEST, "r");
    if (!f) { logmsg("manifest open failed: %s", strerror(errno)); return; }
    char line[1024];
    while (fgets(line, sizeof line, f) && n_entries < MAX_ENTRIES) {
        char *s = line;
        while (*s && isspace((unsigned char)*s)) s++;
        if (*s == '#' || *s == '\n') continue;
        char *eq = strchr(s, '=');
        if (!eq) { logmsg("manifest line skipped (no =): %s", s); continue; }
        *eq = '\0';
        char *key = s;
        while (isspace((unsigned char)*key)) key++;
        char *p = key + strlen(key) - 1;
        while (p > key && isspace((unsigned char)*p)) *p-- = '\0';
        char *cmd = eq + 1;
        while (*cmd && isspace((unsigned char)*cmd)) cmd++;
        p = cmd + strlen(cmd) - 1;
        while (p > cmd && isspace((unsigned char)*p)) *p-- = '\0';
        if (!valid_key(key)) { logmsg("manifest key invalid, skipped: %s", key); continue; }
        char *sp = strchr(cmd, ' ');
        char bas[64];
        if (sp) {
            size_t n = sp - cmd;
            if (n >= sizeof bas) { logmsg("manifest base too long: %s", cmd); continue; }
            memcpy(bas, cmd, n); bas[n] = '\0';
            while (isspace((unsigned char)*sp)) sp++;
        } else {
            snprintf(bas, sizeof bas, "%s", cmd);
            sp = (char *)"";
        }
        if (!valid_base(bas)) { logmsg("manifest base invalid, skipped: %s", bas); continue; }
        char path[600];
        snprintf(path, sizeof path, "%s/%s", BIN_DIR, bas);
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) { logmsg("manifest binary missing/not regular, skipped: %s", bas); continue; }
        snprintf(entries[n_entries].key, sizeof entries[n_entries].key, "%s", key);
        snprintf(entries[n_entries].base, sizeof entries[n_entries].base, "%s", bas);
        snprintf(entries[n_entries].args, sizeof entries[n_entries].args, "%s", sp);
        n_entries++;
        logmsg("manifest loaded: %s -> %s %s", key, bas, sp);
    }
    fclose(f);
}

static const struct entry *find_entry(const char *key) {
    for (int i = 0; i < n_entries; i++)
        if (strcmp(entries[i].key, key) == 0) return &entries[i];
    return NULL;
}

static int json_str(const char *body, const char *name, char *out, size_t outsz) {
    char needle[96];
    snprintf(needle, sizeof needle, "\"%s\":\"", name);
    const char *p = strstr(body, needle);
    if (!p) return 0;
    p += strlen(needle);
    size_t i = 0;
    while (p[i] && p[i] != '"' && i + 1 < outsz) { out[i] = p[i]; i++; }
    out[i] = '\0';
    return 1;
}

static void send_json(int fd, int code, const char *body) {
    char hdr[256];
    snprintf(hdr, sizeof hdr,
             "HTTP/1.1 %d OK\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nConnection: close\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET,POST,OPTIONS\r\nAccess-Control-Allow-Headers: content-type\r\n\r\n",
             code, strlen(body));
    write(fd, hdr, strlen(hdr));
    write(fd, body, strlen(body));
}

static void send_204(int fd) {
    const char *hdr =
        "HTTP/1.1 204 No Content\r\nConnection: close\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET,POST,OPTIONS\r\n"
        "Access-Control-Allow-Headers: content-type\r\n"
        "Access-Control-Max-Age: 86400\r\n\r\n";
    write(fd, hdr, strlen(hdr));
}

static int game_pid(pid_t *out);
static int pack_pid_alive(pid_t pid);
static int game_running(void);

static pid_t running_child(void) {
    pid_t pid = 0;
    if (game_pid(&pid) != 0) return 0;
    if (!pack_pid_alive(pid)) {
        logmsg("discarding stale game.pid pid=%d (not a pack process)", pid);
        return 0;
    }
    return pid;
}

/* find SystemUI's LD_LIBRARY_PATH at exec time */
static void env_ld_library_path(char *out, size_t outsz) {
    out[0] = '\0';
    DIR *d = opendir("/proc");
    if (!d) return;
    struct dirent *de;
    char path[64], buf[4096];
    while ((de = readdir(d))) {
        if (de->d_name[0] < '1' || de->d_name[0] > '9') continue;
        snprintf(path, sizeof path, "/proc/%s/comm", de->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        char comm[64];
        if (!fgets(comm, sizeof comm, f)) { fclose(f); continue; }
        fclose(f);
        comm[strcspn(comm, "\n")] = '\0';
        if (strcmp(comm, "SystemUI") != 0) continue;
        snprintf(path, sizeof path, "/proc/%s/environ", de->d_name);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        if (n <= 0) continue;
        buf[n] = '\0';
        char *p = buf;
        while (p < buf + n) {
            size_t len = strnlen(p, buf + n - p);
            if (strncmp(p, "LD_LIBRARY_PATH=", 16) == 0) {
                snprintf(out, outsz, "%s", p + 16);
                closedir(d);
                return;
            }
            p += len + 1;
        }
    }
    closedir(d);
}

static pid_t launch(const struct entry *e) {
    pid_t pid = fork();
    if (pid != 0) return pid;
    char ld[2048];
    env_ld_library_path(ld, sizeof ld);
    if (ld[0]) {
        setenv("LD_LIBRARY_PATH", ld, 1);
    } else {
        setenv("LD_LIBRARY_PATH", "/usr/local/lib:/opt/hisenseUI/lib:/basic/lib:/vendor/lib:/vendor/lib/directfb:/vendor/lib/appipc:/basic", 1);
    }
    char path[700];
    snprintf(path, sizeof path, "%s/%s", BIN_DIR, e->base);
    /* tokenize args on single spaces; no quoting supported, by design */
    char argbuf[600];
    snprintf(argbuf, sizeof argbuf, "%s", e->args);
    char *argv[40];
    int argc = 0;
    argv[argc++] = path;
    char *tok = strtok(argbuf, " ");
    while (tok && argc < 39) { argv[argc++] = tok; tok = strtok(NULL, " "); }
    argv[argc] = NULL;
    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); }
    execv(path, argv);
    logmsg("execv failed for %s: %s", path, strerror(errno));
    _exit(127);
}

static volatile sig_atomic_t got_sigchld = 0;
static void on_sigchld(int sig) { (void)sig; got_sigchld = 1; }

static void reap_children(void) {
    for (;;) {
        int status = 0;
        pid_t p = waitpid(-1, &status, WNOHANG);
        if (p <= 0) break;
        if (WIFEXITED(status)) logmsg("child pid=%d exited code=%d", p, WEXITSTATUS(status));
        else if (WIFSIGNALED(status)) logmsg("child pid=%d killed by signal %d", p, WTERMSIG(status));
        else logmsg("child pid=%d reaped", p);
    }
}

static int pack_pid_alive(pid_t pid) {
    char cpath[64];
    snprintf(cpath, sizeof cpath, "/proc/%d/cmdline", pid);
    int fd = open(cpath, O_RDONLY);
    if (fd < 0) return 0;
    char cmdline[256];
    ssize_t n = read(fd, cmdline, sizeof cmdline - 1);
    close(fd);
    if (n <= 0) return 0;                 /* zombie or kernel thread */
    cmdline[n] = '\0';
    return strstr(cmdline, BIN_DIR "/") != NULL;
}

static int game_pid(pid_t *out) {
    FILE *f = fopen(PIDFILE, "r");
    if (!f) return -1;
    pid_t pid = 0;
    int rc = fscanf(f, "%d", &pid);
    fclose(f);
    if (rc != 1 || pid <= 0) return -1;
    *out = pid;
    return 0;
}

static int game_running(void) {
    pid_t pid = 0;
    if (game_pid(&pid) != 0) return 0;
    return pack_pid_alive(pid);
}

/* ---- game controller as OK and Back on the TV's own screens ----
 *
 * The TV moves around its Home screen with a game controller's direction pad, but gives the
 * controller's buttons no meaning, so nothing can be chosen. While no program started from a tile is
 * running, this turns the controller's A into the remote's OK and its B into Back, by writing those
 * key presses into the TV's own remote-control input device (the kernel passes on what is written to
 * an input device as if the device had sent it).
 *
 * Which buttons are A and B: the saved layout of the controller setup program (PADFILE) for the
 * controller it names; otherwise the built-in ones of the 8BitDo M30's receiver. Any other controller
 * is left alone. The games take the controller for themselves while they run (EVIOCGRAB), so nothing
 * arrives here then. A file named PADOFF turns all of this off. */
#define PADFILE "/APPS/vidaa-retro/pad.txt"
#define PADOFF "/APPS/launcher/no-pad-keys"
#define M30_NAME "6B controller"
#define MAX_PADS 4
struct padkey { int set, is_axis, code, sign, down, sent; };
static struct { int fd, number; struct padkey k[2]; int mid[2], half[2]; } pads[MAX_PADS];   /* k[0] = OK, k[1] = Back */
static int n_pads, pad_off = -1;
static const int pad_sends[2] = { KEY_ENTER, KEY_BACK };     /* what the TV's remote sends for OK and Back */
static time_t padfile_time;
static char saved_name[128];
static struct padkey saved_key[2];

static void pads_close(void) {
    while (n_pads) close(pads[--n_pads].fd);
}

static void saved_layout_load(void) {
    FILE *f = fopen(PADFILE, "r");
    char line[200];
    saved_name[0] = '\0';
    memset(saved_key, 0, sizeof saved_key);
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        int which;
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#' || !eq) continue;
        *eq++ = '\0';
        if (!strcmp(line, "name")) { snprintf(saved_name, sizeof saved_name, "%s", eq); continue; }
        which = !strcmp(line, "A") ? 0 : !strcmp(line, "B") ? 1 : -1;
        if (which < 0 || (eq[0] != 'k' && eq[0] != 'a')) continue;
        saved_key[which].set = 1;
        saved_key[which].is_axis = eq[0] == 'a';
        saved_key[which].code = atoi(eq + 1);
        saved_key[which].sign = strchr(eq, '-') ? -1 : 1;
    }
    fclose(f);
}

/* Writes one key change into the TV's remote-control device, found by name each time (it is rare). */
static void tv_key(int code, int down) {
    int n;
    for (n = 0; n < 32; n++) {
        char path[32], name[128] = "";
        struct input_event e[2];
        int fd;
        snprintf(path, sizeof path, "/dev/input/event%d", n);
        fd = open(path, O_WRONLY | O_NONBLOCK);
        if (fd < 0) continue;
        ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
        if (!strstr(name, "IR Receiver")) { close(fd); continue; }
        memset(e, 0, sizeof e);
        e[0].type = EV_KEY; e[0].code = code; e[0].value = down;
        e[1].type = EV_SYN; e[1].code = SYN_REPORT;
        if (write(fd, e, sizeof e) != (ssize_t)sizeof e) logmsg("pad keys: could not write to %s: %s", path, strerror(errno));
        close(fd);
        return;
    }
    logmsg("pad keys: the TV's remote-control input device was not found");
}

/* Called every few seconds: sees the switch file, a changed saved layout, and controllers coming and going. */
static void pads_scan(void) {
    struct stat st;
    int n, off = stat(PADOFF, &st) == 0;
    time_t t = stat(PADFILE, &st) == 0 ? st.st_mtime : 0;
    if (off != pad_off) { pad_off = off; logmsg(off ? "pad keys: off (%s exists)" : "pad keys: on (controller A = OK, B = Back while no program runs)", PADOFF); pads_close(); }
    if (t != padfile_time) { padfile_time = t; pads_close(); saved_layout_load(); }
    if (off || n_pads) return;
    for (n = 0; n < 32 && n_pads < MAX_PADS; n++) {
        char path[32], name[128] = "";
        struct padkey k[2];
        int fd, i;
        snprintf(path, sizeof path, "/dev/input/event%d", n);
        fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
        memset(k, 0, sizeof k);
        if (saved_name[0] && !strcmp(name, saved_name)) memcpy(k, saved_key, sizeof k);
        else if (!strcmp(name, M30_NAME)) { k[0].set = 1; k[0].code = 0x122; k[1].set = 1; k[1].code = 0x121; }
        if (!k[0].set && !k[1].set) { close(fd); continue; }
        pads[n_pads].fd = fd;
        pads[n_pads].number = n;
        for (i = 0; i < 2; i++) {
            struct input_absinfo a;
            pads[n_pads].k[i] = k[i];
            pads[n_pads].mid[i] = pads[n_pads].half[i] = 0;
            if (k[i].set && k[i].is_axis && ioctl(fd, EVIOCGABS(k[i].code), &a) == 0) {
                pads[n_pads].mid[i] = (a.minimum + a.maximum) / 2;
                pads[n_pads].half[i] = (a.maximum - a.minimum) / 4;
            }
        }
        logmsg("pad keys: watching \"%s\" (event%d)", name, n);
        n_pads++;
    }
}

static void pad_read(int p) {
    struct input_event e;
    ssize_t n;
    while ((n = read(pads[p].fd, &e, sizeof e)) == (ssize_t)sizeof e) {
        int i;
        for (i = 0; i < 2; i++) {
            struct padkey *k = &pads[p].k[i];
            int down;
            if (!k->set || e.code != k->code) continue;
            if (!k->is_axis && e.type == EV_KEY) { if (e.value == 2) continue; down = e.value != 0; }
            else if (k->is_axis && e.type == EV_ABS) down = k->sign < 0 ? e.value < pads[p].mid[i] - pads[p].half[i] : e.value > pads[p].mid[i] + pads[p].half[i];
            else continue;
            if (down == k->down) continue;
            k->down = down;
            if (down && !game_running()) { k->sent = 1; tv_key(pad_sends[i], 1); }
            else if (!down && k->sent) { k->sent = 0; tv_key(pad_sends[i], 0); }
        }
    }
    if (n < 0 && errno != EAGAIN && errno != EINTR) {         /* unplugged */
        int i;
        for (i = 0; i < 2; i++) if (pads[p].k[i].sent) tv_key(pad_sends[i], 0);
        logmsg("pad keys: controller on event%d went away", pads[p].number);
        pads_close();
    }
}

static void handle(int fd) {
    char buf[BUF];
    ssize_t n = 0;
    struct timeval tv = {5, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    ssize_t total = 0;
    char *hdr_end = NULL;
    while (total < (ssize_t)sizeof buf - 1) {
        n = read(fd, buf + total, sizeof buf - 1 - total);
        if (n <= 0) break;
        total += n;
        buf[total] = '\0';
        hdr_end = strstr(buf, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end) { send_json(fd, 400, "{\"ok\":false,\"why\":\"bad request\"}"); return; }
    /* normalise the request line: the webview may send absolute-URI form
       (e.g. "GET http://127.0.0.1:8008/healthz HTTP/1.1") */
    char method[16] = {0}, path[512] = {0};
    if (sscanf(buf, "%15s", method) != 1) goto bad_req;
    {
        const char *sp1 = buf + strlen(method);
        while (*sp1 == ' ') sp1++;
        const char *sp2 = strchr(sp1, ' ');
        if (!sp2) goto bad_req;
        size_t plen = (size_t)(sp2 - sp1);
        if (plen >= sizeof path) plen = sizeof path - 1;
        memcpy(path, sp1, plen);
        path[plen] = '\0';
        /* strip scheme://host if absolute-form */
        const char *scheme_end = strstr(path, "://");
        if (scheme_end) {
            const char *p = scheme_end + 3;
            const char *slash = strchr(p, '/');
            const char *norm = slash ? slash : "/";
            memmove(path, norm, strlen(norm) + 1);
        }
    }
    /* CORS preflight */
    if (strcmp(method, "OPTIONS") == 0 &&
        (strcmp(path, "/launch") == 0 || strcmp(path, "/healthz") == 0 || strcmp(path, "/status") == 0)) {
        send_204(fd);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/launch") == 0) {
        /* handled below */
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/healthz") == 0) {
        send_json(fd, 200, "{\"ok\":true}");
        return;
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/status") == 0) {
        if (game_running()) send_json(fd, 200, "{\"running\":true}");
        else send_json(fd, 200, "{\"running\":false}");
        return;
    } else goto bad_req;
    /* body follows the header end */
    char *body = hdr_end + 4;
    /* The body may arrive after the headers, in a later piece: keep reading until all of it (by
     * Content-Length) is here, the buffer is full, or the 5 s receive timeout passes. */
    {
        long want = 0;
        const char *p;
        for (p = buf; p < hdr_end; p++) {
            if ((p == buf || p[-1] == '\n') && strncasecmp(p, "Content-Length:", 15) == 0) {
                want = strtol(p + 15, NULL, 10);
                break;
            }
        }
        if (want < 0) want = 0;
        while ((long)(total - (body - buf)) < want && total < (ssize_t)sizeof buf - 1) {
            n = read(fd, buf + total, sizeof buf - 1 - total);
            if (n <= 0) break;
            total += n;
            buf[total] = '\0';
        }
    }
    char token[64], program[40];
    if (!json_str(body, "token", token, sizeof token)) { send_json(fd, 403, "{\"ok\":false,\"why\":\"token\"}"); return; }
    {
        char want[64];
        if (!current_token(want, sizeof want)) { logmsg("rejected: no usable token in " TOKENFILE); send_json(fd, 403, "{\"ok\":false,\"why\":\"token\"}"); return; }
        if (strcmp(token, want) != 0) { logmsg("rejected: bad token"); send_json(fd, 403, "{\"ok\":false,\"why\":\"token\"}"); return; }
    }
    load_manifest();               /* read again at every launch, so a tile added later works without a restart */
    if (!json_str(body, "program", program, sizeof program)) { send_json(fd, 400, "{\"ok\":false,\"why\":\"program\"}"); return; }
    if (!valid_key(program)) { send_json(fd, 400, "{\"ok\":false,\"why\":\"program\"}"); return; }
    const struct entry *e = find_entry(program);
    if (!e) { logmsg("rejected: unknown program '%s'", program); send_json(fd, 404, "{\"ok\":false,\"why\":\"unknown\"}"); return; }
    if (running_child()) { logmsg("rejected: already running"); send_json(fd, 409, "{\"ok\":false,\"why\":\"running\"}"); return; }
    pid_t pid = launch(e);
    if (pid > 0) {
        FILE *f = fopen(PIDFILE, "w");
        if (f) { fprintf(f, "%d\n", pid); fclose(f); }
        logmsg("launched: %s pid=%d", program, pid);
        send_json(fd, 200, "{\"ok\":true}");
    } else {
        logmsg("launch failed to fork: %s", strerror(errno));
        send_json(fd, 500, "{\"ok\":false,\"why\":\"fork\"}");
    }
    return;
bad_req:
    send_json(fd, 404, "{\"ok\":false}");
}

int main(void) {
    if (fork() > 0) _exit(0);
    setsid();
    struct sigaction sa = {0};
    sa.sa_handler = on_sigchld;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;             /* no SA_RESTART: SIGCHLD must interrupt accept() */
    sigaction(SIGCHLD, &sa, NULL);
    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); }
    load_manifest();
    int s = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&addr, sizeof addr) != 0) { logmsg("bind failed: %s", strerror(errno)); return 1; }
    if (listen(s, 4) != 0) { logmsg("listen failed: %s", strerror(errno)); return 1; }
    logmsg("vidaa-app-launcher up on 127.0.0.1:%d, %d entries", PORT, n_entries);
    for (;;) {
        if (got_sigchld) {
            reap_children();
            got_sigchld = 0;
        }
        struct pollfd pf[1 + MAX_PADS];
        int i, np, r;
        pads_scan();
        np = n_pads;
        pf[0].fd = s; pf[0].events = POLLIN; pf[0].revents = 0;
        for (i = 0; i < np; i++) { pf[1 + i].fd = pads[i].fd; pf[1 + i].events = POLLIN; pf[1 + i].revents = 0; }
        r = poll(pf, 1 + np, 3000);
        if (r <= 0) continue;                                   /* time to look around again, or a signal */
        for (i = 0; i < np && n_pads == np; i++)
            if (pf[1 + i].revents) pad_read(i);
        if (pf[0].revents & POLLIN) {
            int fd = accept(s, NULL, NULL);
            if (fd < 0) { if (errno == EINTR) continue; sleep(1); continue; }
            handle(fd);
            close(fd);
        }
    }
}
