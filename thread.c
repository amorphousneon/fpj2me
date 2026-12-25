/* thread.c - green threads, monitors and the scheduler */
#include "vm.h"

uint64_t plat_time_ms(void);
void plat_yield_ms(uint32_t ms);
extern void diag_pump_keys(void);

JThread jthreads[MAX_THREADS];
JThread *cur_thread;
int nthreads_alive;
static slot_t *stack_pool[MAX_THREADS];
static int stack_pool_n;
#define CLS(o) ((Class *)R2P(OW(o)[0]))

/* ---- monitors: owner thread id in the top 8 bits of object word 1, recursion count in the rest ---- */
int mon_try_enter(ref_t o) {
    if (CLS(o)->is_array) return 1;      /* arrays keep their length in word 1: locking is a no-op */
    uint32_t w = OW(o)[1];
    unsigned owner = w >> 24;
    if (owner == 0) { OW(o)[1] = (uint32_t)cur_thread->tid << 24 | 1; return 1; }
    if (owner == (unsigned)cur_thread->tid) {
        if ((w & 0xffffffu) >= 0xffffffu) die("monitor recursion overflow");
        OW(o)[1] = w + 1;
        return 1;
    }
    return 0;
}
int mon_exit(ref_t o) {
    if (CLS(o)->is_array) return 0;
    uint32_t w = OW(o)[1];
    if ((w >> 24) != (unsigned)cur_thread->tid) return -1;
    if ((w & 0xffffff) <= 1) {
        OW(o)[1] = 0;
        for (int i = 0; i < MAX_THREADS; i++)
            if (jthreads[i].state == TS_MONBLOCK && jthreads[i].blocked_on == o) { vm.sw = 1; break; }
    } else {
        OW(o)[1] = w - 1;
    }
    return 0;
}

/* ---- java.lang.Thread field access ---- */
static int fld(Class *c, const char *n) {
    for (int i = 0; i < c->nfields; i++) if (!(c->fields[i].access & ACC_STATIC) && !strcmp(c->fields[i].name, n)) return c->fields[i].slot;
    die("Thread class lacks field %s", n); return 0;
}
static int f_tid, f_name, f_daemon, f_prio;
static Class *cThread;
static void thread_class_init(void) {
    if (cThread) return;
    cThread = class_load("java/lang/Thread");
    if (!cThread) die("runtime lacks java/lang/Thread");
    class_init(cThread);
    f_tid = fld(cThread, "tid"); f_name = fld(cThread, "name"); f_daemon = fld(cThread, "daemon"); f_prio = fld(cThread, "priority");
}

static JThread *thread_of(ref_t obj) {
    int tid = (int)OW(obj)[f_tid];
    return (tid > 0 && tid <= MAX_THREADS && jthreads[tid - 1].obj == obj) ? &jthreads[tid - 1] : NULL;
}

void thread_enum_roots(void) {
    for (int i = 0; i < MAX_THREADS; i++) {
        JThread *t = &jthreads[i];
        if (t->state == TS_FREE) continue;
        gc_mark_word(t->obj); gc_mark_word(t->blocked_on);
        if (t != cur_thread) gc_mark_range((const uint32_t *)t->stack, (const uint32_t *)t->sp);
    }
}

int thread_tick_needed(void) { return nthreads_alive > 1; }

void thread_finish(JThread *t) {
    if (t->obj) OW(t->obj)[f_tid] = (uint32_t)-1;
    if (t != &jthreads[0] && stack_pool_n < MAX_THREADS) stack_pool[stack_pool_n++] = t->stack;
    t->state = TS_FREE; t->obj = 0; t->blocked_on = 0;
    nthreads_alive--;
}

