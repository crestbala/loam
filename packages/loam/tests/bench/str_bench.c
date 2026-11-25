/* str_bench.c: the handwritten C twin of str_bench.loam. A {ptr, len} string
   over one exact malloc, a doubling byte buffer and string list, digits made
   on the stack, the same loops and checksums.

   By default every add and index Loam would check is checked; -DUNCHECKED
   builds the plain version. The fns Loam's twin calls are noinline where
   inlining would let clang delete the malloc/free pair outright. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef UNCHECKED
#define ADD(acc, x) ((acc) += (x))
#define AT(i, n) (i)
#else
#define ADD(acc, x) do { if (__builtin_add_overflow((acc), (x), &(acc))) abort(); } while (0)
#define AT(i, n) ((uint64_t)(i) < (uint64_t)(n) ? (i) : (abort(), 0))
#endif

typedef struct { char *ptr; int64_t len; } str;
typedef struct { uint8_t *ptr; int64_t len, cap; } bytes;
typedef struct { str *ptr; int64_t len, cap; } list;

static void *must(void *p) { if (!p) abort(); return p; }

static void put(bytes *b, uint8_t x) {
    if (b->len == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 8;
        b->ptr = must(realloc(b->ptr, (size_t)b->cap));
    }
    b->ptr[b->len++] = x;
}

static str finish(bytes b) {
    char *p = must(realloc(b.ptr, (size_t)b.len + 1));
    p[b.len] = 0;
    return (str){ p, b.len };
}

static void add(list *l, str s) {
    if (l->len == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 8;
        l->ptr = must(realloc(l->ptr, (size_t)l->cap * sizeof *l->ptr));
    }
    l->ptr[l->len++] = s;
}

static void drop(list *l) {
    for (int64_t i = 0; i < l->len; i++) free(l->ptr[i].ptr);
    free(l->ptr);
}

/* The digits of `v` end at `end`; returns where they start. */
static char *digits(char *end, int32_t v) {
    uint32_t u = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
    do { *--end = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) *--end = '-';
    return end;
}

static __attribute__((noinline)) str row(int32_t i, const str *name) {
    char a[12], c[12];
    char *pa = digits(a + 12, i), *pc = digits(c + 12, i & 255);
    size_t na = (size_t)(a + 12 - pa), nc = (size_t)(c + 12 - pc), nn = (size_t)name->len;
    size_t n = 4 + na + 2 + nn + 3 + nc;
    char *p = must(malloc(n + 1)), *q = p;
    memcpy(q, "row ", 4); q += 4;
    memcpy(q, pa, na); q += na;
    memcpy(q, ": ", 2); q += 2;
    memcpy(q, name->ptr, nn); q += nn;
    memcpy(q, " = ", 3); q += 3;
    memcpy(q, pc, nc); q += nc;
    *q = 0;
    return (str){ p, (int64_t)n };
}

static int64_t join_path(void) {
    str name = { "member", 6 };
    int64_t total = 0;
    for (int32_t i = 0; i < 3000000; i++) {
        str s = row(i, &name);
        ADD(total, s.len);
        free(s.ptr);
    }
    return total;
}

static __attribute__((noinline)) str built(int32_t n, int32_t seed) {
    bytes b = {0};
    for (int32_t k = 0; k < n; k++) {
        int32_t at = k;
        ADD(at, seed);
        put(&b, (uint8_t)(97 + (at & 15)));
    }
    return finish(b);
}

static int64_t bytes_path(void) {
    int64_t total = 0;
    for (int32_t i = 0; i < 2000000; i++) {
        str s = built(40, i);
        ADD(total, s.len);
        ADD(total, (int64_t)(uint8_t)s.ptr[39]);
        free(s.ptr);
    }
    return total;
}

static str text_of(int32_t n) {
    bytes b = {0};
    for (int32_t i = 0; i < n; i++) {
        for (int32_t k = 0; k < 3 + (i & 7); k++) put(&b, (uint8_t)(97 + ((i + k) & 15)));
        put(&b, 32);
    }
    return finish(b);
}

static str slice(const str *s, int64_t from, int64_t to) {
    size_t n = (size_t)(to - from);
    char *p = must(malloc(n + 1));
    memcpy(p, s->ptr + from, n);
    p[n] = 0;
    return (str){ p, to - from };
}

static __attribute__((noinline)) list split(const str *text) {
    list out = {0};
    int64_t from = 0;
    for (int64_t i = 0; i < text->len; i++) {
        if (text->ptr[i] == ' ') {
            add(&out, slice(text, from, i));
            from = i + 1;
        }
    }
    return out;
}

static int64_t words_path(void) {
    str text = text_of(100000);
    int64_t total = 0;
    for (int32_t round = 0; round < 50; round++) {
        list l = split(&text);
        ADD(total, l.len);
        ADD(total, l.ptr[round].len);
        drop(&l);
    }
    free(text.ptr);
    return total;
}

static __attribute__((noinline)) int64_t index_of(const list *t, const str *s) {
    for (int64_t i = 0; i < t->len; i++)
        if (t->ptr[i].len == s->len && memcmp(t->ptr[i].ptr, s->ptr, (size_t)s->len) == 0) return i;
    return -1;
}

static int64_t find_path(void) {
    str text = text_of(1000);
    list t = split(&text);
    int64_t total = 0;
    for (int32_t round = 0; round < 4000; round++)
        for (int64_t k = 0; k < t.len; k++) ADD(total, index_of(&t, &t.ptr[k]));
    drop(&t);
    free(text.ptr);
    return total;
}

static __attribute__((noinline)) int64_t hash_of(const str *s, int32_t seed) {
    int64_t h = seed;
    for (int64_t i = 0; i < s->len; i++) {
#ifdef UNCHECKED
        h = h * 31;
#else
        if (__builtin_mul_overflow(h, 31, &h)) abort();
#endif
        ADD(h, (int64_t)(uint8_t)s->ptr[i]);
        h &= 1048575;
    }
    return h;
}

static int64_t scan_path(void) {
    str text = text_of(200000);
    int64_t total = 0;
    for (int32_t round = 0; round < 150; round++) ADD(total, hash_of(&text, round));
    free(text.ptr);
    return total;
}

static __attribute__((noinline)) void reverse(list *l) {
    for (int64_t i = 0, j = l->len - 1; i < j; i++, j--) {
        str a = l->ptr[AT(i, l->len)];
        l->ptr[AT(i, l->len)] = l->ptr[AT(j, l->len)];
        l->ptr[AT(j, l->len)] = a;
    }
}

static int64_t swap_path(void) {
    str text = text_of(20000);
    list l = split(&text);
    int64_t total = 0;
    for (int32_t round = 0; round < 5000; round++) {
        reverse(&l);
        ADD(total, l.ptr[round].len);
    }
    drop(&l);
    free(text.ptr);
    return total;
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "";
    int64_t total = 0;
    if (!strcmp(path, "join")) total = join_path();
    else if (!strcmp(path, "bytes")) total = bytes_path();
    else if (!strcmp(path, "words")) total = words_path();
    else if (!strcmp(path, "find")) total = find_path();
    else if (!strcmp(path, "scan")) total = scan_path();
    else if (!strcmp(path, "swap")) total = swap_path();
    printf("%lld\n", (long long)total);
    return 0;
}
