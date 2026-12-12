/* Byte scans for the formats package: the native kernels of scan.loam.
   Each one answers what the Loam loop it replaces answers, byte for byte. */
#include <stdint.h>
#include <string.h>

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

/* The first index in [from, n) holding byte c, or n when there is none. */
static inline int64_t formats_next(const uint8_t *hay, int64_t from, int64_t n, uint8_t c) {
    if (from >= n) return n;
    const uint8_t *p = memchr(hay + from, c, (size_t)(n - from));
    return p ? (int64_t)(p - hay) : n;
}

/* Every start in hay[0..n) where needle[0..m) occurs, ASCII case ignored, written to out[] in
   order; returns how many. A start i is a hit when i + m <= n. The scan jumps between the
   candidate bytes of the needle's first letter (both cases) with memchr, so a needle that is
   rare in the text costs one fast pass. `out` must hold n entries. */
int64_t formats_find_all_fold(const uint8_t *hay, int64_t n, const uint8_t *needle, int64_t m,
                              int64_t *out) {
    if (m <= 0 || m > n) return 0;
    uint8_t lo = formats_fold(needle[0]);
    uint8_t up = (lo >= 'a' && lo <= 'z') ? (uint8_t)(lo - 32) : lo;
    int folds = up != lo;
    int64_t last = n - m + 1; /* a start must be below last */
    int64_t count = 0;
    /* The next candidate of each case: the first at or after the scan point, or n. Each is only
       searched again once the scan has passed it, so no byte is searched twice. */
    int64_t at_lo = formats_next(hay, 0, n, lo);
    int64_t at_up = folds ? formats_next(hay, 0, n, up) : n;
    for (;;) {
        int64_t i = at_lo < at_up ? at_lo : at_up;
        if (i >= last) break;
        int64_t k = 1;
        while (k < m && formats_fold(hay[i + k]) == formats_fold(needle[k])) k++;
        if (k == m) out[count++] = i;
        if (at_lo == i) at_lo = formats_next(hay, i + 1, n, lo);
        if (at_up == i) at_up = folds ? formats_next(hay, i + 1, n, up) : n;
    }
    return count;
}

/* The first index in [j, n) whose byte is a quote, CR or LF; n when there is none. Outside
   quotes a delimiter changes only field_start, and the callers read that from the run's last
   byte, so the run passes over delimiters. Eight bytes are tested at a time: a word with no
   stop byte is passed over whole, and the bytes of a word that has one are tested one by one. */
static inline int64_t formats_skip_plain(const uint8_t *p, int64_t j, int64_t n) {
    const uint64_t ones = 0x0101010101010101ULL;
    const uint64_t highs = 0x8080808080808080ULL;
    const uint64_t quote = ones * 34, cr = ones * 13, lf = ones * 10;
    while (j + 8 <= n) {
        uint64_t w;
        memcpy(&w, p + j, 8);
        uint64_t a = w ^ quote, b = w ^ cr, c = w ^ lf;
        uint64_t zero = ((a - ones) & ~a) | ((b - ones) & ~b) | ((c - ones) & ~c);
        if (zero & highs) break;
        j += 8;
    }
    while (j < n) {
        uint8_t b = p[j];
        if (b == 34 || b == 13 || b == 10) break;
        j++;
    }
    return j;
}

/* The first index in [j, n) holding a quote, or n when there is none. */
static inline int64_t formats_skip_quote(const uint8_t *p, int64_t j, int64_t n) {
    const uint64_t ones = 0x0101010101010101ULL;
    const uint64_t highs = 0x8080808080808080ULL;
    const uint64_t quote = ones * 34;
    while (j + 8 <= n) {
        uint64_t w;
        memcpy(&w, p + j, 8);
        uint64_t a = w ^ quote;
        if (((a - ones) & ~a) & highs) break;
        j += 8;
    }
    while (j < n && p[j] != 34) j++;
    return j;
}

