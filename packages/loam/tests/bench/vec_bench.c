/* vec_bench.c: the handwritten C twin of vec_bench.loam. A {ptr, len, cap}
   vector with doubling growth, the same loops, the same checksum.

   By default every add is overflow-checked (`__builtin_add_overflow`), the
   guarantee Loam's `+` gives; -DUNCHECKED builds the plain-add version.
   `fill` is noinline: inlined into `main`, clang -O2 deletes the small
   vectors' malloc/free pairs outright, which measures the optimizer, not
   the vector. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#ifdef UNCHECKED
#define ADD(acc, x) ((acc) += (x))
#else
#define ADD(acc, x) do { if (__builtin_add_overflow((acc), (x), &(acc))) abort(); } while (0)
#endif

typedef struct { int32_t *ptr; int64_t len, cap; } vec;

static void push(vec *v, int32_t x) {
    if (v->len == v->cap) {
        int64_t cap = v->cap ? v->cap * 2 : 8;
        int32_t *p = realloc(v->ptr, (size_t)cap * sizeof *p);
        if (!p) abort();
        v->ptr = p;
        v->cap = cap;
    }
    v->ptr[v->len++] = x;
}

static __attribute__((noinline)) vec fill(int32_t n) {
    vec v = {0};
    for (int32_t i = 0; i < n; i++) push(&v, i & 1023);
    return v;
}

static int64_t sum_of(const vec *v) {
    int64_t s = 0;
    for (int64_t i = 0; i < v->len; i++) ADD(s, (int64_t)v->ptr[i]);
    return s;
}

int main(void) {
    int64_t total = 0;
    for (int round = 0; round < 20; round++) {
        vec v = fill(5000000);
        ADD(total, sum_of(&v));
        while (v.len > 0) ADD(total, (int64_t)v.ptr[--v.len]);
        free(v.ptr);
    }
    for (int k = 0; k < 2000000; k++) {
        vec small = fill(8);
        ADD(total, small.len);
        free(small.ptr);
    }
    printf("%lld\n", (long long)total);
    return 0;
}