unsigned pf_wake_tid, pf_sl_n[16], pf_sl_ms[16];
/* Pick the next runnable thread; idles (sleeping) when only timers are pending. */
extern int gfx_fps_log; extern uint64_t gfx_last_present;
/* diagnostics (fps log on): no frame for a long time (loading, or stuck) -> list what every thread is doing */
static uint64_t sched_last_hb;
static void sched_heartbeat(uint64_t now) {
    static const char *st[] = { "free", "run", "sleep", "wait", "monblock", "join" };
    if (!gfx_fps_log || !gfx_last_present || now - gfx_last_present < 10000 || now - sched_last_hb < 10000) return;
    sched_last_hb = now;
    printf("[hb] no frame for %u s, heap free %u KB:\n", (unsigned)((now - gfx_last_present) / 1000), (unsigned)(heap_free_bytes() >> 10));
    for (int i = 0; i < MAX_THREADS; i++) {
        JThread *t = &jthreads[i]; if (t->state == TS_FREE) continue;
        printf("[hb]  thread %d state %d%s %s.%s%s%s\n", t->tid, t->state, t == cur_thread ? " (current)" : "", t->cur && t->cur->cls ? t->cur->cls->name : "?", t->cur ? t->cur->name : "?", t->cur ? t->cur->desc : "", t->wake_ms ? " (timed)" : "");
    }
    fflush(stdout); (void)st;
}
JThread *sched_next(void) {
    int start = cur_thread ? (int)(cur_thread - jthreads) : 0;
    for (;;) {
        uint64_t now = plat_time_ms();
        diag_pump_keys();
        sched_heartbeat(now);
        int nondaemon = 0; uint64_t soonest = 0;
        for (int i = 0; i < MAX_THREADS; i++) {
            JThread *t = &jthreads[i];
            if (t->state == TS_FREE) continue;
            if (!t->daemon) nondaemon++;
            if ((t->state == TS_SLEEP || t->state == TS_WAIT) && t->wake_ms) {
                if (t->wake_ms <= now) { t->state = (t->state == TS_WAIT) ? TS_MONBLOCK : TS_RUN; t->wake_ms = 0; if (t->state == TS_MONBLOCK) t->wait_phase = 2; }
                else if (!soonest || t->wake_ms < soonest) { soonest = t->wake_ms; pf_wake_tid = (unsigned)i & 15; }
            }
            if (t->state == TS_JOIN && (int)OW(t->blocked_on)[f_tid] <= 0) t->state = TS_RUN;
            if (t->state == TS_JOIN && t->interrupted) t->state = TS_RUN;
            if (t->state == TS_SLEEP && t->interrupted) { t->state = TS_RUN; t->wake_ms = 0; }
            if (t->state == TS_WAIT && t->interrupted) { t->state = TS_MONBLOCK; t->wake_ms = 0; t->wait_phase = 2; }
        }
        if (!nondaemon) return NULL;
        for (int k = 1; k <= MAX_THREADS; k++) {
            JThread *t = &jthreads[(start + k) % MAX_THREADS];
            if (t->state == TS_RUN) return t;
            if (t->state == TS_MONBLOCK) {
                ref_t o = t->blocked_on;
                if (CLS(o)->is_array || (OW(o)[1] >> 24) == 0 || (OW(o)[1] >> 24) == (unsigned)t->tid) return t;
            }
        }
        if (soonest) {
            uint64_t d = soonest > now ? soonest - now : 1;
            plat_yield_ms(d > 50u ? 50u : (uint32_t)d);
            continue;
        }
        fprintf(stderr, "fpjvm: all threads are blocked (deadlock)\n");
        return NULL;
    }
}

