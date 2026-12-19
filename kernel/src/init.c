#include "init.h"
#include "serial.h"
#include "vfs.h"
#include <stdint.h>
#include <stddef.h>

static service_t services[INIT_MAX_SERVICES];
static int svc_count = 0;

static void strncpy0(char *dst, const char *src, size_t n) {
    size_t i = 0; for (; i + 1 < n && src && src[i]; i++) dst[i] = src[i]; if (n) dst[i] = 0;
}
static int streq(const char *a, const char *b) {
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == *b;
}

void init_system(void) { svc_count = 0; for (int i = 0; i < INIT_MAX_SERVICES; i++) services[i].state = SVC_STOPPED; }

int init_register(const char *name, stage_t stage, uint32_t deps, int restart_on_fail, svc_fn_t start, svc_fn_t stop, void *ctx) {
    if (svc_count >= INIT_MAX_SERVICES) return -1;
    service_t *s = &services[svc_count++];
    strncpy0(s->name, name, INIT_NAME_LEN);
    s->stage = stage; s->deps = deps; s->restart_on_fail = restart_on_fail;
    s->start = start; s->stop = stop; s->ctx = ctx; s->state = SVC_STOPPED; s->restarts = 0;
    return (int)(s - services);
}

service_t *init_service_find(const char *name) { for (int i = 0; i < svc_count; i++) if (streq(services[i].name, name)) return &services[i]; return 0; }
int init_service_count(void) { return svc_count; }
service_t *init_service_at(int i) { if (i < 0 || i >= svc_count) return 0; return &services[i]; }

static int deps_ok(service_t *s) {
    for (int i = 0; i < svc_count; i++) {
        if (s->deps & (1u << i)) {
            if (services[i].state != SVC_RUNNING) return 0;
        }
    }
    return 1;
}

static int start_one(service_t *s) {
    if (s->state == SVC_RUNNING) return 0;
    if (!deps_ok(s)) { s->state = SVC_FAILED; return -1; }
    int r = 0;
    if (s->start) r = s->start(s->ctx);
    if (r == 0) { s->state = SVC_RUNNING; serial_puts("[init] started "); serial_puts(s->name); serial_puts("\n"); return 0; }
    s->state = SVC_FAILED;
    serial_puts("[init] failed "); serial_puts(s->name); serial_puts("\n");
    if (s->restart_on_fail) {
        s->restarts++;
        serial_puts("[init] restarting "); serial_puts(s->name); serial_puts("\n");
        r = s->start ? s->start(s->ctx) : 0;
        if (r == 0) { s->state = SVC_RUNNING; return 0; }
        s->state = SVC_FAILED;
    }
    return -1;
}

void init_run_stage(stage_t st) {
    for (int i = 0; i < svc_count; i++) if (services[i].stage == st) start_one(&services[i]);
}
void init_run_all(void) { for (int st = 0; st < STAGE_COUNT; st++) init_run_stage((stage_t)st); }

void init_shutdown(void) {
    for (int i = svc_count - 1; i >= 0; i--) {
        if (services[i].state == SVC_RUNNING && services[i].stop) services[i].stop(services[i].ctx);
        services[i].state = SVC_STOPPED;
    }
    serial_puts("[init] shutdown complete\n");
}

int init_service_start(const char *name) { service_t *s = init_service_find(name); if (!s) return -1; return start_one(s); }
int init_service_stop(const char *name) {
    service_t *s = init_service_find(name); if (!s) return -1;
    if (s->stop) s->stop(s->ctx);
    s->state = SVC_STOPPED; return 0;
}

const char *init_stage_name(stage_t s) {
    switch (s) { case STAGE_EARLY: return "early"; case STAGE_CORE: return "core"; case STAGE_USER: return "user"; default: return "?"; }
}

static int svc_vfs(void *ctx) { (void)ctx; return 0; }
static int svc_log(void *ctx) { (void)ctx; serial_puts("[init] log ready\n"); return 0; }
static int svc_net(void *ctx) { (void)ctx; return 0; }
static int svc_shell(void *ctx) { (void)ctx; return 0; }

static void write_motd(void) {
    struct vfs_node *n = vfs_resolve("/etc/motd");
    if (n) return;
    vfs_create("/etc/motd");
    n = vfs_resolve("/etc/motd");
    if (n) { const char *m = "CruxOS v0.28.0\n"; size_t p=0; vfs_file_write(n, m, 15, &p); }
}

void init_register_builtin(void) {
    init_system();
    int a = init_register("log", STAGE_EARLY, 0, 0, svc_log, 0, 0);
    int b = init_register("vfs", STAGE_EARLY, 0, 0, svc_vfs, 0, 0);
    int c = init_register("net", STAGE_CORE, (1u<<b), 0, svc_net, 0, 0);
    init_register("shell", STAGE_USER, (1u<<a)|(1u<<b), 1, svc_shell, 0, 0);
    (void)c;
    write_motd();
}
