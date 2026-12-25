/* host_main.c — minimal PC host runner for unified fpj2me tests (T01..T14 + USB/LCD/key checks). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "vm.h"

/* Stubs for phone-only Jazelle / profiling hooks */
int jz_mode = 0;
uint8_t jz_hw[256];
Method **jz_meth;
uint32_t **jz_stat;
int jz_init(int m) { (void)m; return 0; }
void jz_report(void) {}
void jz_exclude(const char *l) { (void)l; }
void jz_quicken(uint8_t *pc, uint32_t s, int p) { (void)pc; (void)s; (void)p; }
void jz_shutdown(void) {}
int jz_classify(Method *m) { (void)m; return 0; }
int jz_loop(Method *m, const uint8_t *h, const uint8_t *f) { (void)m; (void)h; (void)f; return 0; }
int jz_exec(Method **c, slot_t **fp, slot_t **sp, uint8_t **pc) { (void)c; (void)fp; (void)sp; (void)pc; return 0; }
int jz_ready(const uint8_t *pc) { (void)pc; return 0; }
int jz_ready_end(const uint8_t *pc, const uint8_t *end) { (void)pc; (void)end; return 0; }
int jz_quick_static(uint8_t *pc, Field *f, int p) { (void)pc; (void)f; (void)p; return 0; }
int jz_quick_invoke(uint8_t *pc, Method *m, int v) { (void)pc; (void)m; (void)v; return 0; }

uint64_t plat_time_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}
void plat_write(int fd, const char *buf, int n) {
    fwrite(buf, 1, (size_t)n, fd == 2 ? stderr : stdout);
}
void plat_exit(int code) { fflush(stdout); fflush(stderr); exit(code); }
void plat_yield_ms(uint32_t ms) {
    while (ms > 0) {
        uint32_t c = ms > 100u ? 100u : ms;
        usleep(c * 1000u);
        ms -= c;
    }
}
int plat_can_alloc(size_t n) { (void)n; return 1; }

static uint16_t host_fb[240 * 320];
uint16_t *plat_fb(int *w, int *h) { *w = 240; *h = 320; return host_fb; }
int plat_flip(void) { return 0; }
int plat_ready(void) { return 0; }
int plat_key_poll(int *code, int *down) { (void)code; (void)down; return 0; }

int main(int argc, char **argv) {
    const char *cp = ".";
    int heap_kb = 4096, meta_kb = 2048, i = 1;
    while (i < argc && argv[i][0] == '-') {
        if (!strcmp(argv[i], "-cp") && i + 1 < argc) cp = argv[++i];
        else if (!strcmp(argv[i], "-heap") && i + 1 < argc) heap_kb = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-meta") && i + 1 < argc) meta_kb = atoi(argv[++i]);
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }
        i++;
    }
    if (i >= argc) { fprintf(stderr, "usage: fpjvm [-cp dir] [-heap kb] MainClass [args...]\n"); return 2; }
    if (heap_kb <= 0 || meta_kb <= 0) { fprintf(stderr, "invalid heap/meta size\n"); return 2; }
    vm.classpath = cp;
    res_init(cp);
    mem_init((size_t)meta_kb << 10, (size_t)heap_kb << 10, 16384);
    natives_init();
    char cname[300];
    snprintf(cname, sizeof cname, "%s", argv[i]);
    for (char *p = cname; *p; p++) if (*p == '.') *p = '/';
    Class *mc = class_load(cname);
    if (!mc) { fprintf(stderr, "cannot load %s\n", cname); return 1; }
    Method *mm = class_find_method(mc, "main", "([Ljava/lang/String;)V");
    if (!mm) { fprintf(stderr, "no main in %s\n", cname); return 1; }
    int nargs = argc - i - 1;
    Class *sa = class_array_by_name("[Ljava/lang/String;");
    ref_t arr = heap_alloc(sa, (uint32_t)nargs);
    root_push(&arr);
    for (int k = 0; k < nargs; k++) OW(arr)[2 + k] = str_new_utf8(argv[i + 1 + k]);
    root_pop(1);
    return vm_run_main(mc, mm, arr);
}