/* ---- natives for java.lang.Thread and the wait/notify part of java.lang.Object ---- */
static void n_start0(slot_t *a) {
    thread_class_init();
    ref_t obj = (ref_t)a[0];
    if ((int)OW(obj)[f_tid] != 0) { vm_throw("java/lang/IllegalThreadStateException", NULL); return; }
    JThread *t = NULL;
    for (int i = 1; i < MAX_THREADS; i++) if (jthreads[i].state == TS_FREE) { t = &jthreads[i]; t->tid = i + 1; break; }
    if (!t) { vm_throw("java/lang/OutOfMemoryError", "too many threads"); return; }
    Method *run = class_find_method(CLS(obj), "run", "()V");
    if (!run || !run->code) { vm_throw("java/lang/AbstractMethodError", "run"); return; }
    slot_t *st = stack_pool_n ? stack_pool[--stack_pool_n] : meta_alloc(vm.thread_stack_words * 4);
    int tid = t->tid;
    memset(t, 0, sizeof *t);
    t->tid = tid; t->stack = st; t->stack_end = st + vm.thread_stack_words;
    t->obj = obj; t->state = TS_RUN;
    t->daemon = OW(obj)[f_daemon] != 0;
    st[0] = (slot_t)obj;
    for (int i = 1; i < run->max_locals; i++) st[i] = 0;
    slot_t *hdr = st + run->max_locals;
    hdr[0] = (slot_t)THREAD_ENTRY; hdr[1] = 0; hdr[2] = 0; hdr[3] = (slot_t)P2R(run); hdr[4] = 0;
    t->cur = run; t->fp = st; t->sp = hdr + HDR; t->pc = run->code;
    OW(obj)[f_tid] = (uint32_t)tid;
    nthreads_alive++;
    vm.sw = 1;
}
static void n_currentThread(slot_t *a) { a[0] = (slot_t)cur_thread->obj; }
static void n_yield(slot_t *a) { (void)a; vm.sw = 1; }
static void n_sleep(slot_t *a) {
    int64_t ms = (int64_t)(((uint64_t)(uint32_t)a[1] << 32) | (uint32_t)a[0]);
    JThread *t = cur_thread;
    if (t->wait_phase == 3) {                       /* resumed after sleeping */
        t->wait_phase = 0;
        if (t->interrupted) { t->interrupted = 0; vm_throw("java/lang/InterruptedException", NULL); }
        return;
    }
    if (t->interrupted) { t->interrupted = 0; vm_throw("java/lang/InterruptedException", NULL); return; }
    if (ms < 0) { vm_throw("java/lang/IllegalArgumentException", "timeout value is negative"); return; }
    if (ms == 0) { vm.sw = 1; return; }
    { unsigned ti = (unsigned)(t - jthreads) & 15; pf_sl_n[ti]++; pf_sl_ms[ti] += (unsigned)ms; }
    if (nthreads_alive <= 1) {
        uint64_t rem = (uint64_t)ms;
        while (rem > 0) {
            uint32_t chunk = rem > 50u ? 50u : (uint32_t)rem;
            plat_yield_ms(chunk);
            rem -= chunk;
            if (t->interrupted) { t->interrupted = 0; vm_throw("java/lang/InterruptedException", NULL); return; }
        }
        return;
    }   /* nobody else to run */
    diag_pump_keys();
    t->state = TS_SLEEP; t->wake_ms = plat_time_ms() + (uint64_t)ms;
    t->wait_phase = 3;
    vm.retry = 1; vm.sw = 1;
}
static void n_join(slot_t *a) {
    thread_class_init();
    JThread *me = cur_thread; ref_t target = (ref_t)a[0];
    if (me->interrupted) { me->interrupted = 0; vm_throw("java/lang/InterruptedException", NULL); return; }
    if ((int)OW(target)[f_tid] <= 0) return;
    me->state = TS_JOIN; me->blocked_on = target;
    vm.retry = 1; vm.sw = 1;
}
static void n_isAlive(slot_t *a) { thread_class_init(); a[0] = (int)OW((ref_t)a[0])[f_tid] > 0; }
static void n_interrupt(slot_t *a) { thread_class_init(); JThread *t = thread_of((ref_t)a[0]); if (t) { t->interrupted = 1; vm.sw = 1; } }
static void n_isInterrupted(slot_t *a) { thread_class_init(); JThread *t = thread_of((ref_t)a[0]); a[0] = t ? t->interrupted : 0; }

