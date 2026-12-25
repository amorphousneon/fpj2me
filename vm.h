/* fpjvm - a small CLDC-style Java VM, designed around ARM Jazelle DBX.
 * Object layout (matches the hardware array layout measured on the SC6531E):
 *   all objects : word0 = Class*, word1 = reserved (hash/lock)
 *   arrays      : word0 = Class*, word1 = length, elements inline from word2
 *   instances   : fields from word2 (one 32-bit slot each, long/double = 2 slots, low word first)
 * Java stack slots are 32-bit, the stack grows up, locals are addressed from fp.
 */
#ifndef FPJVM_H
#define FPJVM_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t ref_t;
typedef int32_t slot_t;
#define R2P(r) ((void *)(uintptr_t)(r))
#define P2R(p) ((ref_t)(uintptr_t)(p))
#define OW(r) ((uint32_t *)R2P(r))

#define ACC_PUBLIC 0x0001
#define ACC_PRIVATE 0x0002
#define ACC_STATIC 0x0008
#define ACC_FINAL 0x0010
#define ACC_SYNC 0x0020
#define ACC_NATIVE 0x0100
#define ACC_INTERFACE 0x0200
#define ACC_ABSTRACT 0x0400

enum { CP_UTF8 = 1, CP_INT = 3, CP_FLOAT = 4, CP_LONG = 5, CP_DOUBLE = 6, CP_CLASS = 7,
       CP_STRING = 8, CP_FIELD = 9, CP_METHOD = 10, CP_IMETHOD = 11, CP_NAT = 12 };
enum { ST_LOADED = 0, ST_LINKED = 1, ST_INITING = 2, ST_INITED = 3, ST_ERROR = 4 };
/* newarray atype codes */
enum { T_BOOLEAN = 4, T_CHAR = 5, T_FLOAT = 6, T_DOUBLE = 7, T_BYTE = 8, T_SHORT = 9, T_INT = 10, T_LONG = 11 };

typedef struct Class Class;
typedef struct Method Method;
typedef struct Field Field;
typedef void (*native_fn)(slot_t *a);

typedef struct { uint16_t start, end, handler, catch_type; } ExEntry;

struct Field {
    const char *name, *desc;
    uint16_t access, slot;     /* instance: object word index; static: index in cls->statics */
    uint8_t size;              /* 1 or 2 words */
    uint16_t cval;             /* ConstantValue cp index or 0 */
    uint16_t qidx;             /* Jazelle: index in the static-address table (0 = none) */
    Class *cls;
};

struct Method {
    const char *name, *desc;
    uint16_t access, max_stack, max_locals, nargs; /* nargs includes 'this' */
    uint8_t retsize;
    int16_t vindex;
    uint16_t nex;
    ExEntry *ex;
    uint32_t code_len;
    uint8_t *code;
    native_fn native;
    Class *cls;
    uint8_t jz;                /* Jazelle: 0 = not checked, 1 = eligible, 2 = not eligible */
    uint16_t qidx;             /* Jazelle: index in the method table (0 = none) */
};

struct Class {
    const char *name;
    Class *super;
    uint16_t access;
    uint8_t state, is_array, is_iface, elemsize, arrtype; /* arrtype: atype for primitive arrays, 0 for ref arrays */
    uint16_t nifaces, cp_count;
    Class **ifaces;
    uint8_t *cp_tag;
    uint32_t *cp_a, *cp_b, *cp_res;
    Field *fields; uint16_t nfields;
    Method *methods; uint16_t nmethods;
    uint16_t inst_words;       /* instance size in words including the 2 header words */
    uint16_t nstatics;
    slot_t *statics;
    Method **vtable; uint16_t nvtable;
    Class *elem;               /* array element class (ref arrays) */
    Class *array_cls;          /* cached "[L...;" class of this class */
    ref_t mirror;
    Class *hnext;
};

#define HDR 5  /* frame header: [0]=caller method (0 = nested-call boundary, 1 = thread entry) [1]=caller pc [2]=caller fp [3]=this method [4]=locked object */

struct VM {
    slot_t *stack, *stack_end, *sp;
    ref_t exc;
    Class *cObject, *cString, *cClass, *cThrowable, *cCloneable;
    Class *prim_arr[12];
    const char *classpath;
    int fld_str_value, fld_str_count, fld_thr_msg, fld_cls_handle;
    int sw;            /* a thread switch / scheduler check is requested */
    int slice;         /* preemption countdown */
    int retry;         /* set by a blocking native: re-execute the invoke later */
    size_t thread_stack_words;
};
extern struct VM vm;

