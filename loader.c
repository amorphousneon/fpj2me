/* loader.c - class file parser, linker, lookup */
#include "vm.h"

Class *class_table[CLASS_TABLE_SIZE];

void loader_reset(void) { memset(class_table, 0, sizeof class_table); }

typedef struct { const uint8_t *p, *end; } Rd;
static uint32_t u1(Rd *r) { if (r->p >= r->end) die("truncated class file"); return *r->p++; }
static uint32_t u2(Rd *r) { uint32_t a = u1(r); return a << 8 | u1(r); }
static uint32_t u4(Rd *r) { uint32_t a = u2(r); return a << 16 | u2(r); }
static void skip(Rd *r, uint32_t n) { if ((uint32_t)(r->end - r->p) < n) die("truncated class file"); r->p += n; }

static uint32_t hash_name(const char *s) {
    uint32_t h = 5381;
    while (*s) h = h * 33 + (uint8_t)*s++;
    return h % CLASS_TABLE_SIZE;
}

static const char *meta_strdup(const char *s, size_t n) {
    char *d = meta_alloc(n + 1);
    memcpy(d, s, n); d[n] = 0;
    return d;
}

Class *class_find(const char *name) {
    for (Class *c = class_table[hash_name(name)]; c; c = c->hnext)
        if (!strcmp(c->name, name)) return c;
    return NULL;
}

static void class_register(Class *c) {
    uint32_t h = hash_name(c->name);
    c->hnext = class_table[h];
    class_table[h] = c;
}

static const char *cp_utf8(const Class *c, uint32_t i) {
    if (i == 0 || i >= c->cp_count || c->cp_tag[i] != 1) die("bad utf8 cp index %u", i);
    return (const char *)R2P(c->cp_a[i]);
}
const char *cp_class_name(const Class *c, uint32_t i) {
    if (i == 0 || i >= c->cp_count || c->cp_tag[i] != 7) die("bad class cp index %u", i);
    return cp_utf8(c, c->cp_a[i]);
}

static int count_args(const char *d, int *retsize) {
    int n = 0;
    d++; /* '(' */
    while (*d != ')') {
        if (*d == 'J' || *d == 'D') { n += 2; d++; }
        else if (*d == 'L') { n++; while (*d != ';') d++; d++; }
        else if (*d == '[') {
            n++;
            while (*d == '[') d++;
            if (*d == 'L') { while (*d != ';') d++; }
            d++;
        } else { n++; d++; }
    }
    d++;
    *retsize = (*d == 'V') ? 0 : (*d == 'J' || *d == 'D') ? 2 : 1;
    return n;
}

native_fn intrinsic_lookup(const char *cls, const char *name, const char *desc, const uint8_t *code, uint32_t len);
static void link_class(Class *c) {
    Class *s = c->super;
    unsigned words = s ? s->inst_words : 2;
    unsigned nst = 0;
    for (int i = 0; i < c->nfields; i++) {
        Field *f = &c->fields[i];
        f->size = (f->desc[0] == 'J' || f->desc[0] == 'D') ? 2 : 1; f->qidx = 0;
        if (f->access & ACC_STATIC) { f->slot = nst; nst += f->size; }
        else { f->slot = words; words += f->size; }
    }
    c->inst_words = words;
    c->nstatics = nst;
    c->statics = nst ? meta_alloc(nst * 4) : NULL;
    for (int i = 0; i < c->nmethods; i++) {
        Method *m = &c->methods[i];
        int rs;
        m->nargs = count_args(m->desc, &rs) + ((m->access & ACC_STATIC) ? 0 : 1);
        m->retsize = rs;
        m->cls = c;
        m->vindex = -1;
        if ((m->access & ACC_NATIVE) && !m->native) m->native = native_lookup(c->name, m->name, m->desc);
        else if (!(m->access & ACC_NATIVE) && m->code && m->code_len) { native_fn f = intrinsic_lookup(c->name, m->name, m->desc, m->code, m->code_len); if (f) { m->native = f; m->access |= ACC_NATIVE; } }
    }
    if (c->is_iface) { c->vtable = NULL; c->nvtable = 0; }
    else {
        unsigned n = s ? s->nvtable : 0;
        Method **vt = meta_alloc((n + c->nmethods + 1) * sizeof(Method *) );
        /* Method* fits in 32 bits (meta arena); store as 4-byte entries */
        for (unsigned i = 0; i < n; i++) vt[i] = s->vtable[i];
        for (int i = 0; i < c->nmethods; i++) {
            Method *m = &c->methods[i];
            if ((m->access & (ACC_STATIC | ACC_PRIVATE)) || m->name[0] == '<') continue;
            unsigned j;
            for (j = 0; j < n; j++)
                if (!strcmp(vt[j]->name, m->name) && !strcmp(vt[j]->desc, m->desc)) break;
            if (j == n) n++;
            vt[j] = m;
            m->vindex = j;
        }
        c->vtable = vt; c->nvtable = n;
    }
    c->state = ST_LINKED;
}