static void n_wait(slot_t *a) {
    ref_t o = (ref_t)a[0];
    int64_t ms = (int64_t)(((uint64_t)(uint32_t)a[2] << 32) | (uint32_t)a[1]);
    JThread *t = cur_thread;
    if (t->wait_phase == 0) {
        if (CLS(o)->is_array) { vm_throw("java/lang/IllegalMonitorStateException", "wait on array"); return; }
        if ((OW(o)[1] >> 24) != (unsigned)t->tid) { vm_throw("java/lang/IllegalMonitorStateException", "current thread not owner"); return; }
        if (t->interrupted) { t->interrupted = 0; vm_throw("java/lang/InterruptedException", NULL); return; }
        if (ms < 0) { vm_throw("java/lang/IllegalArgumentException", "timeout value is negative"); return; }
        t->saved_count = OW(o)[1] & 0xffffff;
        OW(o)[1] = 0;                                /* release the monitor fully */
        t->state = TS_WAIT; t->blocked_on = o; t->wait_phase = 1;
        t->wake_ms = ms > 0 ? plat_time_ms() + (uint64_t)ms : 0;
        vm.retry = 1; vm.sw = 1; return;
    }
    /* phases 1 (woken by notify -> TS_MONBLOCK) and 2 (timeout/interrupt) land here after reacquire */
    if (!mon_try_enter(o)) { t->state = TS_MONBLOCK; t->blocked_on = o; vm.retry = 1; vm.sw = 1; return; }
    OW(o)[1] = (uint32_t)t->tid << 24 | t->saved_count;
    t->wait_phase = 0; t->blocked_on = 0;
    if (t->interrupted) { t->interrupted = 0; vm_throw("java/lang/InterruptedException", NULL); }
}
static void notify_common(ref_t o, int all) {
    if (CLS(o)->is_array) return;
    if ((OW(o)[1] >> 24) != (unsigned)cur_thread->tid) { vm_throw("java/lang/IllegalMonitorStateException", "current thread not owner"); return; }
    for (int k = 1; k <= MAX_THREADS; k++) {
        JThread *t = &jthreads[(cur_thread - jthreads + k) % MAX_THREADS];
        if (t->state == TS_WAIT && t->blocked_on == o) {
            t->state = TS_MONBLOCK; t->wake_ms = 0; t->wait_phase = 1;
            if (!all) break;
        }
    }
}
static void n_notify(slot_t *a) { notify_common((ref_t)a[0], 0); }
static void n_notifyAll(slot_t *a) { notify_common((ref_t)a[0], 1); }

struct { const char *key; native_fn fn; } thread_natives[] = {
    { "java/lang/Thread.start0()V", n_start0 }, { "java/lang/Thread.currentThread()Ljava/lang/Thread;", n_currentThread },
    { "java/lang/Thread.yield()V", n_yield }, { "java/lang/Thread.sleep(J)V", n_sleep },
    { "java/lang/Thread.join()V", n_join }, { "java/lang/Thread.isAlive()Z", n_isAlive },
    { "java/lang/Thread.interrupt0()V", n_interrupt }, { "java/lang/Thread.isInterrupted()Z", n_isInterrupted },
    { "java/lang/Object.wait(J)V", n_wait }, { "java/lang/Object.notify()V", n_notify }, { "java/lang/Object.notifyAll()V", n_notifyAll },
    { NULL, NULL }
};