/* mem.c */
void mem_init(size_t meta_bytes, size_t heap_bytes, size_t stack_words);
void mem_reset(void);
void *meta_alloc(size_t n);
extern int (*heap_evict_hook)(uint32_t need);
void heap_each(void (*fn)(ref_t, void *), void *u);
ref_t heap_alloc(Class *cls, uint32_t arrlen); /* 0 if out of memory (after a GC) */
void heap_gc(void);
void gc_mark_word(uint32_t w);
void gc_mark_range(const uint32_t *b, const uint32_t *e);
size_t heap_free_bytes(void), heap_total_bytes(void);
extern int gc_count;
extern int gc_verbose;
/* provided by interp.c: enumerate all GC roots */
void vm_enum_roots(void);

/* loader.c */
Class *class_find(const char *name);
void res_init(const char *classpath);              /* ";"-separated dirs and .jar files */
void res_reset(void);
int res_add(const char *path);
void res_class_bytes(uint32_t *rt, uint32_t *app);
int res_inflate(const uint8_t *in, uint32_t inlen, uint8_t *out, uint32_t outlen);
int res_size(const char *name, uint32_t *len);
int res_read(const char *name, uint8_t *dst);
int plat_can_alloc(size_t n);  /* phone: malloc() aborts on failure, so ask first */
uint8_t *res_load(const char *name, uint32_t *len);  /* malloc'd, NULL if absent */
Class *class_load(const char *name);          /* NULL if not found */
Class *class_array_of(Class *elem);
Class *class_array_by_name(const char *name);
Method *class_find_method(Class *c, const char *name, const char *desc);
Field *class_find_field(Class *c, const char *name, const char *desc);
int class_assignable(Class *from, Class *to);
extern Class *class_table[];
#define CLASS_TABLE_SIZE 512
void die(const char *fmt, ...);

/* interp.c */
int vm_call(Method *m, const slot_t *args, int nargs, slot_t *ret); /* 0 ok, 1 exception pending in vm.exc */
int class_init(Class *c);                                           /* 0 ok, 1 exception */
void vm_throw(const char *cls, const char *msg);                    /* sets vm.exc */
void root_push(ref_t *p);
void root_pop(int n);
extern ref_t intern_tab[];
#define INTERN_SIZE 8192

/* thread.c - green threads, monitors, scheduler */
#define MAX_THREADS 32
#define THREAD_ENTRY ((ref_t)1)
enum { TS_FREE = 0, TS_RUN, TS_SLEEP, TS_MONBLOCK, TS_WAIT, TS_JOIN };
typedef struct JThread {
    uint8_t state, daemon, interrupted, wait_phase;
    int tid;                 /* 1-based */
    ref_t obj;               /* java.lang.Thread */
    ref_t blocked_on;        /* monitor object / wait object / join target */
    uint64_t wake_ms;        /* wake time for sleep / timed wait, 0 = none */
    slot_t *stack, *stack_end, *fp, *sp;
    uint8_t *pc;
    Method *cur;
    uint32_t saved_count;    /* monitor count saved across Object.wait */
} JThread;
extern JThread jthreads[MAX_THREADS];
extern JThread *cur_thread;
int mon_try_enter(ref_t o);
int mon_exit(ref_t o);                  /* 0 ok, -1 not owner */
JThread *sched_next(void);              /* NULL when no (non-daemon) thread is left */
void thread_enum_roots(void);
void thread_finish(JThread *t);
int vm_run_main(Class *mc, Method *m, ref_t args); /* returns process exit status */
void thread_boot(void);
int thread_tick_needed(void);
extern int nthreads_alive;

/* natives.c */
native_fn native_lookup(const char *cls, const char *name, const char *desc);
ref_t str_new_utf8(const char *s);
ref_t str_new_chars(const uint16_t *s, int n);
ref_t str_intern(ref_t s);
int str_to_utf8(ref_t s, char *out, int cap);
ref_t class_mirror(Class *c);
void natives_init(void);
#endif

/* Jazelle hardware assist (jz.c) */
extern int jz_mode;
extern uint8_t jz_hw[256];
int jz_init(int mode);
void jz_report(void);
void jz_exclude(const char *list);
void jz_quicken(uint8_t *pc, uint32_t slot, int put);
void jz_shutdown(void);
int jz_classify(Method *m);
int jz_loop(Method *m, const uint8_t *head, const uint8_t *from);
int jz_exec(Method **cur, slot_t **fp, slot_t **sp, uint8_t **pc);
int jz_ready(const uint8_t *pc);
int jz_ready_end(const uint8_t *pc, const uint8_t *end);
int jz_quick_static(uint8_t *pc, Field *f, int put);
int jz_quick_invoke(uint8_t *pc, Method *m, int virt);
extern Method **jz_meth;
extern uint32_t **jz_stat;