static Class *parse_class(const uint8_t *data, size_t len) {
    Rd r = { data, data + len };
    if (u4(&r) != 0xCAFEBABE) die("bad class magic");
    u2(&r); u2(&r); /* minor, major */
    Class *c = meta_alloc(sizeof(Class));
    unsigned n = u2(&r);
    c->cp_count = n;
    c->cp_tag = meta_alloc(n);
    c->cp_a = meta_alloc(n * 4);
    c->cp_b = meta_alloc(n * 4);
    c->cp_res = meta_alloc(n * 4);
    for (unsigned i = 1; i < n; i++) {
        unsigned tag = u1(&r);
        c->cp_tag[i] = tag;
        switch (tag) {
        case 1: { unsigned l = u2(&r);
                  if ((size_t)(r.end - r.p) < l) die("truncated class file");
                  const char *s = meta_strdup((const char *)r.p, l); skip(&r, l);
                  c->cp_a[i] = P2R(s); c->cp_b[i] = l; break; }
        case 3: case 4: c->cp_a[i] = u4(&r); break;
        case 5: case 6: { uint32_t hi = u4(&r), lo = u4(&r); c->cp_a[i] = lo; c->cp_b[i] = hi; i++; break; }
        case 7: case 8: case 16: case 19: case 20: c->cp_a[i] = u2(&r); break;
        case 9: case 10: case 11: case 12: case 17: case 18: c->cp_a[i] = u2(&r); c->cp_b[i] = u2(&r); break;
        case 15: u1(&r); u2(&r); break;
        default: die("bad constant pool tag %u", tag);
        }
    }
    c->access = u2(&r);
    unsigned this_idx = u2(&r), super_idx = u2(&r);
    c->name = cp_class_name(c, this_idx);
    c->is_iface = (c->access & ACC_INTERFACE) != 0;
    class_register(c);
    if (super_idx) {
        const char *sn = cp_class_name(c, super_idx);
        c->super = class_load(sn);
        if (!c->super) die("superclass %s of %s not found", sn, c->name);
    }
    c->nifaces = u2(&r);
    c->ifaces = meta_alloc((c->nifaces + 1) * sizeof(Class *));
    for (int i = 0; i < c->nifaces; i++) {
        uint32_t ci = u2(&r);
        c->ifaces[i] = class_load(cp_class_name(c, ci));
        if (!c->ifaces[i]) die("interface %s of %s not found", cp_class_name(c, ci), c->name);
    }
    c->nfields = u2(&r);
    c->fields = meta_alloc((c->nfields + 1) * sizeof(Field));
    for (int i = 0; i < c->nfields; i++) {
        Field *f = &c->fields[i];
        f->access = u2(&r);
        f->name = cp_utf8(c, u2(&r));
        f->desc = cp_utf8(c, u2(&r));
        f->cls = c;
        unsigned na = u2(&r);
        while (na--) {
            const char *an = cp_utf8(c, u2(&r));
            uint32_t al = u4(&r);
            if (!strcmp(an, "ConstantValue") && al == 2) f->cval = u2(&r);
            else skip(&r, al);
        }
    }
    c->nmethods = u2(&r);
    c->methods = meta_alloc((c->nmethods + 1) * sizeof(Method));
    for (int i = 0; i < c->nmethods; i++) {
        Method *m = &c->methods[i];
        m->jz = 0; m->qidx = 0;
        m->access = u2(&r);
        m->name = cp_utf8(c, u2(&r));
        m->desc = cp_utf8(c, u2(&r));
        unsigned na = u2(&r);
        while (na--) {
            const char *an = cp_utf8(c, u2(&r));
            uint32_t al = u4(&r);
            if (!strcmp(an, "Code")) {
                m->max_stack = u2(&r); m->max_locals = u2(&r);
                m->code_len = u4(&r);
                if (m->code_len == 0xffffffffu || (size_t)(r.end - r.p) < m->code_len) die("truncated class code");
                m->code = meta_alloc(m->code_len + 1);
                memcpy(m->code, r.p, m->code_len); skip(&r, m->code_len);
                m->nex = u2(&r);
                m->ex = meta_alloc((m->nex + 1) * sizeof(ExEntry));
                for (int k = 0; k < m->nex; k++) {
                    m->ex[k].start = u2(&r); m->ex[k].end = u2(&r);
                    m->ex[k].handler = u2(&r); m->ex[k].catch_type = u2(&r);
                }
                unsigned ca = u2(&r);
                while (ca--) { u2(&r); skip(&r, u4(&r)); }
            } else skip(&r, al);
        }
    }
    /* class attributes ignored */
    link_class(c);
    return c;
}