/* The fields of one record p[from..to) (its bytes, without the terminator), as csv.loam's
   `fields_of` splits them: field k is out[2k]..out[2k+1], quotes included. At most `max`
   fields are written; returns how many were. A record always has at least one field. It
   follows scan_byte exactly, so a NUL splits fields when delim is 0, as it does there. */
int64_t formats_field_bounds(const uint8_t *p, int64_t from, int64_t to, int64_t delim,
                             int64_t quoted, int64_t max, int64_t *out) {
    if (max <= 0) return 0;
    int in_quote = 0, pending = 0, field_start = 1;
    int64_t count = 0, start = from;
    for (int64_t i = from; i < to; i++) {
        uint8_t c = p[i];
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
        if ((int64_t)c == delim) {
            out[2 * count] = start;
            out[2 * count + 1] = i;
            count++;
            if (count == max) return count;
            start = i + 1;
            field_start = 1;
            continue;
        }
        field_start = c == 13 || c == 10;
    }
    out[2 * count] = start;
    out[2 * count + 1] = to;
    return count + 1;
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
                i = formats_skip_quote(p + from, i, n);
            } else {
                int64_t j = formats_skip_plain(p + from, i, n);
                if (j > i) field_start = (p[from + j - 1] == delim);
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
                i = formats_skip_quote(p, i, n);
            } else {
                int64_t j = formats_skip_plain(p, i, n);
                if (j > i) field_start = (p[j - 1] == delim);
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

/* One chunk of a file, for a search over its records: the records that end inside
   p[0..n), and the needle's hits. `st` is the record scanner's state (it starts fresh at a
   record start), `ends` and `hits` are scratch of n entries each, and `row_start` and
   `row_end` hold the byte span of each record, in order. A record ends at a CR or LF outside
   quotes; a CR LF pair is one break; the last record of the file (no break) ends at n when
   `at_end`. A CR at n - 1 whose LF is not in the chunk is left for the next chunk.
   `out` gets the record count (out[0]) and the bytes the records cover (out[1]).
   The records that hold the needle wholly (a hit inside one record's span) are written to
   `matched` as record numbers, in order; the count of them is returned. Returns the
   same as the Loam chunk pass (`chunk_rows_loam` in formats' scan.loam). */
int64_t formats_chunk_rows(const uint8_t *p, int64_t n, int64_t at_end, int64_t delim,
                           int64_t quoted, int64_t *st, int64_t *ends, int64_t *row_start,
                           int64_t *row_end, const uint8_t *needle, int64_t m, int64_t *matched,
                           int64_t *out) {
    st[0] = 0;
    st[1] = 0;
    st[2] = 1;
    st[3] = 0;
    int64_t breaks = formats_record_ends(p, n, delim, quoted, st, ends);
    int64_t count = 0;
    int64_t start = 0;
    int64_t covered = 0;
    for (int64_t j = 0; j < breaks; j++) {
        int64_t at = ends[j];
        int64_t next = at + 1;
        if (p[at] == 13) {
            if (next < n) {
                if (p[next] == 10) next++;
            } else if (!at_end) {
                break;
            }
        }
        row_start[count] = start;
        row_end[count] = at;
        count++;
        start = next;
        covered = next;
    }
    if (at_end && start < n) {
        row_start[count] = start;
        row_end[count] = n;
        count++;
        covered = n;
    }
    out[0] = count;
    out[1] = covered;
    /* The hits reuse `ends`, which the breaks no longer need. */
    int64_t hits = formats_find_all_fold(p, covered, needle, m, ends);
    int64_t found = 0;
    int64_t r = 0;
    int64_t last = -1;
    for (int64_t h = 0; h < hits; h++) {
        int64_t at = ends[h];
        while (r < count && row_end[r] <= at) r++;
        if (r >= count) break;
        if (row_start[r] > at) continue;
        if (at + m > row_end[r]) continue;
        if (r == last) continue;
        last = r;
        matched[found++] = r;
    }
    return found;
}

/* A batch of record-aligned segments of one file, searched for a needle on several threads.
   Each segment starts at a record start and ends at the next one (or at the end of the file),
   so its records are the chunk pass's records and each segment runs the chunk pass on its own
   bytes. The segments are dealt to the threads in turn. Segment k writes the records of its
   matches, numbered from its first record, to matched[seg_out[k] ...] and their count to
   seg_found[k]. The buffers are kept between calls, so a batch allocates nothing; one caller
   at a time (the UI thread). Returns the number of matches, or -1 when a file cannot be read,
   a record is longer than the chunk, or a segment's records are not the ones it was given
   (seg_rows). */

#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#define FORMATS_SEEK(f, pos) _fseeki64((f), (long long)(pos), SEEK_SET)
#else
#include <pthread.h>
#include <sys/types.h>
#define FORMATS_SEEK(f, pos) fseeko((f), (off_t)(pos), SEEK_SET)
#endif

#define FORMATS_SEG_CHUNK (131072)
#define FORMATS_SEG_THREADS_MAX (16)

typedef struct {
    int64_t *ends, *row_start, *row_end, *matched_chunk;
    uint8_t *bytes;
} formats_seg_buffers;

static formats_seg_buffers formats_seg_pool[FORMATS_SEG_THREADS_MAX];

typedef struct {
    const char *path;
    const int64_t *seg_start, *seg_end, *seg_rows, *seg_out;
    int64_t segs, first, step;
    const uint8_t *needle;
    int64_t m, delim, quoted;
    int64_t *matched, *seg_found;
    int64_t slot;
    int failed;
} formats_seg_job;

/* The buffers of pool slot `slot`, allocated the first time they are needed. */
static int formats_seg_buffers_ready(int64_t slot) {
    formats_seg_buffers *b = &formats_seg_pool[slot];
    if (b->bytes) return 1;
    b->ends = malloc(sizeof(int64_t) * FORMATS_SEG_CHUNK);
    b->row_start = malloc(sizeof(int64_t) * FORMATS_SEG_CHUNK);
    b->row_end = malloc(sizeof(int64_t) * FORMATS_SEG_CHUNK);
    b->matched_chunk = malloc(sizeof(int64_t) * FORMATS_SEG_CHUNK);
    b->bytes = malloc(FORMATS_SEG_CHUNK);
    if (!b->ends || !b->row_start || !b->row_end || !b->matched_chunk || !b->bytes) {
        free(b->ends); free(b->row_start); free(b->row_end); free(b->matched_chunk); free(b->bytes);
        b->ends = b->row_start = b->row_end = b->matched_chunk = NULL;
        b->bytes = NULL;
        return 0;
    }
    return 1;
}

/* Run the segments this job owns (first, first + step, ...). Returns 0, or -1 on failure. */
static int formats_run_segments(formats_seg_job *job) {
    if (!formats_seg_buffers_ready(job->slot)) return -1;
    formats_seg_buffers *b = &formats_seg_pool[job->slot];
    FILE *f = fopen(job->path, "rb");
    if (!f) return -1;
    int rc = 0;
    for (int64_t k = job->first; k < job->segs && rc == 0; k += job->step) {
        int64_t at = job->seg_start[k];
        int64_t end = job->seg_end[k];
        int64_t found = 0;
        int64_t rows = 0;
        while (at < end) {
            int64_t want = end - at < FORMATS_SEG_CHUNK ? end - at : FORMATS_SEG_CHUNK;
            if (FORMATS_SEEK(f, at) != 0) { rc = -1; break; }
            size_t got = fread(b->bytes, 1, (size_t)want, f);
            if (got == 0) { rc = -1; break; }
            int64_t n = (int64_t)got;
            int64_t at_end = at + n >= end;
            int64_t out[2];
            int64_t st[4];
            int64_t hits = formats_chunk_rows(b->bytes, n, at_end, job->delim, job->quoted, st,
                                              b->ends, b->row_start, b->row_end, job->needle, job->m,
                                              b->matched_chunk, out);
            int64_t records = out[0];
            int64_t covered = out[1];
            if (records == 0) { rc = -1; break; } /* a record longer than the chunk */
            for (int64_t j = 0; j < hits; j++) {
                job->matched[job->seg_out[k] + found + j] = rows + b->matched_chunk[j];
            }
            found += hits;
            rows += records;
            at += covered;
            if (at_end && at < end) { rc = -1; break; }
        }
        if (rc == 0 && rows != job->seg_rows[k]) rc = -1;
        job->seg_found[k] = found;
    }
    fclose(f);
    return rc;
}

#ifdef _WIN32
typedef HANDLE formats_thread;
static DWORD WINAPI formats_seg_thread(LPVOID arg) {
    formats_seg_job *job = (formats_seg_job *)arg;
    job->failed = formats_run_segments(job) != 0;
    return 0;
}
static int formats_thread_start(formats_thread *h, formats_seg_job *job) {
    *h = CreateThread(NULL, 0, formats_seg_thread, job, 0, NULL);
    return *h != NULL;
}
static void formats_thread_join(formats_thread h) {
    WaitForSingleObject(h, INFINITE);
    CloseHandle(h);
}
#else
typedef pthread_t formats_thread;
static void *formats_seg_thread(void *arg) {
    formats_seg_job *job = (formats_seg_job *)arg;
    job->failed = formats_run_segments(job) != 0;
    return NULL;
}
static int formats_thread_start(formats_thread *h, formats_seg_job *job) {
    return pthread_create(h, NULL, formats_seg_thread, job) == 0;
}
static void formats_thread_join(formats_thread h) {
    pthread_join(h, NULL);
}
#endif

int64_t formats_search_batch(const char *path, const int64_t *seg_start, const int64_t *seg_end,
                             const int64_t *seg_rows, const int64_t *seg_out, int64_t segs,
                             const uint8_t *needle, int64_t m, int64_t delim, int64_t quoted,
                             int64_t *matched, int64_t *seg_found, int64_t threads) {
    if (segs <= 0) return 0;
    if (threads < 1) threads = 1;
    if (threads > FORMATS_SEG_THREADS_MAX) threads = FORMATS_SEG_THREADS_MAX;
    if (threads > segs) threads = segs;
    formats_seg_job jobs[FORMATS_SEG_THREADS_MAX];
    for (int64_t t = 0; t < threads; t++) {
        jobs[t].path = path;
        jobs[t].seg_start = seg_start;
        jobs[t].seg_end = seg_end;
        jobs[t].seg_rows = seg_rows;
        jobs[t].seg_out = seg_out;
        jobs[t].segs = segs;
        jobs[t].first = t;
        jobs[t].step = threads;
        jobs[t].needle = needle;
        jobs[t].m = m;
        jobs[t].delim = delim;
        jobs[t].quoted = quoted;
        jobs[t].matched = matched;
        jobs[t].seg_found = seg_found;
        jobs[t].slot = t;
        jobs[t].failed = 0;
    }
    /* One thread per share; the calling thread takes the first share. A share whose thread
       could not start is not searched, so the batch fails. Every started thread is joined
       before the call returns. */
    formats_thread tids[FORMATS_SEG_THREADS_MAX];
    int started[FORMATS_SEG_THREADS_MAX];
    int failed = 0;
    for (int64_t t = 0; t < threads; t++) started[t] = 0;
    for (int64_t t = 1; t < threads; t++) {
        if (formats_thread_start(&tids[t], &jobs[t])) {
            started[t] = 1;
        } else {
            failed = 1;
        }
    }
    if (!failed) failed = formats_run_segments(&jobs[0]) != 0;
    for (int64_t t = 1; t < threads; t++) {
        if (started[t]) {
            formats_thread_join(tids[t]);
            if (jobs[t].failed) failed = 1;
        }
    }
    if (failed) return -1;
    int64_t total = 0;
    for (int64_t k = 0; k < segs; k++) total += seg_found[k];
    return total;
}
