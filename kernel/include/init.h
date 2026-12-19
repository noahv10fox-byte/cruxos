#ifndef INIT_H
#define INIT_H
#include <stdint.h>
#include <stddef.h>

#define INIT_MAX_SERVICES 16
#define INIT_NAME_LEN 24

typedef enum { SVC_STOPPED = 0, SVC_RUNNING, SVC_FAILED } svc_state_t;
typedef enum { STAGE_EARLY = 0, STAGE_CORE, STAGE_USER, STAGE_COUNT } stage_t;

typedef int (*svc_fn_t)(void *ctx);

typedef struct {
    char name[INIT_NAME_LEN];
    stage_t stage;
    uint32_t deps;
    int restart_on_fail;
    svc_fn_t start;
    svc_fn_t stop;
    void *ctx;
    svc_state_t state;
    uint32_t restarts;
} service_t;

void init_system(void);
int init_register(const char *name, stage_t stage, uint32_t deps, int restart_on_fail, svc_fn_t start, svc_fn_t stop, void *ctx);
void init_run_stage(stage_t s);
void init_run_all(void);
void init_shutdown(void);
int init_service_start(const char *name);
int init_service_stop(const char *name);
service_t *init_service_find(const char *name);
int init_service_count(void);
service_t *init_service_at(int i);
const char *init_stage_name(stage_t s);
void init_register_builtin(void);

#endif