Class *class_load(const char *name) {
    Class *c = class_find(name);
    if (c) return c;
    if (name[0] == '[') return class_array_by_name(name);
    char path[300];
    snprintf(path, sizeof path, "%s.class", name);
    uint32_t n;
    uint8_t *buf; ref_t harr = 0;
    if (!res_size(path, &n)) return NULL;
    if (n >= 49152 && vm.prim_arr[T_BYTE]) {
        /* big class files (obfuscated data classes): read into the Java heap, not C malloc */
        harr = heap_alloc(vm.prim_arr[T_BYTE], n);
        if (!harr) { vm_throw("java/lang/OutOfMemoryError", NULL); return NULL; }
        root_push(&harr);
        buf = (uint8_t *)(OW(harr) + 2);
        if (!res_read(path, buf)) { root_pop(1); return NULL; }
        c = parse_class(buf, n);
        root_pop(1);
    } else {
        buf = res_load(path, &n);
        if (!buf) return NULL;
        c = parse_class(buf, n);
        free(buf);
    }
    if (strcmp(c->name, name)) die("class file %s defines %s", path, c->name);
    return c;
}

/* ---- arrays ---- */
static Class *make_array_class(const char *name, Class *elem, int arrtype, int esize) {
    Class *c = meta_alloc(sizeof(Class));
    c->name = meta_strdup(name, strlen(name));
    c->super = vm.cObject;
    c->is_array = 1; c->elem = elem; c->arrtype = arrtype; c->elemsize = esize;
    c->access = ACC_PUBLIC | ACC_FINAL;
    c->inst_words = 2;
    c->vtable = vm.cObject->vtable; c->nvtable = vm.cObject->nvtable;
    c->state = ST_INITED;
    c->nifaces = vm.cCloneable ? 1 : 0;
    c->ifaces = meta_alloc(sizeof(Class *) * 2);
    if (vm.cCloneable) c->ifaces[0] = vm.cCloneable;
    class_register(c);
    return c;
}

Class *class_array_of(Class *elem) {
    if (elem->array_cls) return elem->array_cls;
    char name[300];
    if (elem->is_array) snprintf(name, sizeof name, "[%s", elem->name);
    else snprintf(name, sizeof name, "[L%s;", elem->name);
    Class *c = class_find(name);
    if (!c) c = make_array_class(name, elem, 0, 4);
    elem->array_cls = c;
    return c;
}

Class *class_array_by_name(const char *name) {
    Class *c = class_find(name);
    if (c) return c;
    const char *e = name + 1;
    int t = 0, sz = 0;
    switch (*e) {
    case 'Z': t = T_BOOLEAN; sz = 1; break; case 'C': t = T_CHAR; sz = 2; break;
    case 'F': t = T_FLOAT; sz = 4; break;   case 'D': t = T_DOUBLE; sz = 8; break;
    case 'B': t = T_BYTE; sz = 1; break;    case 'S': t = T_SHORT; sz = 2; break;
    case 'I': t = T_INT; sz = 4; break;     case 'J': t = T_LONG; sz = 8; break;
    }
    if (t) return make_array_class(name, NULL, t, sz);
    Class *el;
    if (*e == 'L') {
        char tmp[300]; size_t elen = strlen(e);
        if (elen < 3 || e[elen - 1] != ';') return NULL;
        size_t n = elen - 2;
        if (n >= sizeof tmp) return NULL;
        memcpy(tmp, e + 1, n); tmp[n] = 0;
        el = class_load(tmp);
    } else el = class_load(e);
    if (!el) return NULL;
    return class_array_of(el);
}

/* ---- lookup ---- */
Method *class_find_method(Class *c, const char *name, const char *desc) {
    for (Class *k = c; k; k = k->super) {
        for (int i = 0; i < k->nmethods; i++)
            if (!strcmp(k->methods[i].name, name) && !strcmp(k->methods[i].desc, desc)) return &k->methods[i];
    }
    for (Class *k = c; k; k = k->super)
        for (int i = 0; i < k->nifaces; i++) {
            Method *m = class_find_method(k->ifaces[i], name, desc);
            if (m) return m;
        }
    return NULL;
}

Field *class_find_field(Class *c, const char *name, const char *desc) {
    for (Class *k = c; k; k = k->super) {
        for (int i = 0; i < k->nfields; i++)
            if (!strcmp(k->fields[i].name, name) && !strcmp(k->fields[i].desc, desc)) return &k->fields[i];
        for (int i = 0; i < k->nifaces; i++) {
            Field *f = class_find_field(k->ifaces[i], name, desc);
            if (f) return f;
        }
    }
    return NULL;
}

static int implements(Class *c, Class *iface) {
    for (Class *k = c; k; k = k->super)
        for (int i = 0; i < k->nifaces; i++)
            if (k->ifaces[i] == iface || implements(k->ifaces[i], iface)) return 1;
    return 0;
}

int class_assignable(Class *from, Class *to) {
    if (from == to) return 1;
    if (to == vm.cObject) return 1;
    if (from->is_array) {
        if (!to->is_array) return to == vm.cCloneable;
        if (from->arrtype || to->arrtype) return from->arrtype == to->arrtype;
        return class_assignable(from->elem, to->elem);
    }
    if (to->is_array) return 0;
    if (to->is_iface) return implements(from, to);
    for (Class *k = from->super; k; k = k->super) if (k == to) return 1;
    return 0;
}
