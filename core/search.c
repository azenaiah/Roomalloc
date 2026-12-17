#include "internal.h"

// Algorithm: Computes floor(log2(n)) via iterative right shifts in O(log n) time.
static uint64_t ilog2_floor(size_t n) {
    uint64_t lg = 0;
    while (n > 1) {
        n >>= 1;
        lg++;
    }
    return (lg == 0) ? 1 : lg;
}

// Algorithm: Constant-time O(log n) cost-model decision rule comparing linear batch cost q*(n/2) against sort+binary cost n*log2(n) + q*log2(n).
SearchMode search_decide(size_t n, size_t query_count, bool is_sorted) {
    if (n <= 16 || query_count == 0) {
        return SEARCH_LINEAR;
    }
    if (is_sorted) {
        return SEARCH_BINARY;
    }

    uint64_t log_n = ilog2_floor(n);
    uint64_t linear_est = (uint64_t)query_count * ((uint64_t)n / 2U);
    uint64_t sort_and_bin_est = (uint64_t)n * log_n + (uint64_t)query_count * log_n;
    return (sort_and_bin_est < linear_est) ? SEARCH_BINARY : SEARCH_LINEAR;
}

// Algorithm: Sequential Linear Search returning the first index within [target-tolerance, target+tolerance]; Omega(1) best, Theta(n) average, O(n) worst.
static int linear_search_internal(const ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx) {
    uint32_t lo_seat = (target_seats > tolerance) ? (uint32_t)(target_seats - tolerance) : 0U;
    uint32_t hi_seat = (uint32_t)target_seats + (uint32_t)tolerance;

    for (size_t i = 0; i < eng->count; i++) {
        if (ctx) ctx->comparisons++;
        uint32_t s = eng->sections[i].seat_count;
        if (s >= lo_seat && s <= hi_seat) {
            return (int)i;
        }
    }
    return -1;
}

// Algorithm: Lower-bound Binary Search on a sorted array locating the first index >= lo_seat and checking <= hi_seat; O(log n) worst, Omega(1) single-element.
static int binary_search_internal(const ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx) {
    uint32_t lo_seat = (target_seats > tolerance) ? (uint32_t)(target_seats - tolerance) : 0U;
    uint32_t hi_seat = (uint32_t)target_seats + (uint32_t)tolerance;

    size_t lo = 0;
    size_t hi = eng->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (ctx) ctx->comparisons++;
        if (eng->sections[mid].seat_count < lo_seat) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }

    if (lo < eng->count) {
        if (ctx) ctx->comparisons++;
        if (eng->sections[lo].seat_count <= hi_seat) {
            return (int)lo;
        }
    }
    return -1;
}

// Algorithm: Public instrumented Linear Search handling empty, single, duplicate, and missing-key edge cases in O(n) worst-case time.
int engine_search_linear(const ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || eng->count == 0) return -1;
    clock_t start = clock();
    int idx = linear_search_internal(eng, target_seats, tolerance, ctx);
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return idx;
}

// Algorithm: Public instrumented Binary Search enforcing the sorted precondition guard before lower-bound O(log n) search.
int engine_search_binary(const ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || eng->count == 0 || !eng->is_sorted_by_seats) return -1;
    clock_t start = clock();
    int idx = binary_search_internal(eng, target_seats, tolerance, ctx);
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return idx;
}

// Algorithm: Single-query adaptive search invoking search_decide to dispatch between O(log n) Binary Search and O(n) Linear Search.
int engine_find_section_by_seats(ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || eng->count == 0) return -1;
    clock_t start = clock();

    SearchMode mode = search_decide(eng->count, 1, eng->is_sorted_by_seats);
    int idx = (mode == SEARCH_BINARY && eng->is_sorted_by_seats)
        ? binary_search_internal(eng, target_seats, tolerance, ctx)
        : linear_search_internal(eng, target_seats, tolerance, ctx);

    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return idx;
}

// Algorithm: Adaptive batch search using search_decide to choose either q Linear Searches O(q*n) or Quick Sort + q Binary Searches O((n + q) log n).
size_t engine_find_sections_batch(ExamEngine* eng, const uint16_t* targets, size_t query_count,
                                  uint16_t tolerance, int* out_indices, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || !targets || query_count == 0) return 0;

    clock_t start = clock();
    if (eng->count == 0) {
        if (out_indices) {
            for (size_t q = 0; q < query_count; q++) {
                out_indices[q] = -1;
            }
        }
        if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
        return 0;
    }

    SearchMode mode = search_decide(eng->count, query_count, eng->is_sorted_by_seats);
    bool did_sort = false;

    if (mode == SEARCH_BINARY && !eng->is_sorted_by_seats) {
        internal_quick_sort(eng->sections, eng->count, ctx);
        eng->is_sorted_by_seats = true;
        did_sort = true;
    }

    size_t hits = 0;
    for (size_t q = 0; q < query_count; q++) {
        int idx = (mode == SEARCH_BINARY)
            ? binary_search_internal(eng, targets[q], tolerance, ctx)
            : linear_search_internal(eng, targets[q], tolerance, ctx);
        if (out_indices) {
            out_indices[q] = idx;
        }
        if (idx >= 0) {
            hits++;
        }
    }

    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    if (did_sort) {
        ht_sync_indices(eng);
    }
    return hits;
}