/* Byte scans for the formats package: the native kernels of scan.loam.
   Each one answers what the Loam loop it replaces answers, byte for byte. */
#include <stdint.h>

static inline uint8_t formats_fold(uint8_t c) {
    return (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32) : c;
}

/* The first index i in hay[0..n) where needle[0..m) starts, ASCII case ignored, or -1. */
int64_t formats_find_fold(const uint8_t *hay, int64_t n, const uint8_t *needle, int64_t m) {
    if (m <= 0) return 0;
    if (m > n) return -1;
    uint8_t first = formats_fold(needle[0]);
    int64_t last = n - m;
    for (int64_t i = 0; i <= last; i++) {
        if (formats_fold(hay[i]) != first) continue;
        int64_t k = 1;
        while (k < m && formats_fold(hay[i + k]) == formats_fold(needle[k])) k++;
        if (k == m) return i;
    }
    return -1;
}

/* The end of the record in p[from..from+n): the index (from `from`) of the CR or LF that ends
   it, or -1 when the record goes on past this chunk. `st` is the CSV scanner's state, kept
   between chunks: st[0] in_quote, st[1] pending_quote, st[2] field_start. It follows csv.loam's
   scan_byte exactly. */
int64_t formats_record_end(const uint8_t *p, int64_t from, int64_t n, int64_t delim,
                           int64_t quoted, int64_t *st) {
    /* The state lives in locals for the loop (a store through `st` per byte is the cost). */
    int in_quote = st[0] != 0;
    int pending = st[1] != 0;
    int field_start = st[2] != 0;
    int64_t result = -1;
    for (int64_t i = 0; i < n; i++) {
        /* The same runs as formats_record_ends, skipped in one loop. */
        if (!pending) {
            if (in_quote) {
                int64_t j = i;
                while (j < n && p[from + j] != 34) j++;
                i = j;
            } else {
                int64_t j = i;
                while (j < n) {
                    uint8_t b = p[from + j];
                    if (b == 34 || b == 13 || b == 10 || b == delim) break;
                    j++;
                }
                if (j > i) field_start = 0;
                i = j;
            }
            if (i >= n) break;
        }
        int c = p[from + i];
        if (pending) {
            pending = 0;
            if (c == 34) continue;
            in_quote = 0;
        }
        if (in_quote) {
            if (c == 34) pending = 1;
            continue;
        }
        if (c == 34 && field_start && quoted) {
            in_quote = 1;
            field_start = 0;
            continue;
        }
        if (c == delim) {
            field_start = 1;
            continue;
        }
        if (c == 13 || c == 10) {
            field_start = 1;
            result = i;
            break;
        }
        field_start = 0;
    }
    st[0] = in_quote;
    st[1] = pending;
    st[2] = field_start;
    return result;
}

/* Every record end in p[0..n): the indexes of the CR or LF bytes that end records, written
   to ends[] in order. Returns how many. `st` is the scanner's state, kept between chunks:
   st[0] in_quote, st[1] pending_quote, st[2] field_start, st[3] pending_lf (the last record
   ended with CR, so an LF right after it is the same break and is skipped). */
int64_t formats_record_ends(const uint8_t *p, int64_t n, int64_t delim, int64_t quoted,
                            int64_t *st, int64_t *ends) {
    int in_quote = st[0] != 0;
    int pending = st[1] != 0;
    int field_start = st[2] != 0;
    int pending_lf = st[3] != 0;
    int64_t count = 0;
    for (int64_t i = 0; i < n; i++) {
        /* Runs that change nothing: ordinary bytes outside quotes (only field_start clears), and
           bytes inside quotes that are not a quote. */
        if (!pending_lf && !pending) {
            if (in_quote) {
                int64_t j = i;
                while (j < n && p[j] != 34) j++;
                i = j;
            } else {
                int64_t j = i;
                while (j < n) {
                    uint8_t b = p[j];
                    if (b == 34 || b == 13 || b == 10 || b == delim) break;
                    j++;
                }
                if (j > i) field_start = 0;
                i = j;
            }
            if (i >= n) break;
        }
        int c = p[i];
        if (pending_lf) {
            pending_lf = 0;
            if (c == 10) continue;
        }
        if (pending) {
            pending = 0;
            if (c == 34) continue;
            in_quote = 0;
        }
        if (in_quote) {
            if (c == 34) pending = 1;
            continue;
        }
        if (c == 34 && field_start && quoted) {
            in_quote = 1;
            field_start = 0;
            continue;
        }
        if (c == delim) {
            field_start = 1;
            continue;
        }
        if (c == 13 || c == 10) {
            field_start = 1;
            ends[count++] = i;
            if (c == 13) pending_lf = 1;
            continue;
        }
        field_start = 0;
    }
    st[0] = in_quote;
    st[1] = pending;
    st[2] = field_start;
    st[3] = pending_lf;
    return count;
}