/* ---- top level: run the main thread and everything it starts ---- */
static void print_uncaught(JThread *t, ref_t exc) {
    char nm[300], msg[300] = "", tn[100] = "main";
    Class *ec = CLS(exc);
    snprintf(nm, sizeof nm, "%s", ec->name);
    for (char *p = nm; *p; p++) if (*p == '/') *p = '.';
    ref_t m = OW(exc)[vm.fld_thr_msg];
    if (m) str_to_utf8(m, msg, sizeof msg);
    if (t->obj && OW(t->obj)[f_name]) str_to_utf8(OW(t->obj)[f_name], tn, sizeof tn);
    fflush(stdout);
    fprintf(stderr, "Exception in thread \"%s\" %s%s%s\n", tn, nm, m ? ": " : "", msg);
    extern Method *jtr_m[8]; extern unsigned jtr_off[8]; extern int jtr_n;
    for (int i = 0; i < jtr_n; i++) if (jtr_m[i] && (uintptr_t)jtr_m[i] > 1) fprintf(stderr, "\tat %s.%s%s (pc %u)\n", jtr_m[i]->cls->name, jtr_m[i]->name, jtr_m[i]->desc ? jtr_m[i]->desc : "", jtr_off[i]);
    extern void diag_set_err_ex(const char *s, int prio);
    extern void diag_fmt_compact(const char *cls, const char *msg, char *out, int cap);
    extern void diag_log_file(const char *line);
    char db[96], full[256];
    if (jtr_n > 0 && jtr_m[0] && (uintptr_t)jtr_m[0] > 1) {
        const char *fc = strrchr(jtr_m[0]->cls->name, '/'); fc = fc ? fc + 1 : jtr_m[0]->cls->name;
        char ctmp[48]; diag_fmt_compact(ec->name, msg, ctmp, sizeof ctmp);
        snprintf(db, sizeof db, "U%d:%s@%s.%s", t->tid, ctmp, fc, jtr_m[0]->name ? jtr_m[0]->name : "?");
        snprintf(full, sizeof full, "UNCAUGHT T%d %s.%s%s -> %s: %s", t->tid, jtr_m[0]->cls->name, jtr_m[0]->name ? jtr_m[0]->name : "?", jtr_m[0]->desc ? jtr_m[0]->desc : "", ec->name, msg);
    } else {
        char ctmp[48]; diag_fmt_compact(ec->name, msg, ctmp, sizeof ctmp);
        snprintf(db, sizeof db, "U%d:%s", t->tid, ctmp);
        snprintf(full, sizeof full, "UNCAUGHT T%d %s: %s", t->tid, ec->name, msg);
    }
    diag_set_err_ex(db, 1);
    diag_log_file(full);
}
void thread_uncaught(JThread *t, ref_t exc) { print_uncaught(t, exc); }

int run_top(Method *m, slot_t *base);   /* interp.c */
int main_thread_failed;

void thread_reset(void) {
    memset(jthreads, 0, sizeof jthreads);
    memset(stack_pool, 0, sizeof stack_pool);
    stack_pool_n = 0; cur_thread = NULL; nthreads_alive = 0; cThread = NULL;
    f_tid = f_name = f_daemon = f_prio = 0;
    main_thread_failed = 0;
    pf_wake_tid = 0;
    memset(pf_sl_n, 0, sizeof pf_sl_n);
    memset(pf_sl_ms, 0, sizeof pf_sl_ms);
    sched_last_hb = 0;
}

void thread_boot(void) {
    JThread *t = &jthreads[0];
    memset(t, 0, sizeof *t);
    t->tid = 1; t->state = TS_RUN; t->stack = vm.stack; t->stack_end = vm.stack_end;
    cur_thread = t; nthreads_alive = 1; vm.slice = 2000;
    if (!vm.thread_stack_words) vm.thread_stack_words = 4096;
}

int vm_run_main(Class *mc, Method *mm, ref_t args) {
    vm.stack[0] = (slot_t)args;
    vm.sp = vm.stack + 1;
    thread_class_init();
    JThread *t = &jthreads[0];
    ref_t th = heap_alloc(cThread, 0);
    t->obj = th;
    OW(th)[f_tid] = 1; OW(th)[f_prio] = 5;
    ref_t nm = str_new_utf8("main");
    OW(th)[f_name] = nm;
    if (class_init(mc)) { thread_uncaught(t, vm.exc); vm.exc = 0; return 1; }
    vm.sp = vm.stack;
    return run_top(mm, vm.stack);
}
