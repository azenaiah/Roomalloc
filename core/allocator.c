#include "internal.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t seats;
    uint32_t score;
    uint32_t mask;
} SubsetState;

// Algorithm: Constant-time O(1) comparator ordering ExamSections by seat_count DESC, then priority_score DESC.
static int cmp_section_desc(const ExamSection* a, const ExamSection* b, CmpCtx* ctx) {
    if (ctx) ctx->comparisons++;
    if (a->seat_count != b->seat_count) {
        return (a->seat_count > b->seat_count) ? -1 : 1;
    }
    if (a->priority_score != b->priority_score) {
        return (a->priority_score > b->priority_score) ? -1 : 1;
    }
    return 0;
}

// Algorithm: Top-down recursive Merge Sort ordering candidate sections descending in Theta(n log n) time and O(n) space.
static void merge_sort_sections_desc(ExamSection* arr, ExamSection* tmp, size_t n, CmpCtx* ctx) {
    if (n < 2) return;
    size_t mid = n / 2;
    merge_sort_sections_desc(arr, tmp, mid, ctx);
    merge_sort_sections_desc(arr + mid, tmp + mid, n - mid, ctx);

    size_t i = 0;
    size_t j = mid;
    size_t k = 0;
    while (i < mid && j < n) {
        if (cmp_section_desc(&arr[i], &arr[j], ctx) <= 0) {
            tmp[k++] = arr[i++];
        } else {
            tmp[k++] = arr[j++];
        }
        if (ctx) ctx->swaps++;
    }
    while (i < mid) {
        tmp[k++] = arr[i++];
        if (ctx) ctx->swaps++;
    }
    while (j < n) {
        tmp[k++] = arr[j++];
        if (ctx) ctx->swaps++;
    }
    memcpy(arr, tmp, n * sizeof(ExamSection));
}

// Algorithm: Constant-time O(1) comparator ordering SubsetStates by seats ASC, then score ASC so upper-bound search selects max score on ties.
static int cmp_subset_asc(const SubsetState* a, const SubsetState* b, CmpCtx* ctx) {
    if (ctx) ctx->comparisons++;
    if (a->seats != b->seats) {
        return (a->seats < b->seats) ? -1 : 1;
    }
    if (a->score != b->score) {
        return (a->score < b->score) ? -1 : 1;
    }
    return 0;
}

// Algorithm: Top-down recursive Merge Sort ordering right-half subset sums in Theta(k log k) time where k <= 2^(n/2).
static void merge_sort_subsets(SubsetState* arr, SubsetState* tmp, size_t n, CmpCtx* ctx) {
    if (n < 2) return;
    size_t mid = n / 2;
    merge_sort_subsets(arr, tmp, mid, ctx);
    merge_sort_subsets(arr + mid, tmp + mid, n - mid, ctx);

    size_t i = 0;
    size_t j = mid;
    size_t k = 0;
    while (i < mid && j < n) {
        if (cmp_subset_asc(&arr[i], &arr[j], ctx) <= 0) {
            tmp[k++] = arr[i++];
        } else {
            tmp[k++] = arr[j++];
        }
        if (ctx) ctx->swaps++;
    }
    while (i < mid) {
        tmp[k++] = arr[i++];
        if (ctx) ctx->swaps++;
    }
    while (j < n) {
        tmp[k++] = arr[j++];
        if (ctx) ctx->swaps++;
    }
    memcpy(arr, tmp, n * sizeof(SubsetState));
}

// Algorithm: Recursive Divide-and-Conquer subset enumeration with capacity pruning generating all feasible subsets in O(2^len) time.
static void enumerate_subsets_rec(const ExamSection* cand, size_t offset, size_t pos, size_t len,
                                  uint32_t room_capacity, uint32_t cur_seats, uint32_t cur_score,
                                  uint32_t cur_mask, SubsetState* out, size_t* out_len, CmpCtx* ctx) {
    if (pos == len) {
        out[*out_len].seats = cur_seats;
        out[*out_len].score = cur_score;
        out[*out_len].mask = cur_mask;
        (*out_len)++;
        return;
    }

    enumerate_subsets_rec(cand, offset, pos + 1, len, room_capacity,
                          cur_seats, cur_score, cur_mask, out, out_len, ctx);

    uint32_t next_seats = cur_seats + cand[offset + pos].seat_count;
    if (ctx) ctx->comparisons++;
    if (next_seats <= room_capacity) {
        enumerate_subsets_rec(cand, offset, pos + 1, len, room_capacity,
                              next_seats, cur_score + cand[offset + pos].priority_score,
                              cur_mask | (1U << pos), out, out_len, ctx);
    }
}

// Algorithm: Greedy Largest-Fit-First heuristic sorting candidates descending in O(n log n) time and packing sections sequentially in O(n) time.
static bool build_room_greedy(ExamSection* cand, size_t n, uint32_t room_capacity, RoomPlan* plan, CmpCtx* ctx) {
    size_t bytes = n * sizeof(ExamSection);
    ExamSection* tmp = malloc(bytes);
    if (!tmp) return false;
    if (ctx) ctx->aux_bytes += bytes;

    merge_sort_sections_desc(cand, tmp, n, ctx);
    free(tmp);

    uint32_t used = 0;
    uint32_t total_score = 0;
    size_t packed = 0;

    for (size_t i = 0; i < n && packed < MAX_ROOM_SECTIONS; i++) {
        if (ctx) ctx->comparisons++;
        if (used + cand[i].seat_count <= room_capacity) {
            plan->sections[packed++] = cand[i];
            used += cand[i].seat_count;
            total_score += cand[i].priority_score;
        }
    }

    plan->count = packed;
    plan->room_capacity = room_capacity;
    plan->seats_used = used;
    plan->seats_wasted = room_capacity - used;
    plan->total_score = total_score;
    return true;
}

// Algorithm: Exact Meet-in-the-Middle Divide-and-Conquer splitting candidates into two halves, sorting right subsets, and binary searching complements in O(n * 2^(n/2)) time.
static bool build_room_dnc(const ExamSection* cand, size_t n, uint32_t room_capacity, RoomPlan* plan, CmpCtx* ctx) {
    // Cap at MAX_ROOM_SECTIONS (32) so m <= 32 guarantees every combined subset fits without scanning
    size_t m = (n > MAX_ROOM_SECTIONS) ? MAX_ROOM_SECTIONS : n;
    size_t left_n = m / 2;
    size_t right_n = m - left_n;

    size_t max_left = (size_t)1U << left_n;
    size_t max_right = (size_t)1U << right_n;
    size_t bytes = (max_left + 2 * max_right) * sizeof(SubsetState);

    SubsetState* left_states = malloc(max_left * sizeof(SubsetState));
    SubsetState* right_states = malloc(max_right * sizeof(SubsetState));
    SubsetState* right_tmp = malloc(max_right * sizeof(SubsetState));
    if (!left_states || !right_states || !right_tmp) {
        free(left_states);
        free(right_states);
        free(right_tmp);
        return false;
    }
    if (ctx) ctx->aux_bytes += bytes;

    // 1. Divide & Conquer: recursively enumerate subset sums in left and right halves
    size_t left_len = 0, right_len = 0;
    enumerate_subsets_rec(cand, 0, 0, left_n, room_capacity, 0, 0, 0, left_states, &left_len, ctx);
    enumerate_subsets_rec(cand, left_n, 0, right_n, room_capacity, 0, 0, 0, right_states, &right_len, ctx);

    // 2. Sort right half in O((n/2) * 2^(n/2))
    merge_sort_subsets(right_states, right_tmp, right_len, ctx);

    // 3. Combine: O(log(2^(n/2))) binary search per left subset -> O(n * 2^(n/2)) total
    uint32_t best_seats = 0;
    uint32_t best_score = 0;
    uint32_t best_lmask = 0;
    uint32_t best_rmask = 0;

    for (size_t i = 0; i < left_len; i++) {
        uint32_t rem = room_capacity - left_states[i].seats;
        size_t lo = 0, hi = right_len;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (ctx) ctx->comparisons++;
            if (right_states[mid].seats <= rem) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo == 0) continue;

        size_t idx = lo - 1;
        uint32_t tot_seats = left_states[i].seats + right_states[idx].seats;
        uint32_t tot_score = left_states[i].score + right_states[idx].score;

        if (tot_seats > best_seats || (tot_seats == best_seats && tot_score > best_score)) {
            best_seats = tot_seats;
            best_score = tot_score;
            best_lmask = left_states[i].mask;
            best_rmask = right_states[idx].mask;
        }
    }

    size_t packed = 0;
    for (size_t i = 0; i < left_n; i++) {
        if (best_lmask & (1U << i)) {
            plan->sections[packed++] = cand[i];
        }
    }
    for (size_t j = 0; j < right_n; j++) {
        if (best_rmask & (1U << j)) {
            plan->sections[packed++] = cand[left_n + j];
        }
    }

    plan->count = packed;
    plan->room_capacity = room_capacity;
    plan->seats_used = best_seats;
    plan->seats_wasted = room_capacity - best_seats;
    plan->total_score = best_score;

    free(left_states);
    free(right_states);
    free(right_tmp);
    return true;
}

// Algorithm: Filters eligible sections for timeslot_id in O(N), invokes Greedy or DnC room planner, and optionally commits removals.
static bool allocate_room_internal(ExamEngine* eng, uint8_t timeslot_id, uint32_t room_capacity,
                                   bool commit_removal, bool use_dnc, RoomPlan* out_plan, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || !out_plan || room_capacity == 0 || eng->count == 0) return false;
    clock_t start = clock();

    ExamSection* cand = malloc(eng->count * sizeof(ExamSection));
    if (!cand) return false;

    size_t n = 0;
    for (size_t i = 0; i < eng->count; i++) {
        if (eng->sections[i].timeslot_id == timeslot_id &&
            eng->sections[i].seat_count <= room_capacity) {
            cand[n++] = eng->sections[i];
        }
    }

    if (n == 0) {
        free(cand);
        return false;
    }

    memset(out_plan, 0, sizeof(*out_plan));
    bool ok = use_dnc
        ? build_room_dnc(cand, n, room_capacity, out_plan, ctx)
        : build_room_greedy(cand, n, room_capacity, out_plan, ctx);

    if (ok && commit_removal) {
        for (size_t i = 0; i < out_plan->count; i++) {
            engine_remove_section(eng, out_plan->sections[i].course_id, NULL);
        }
    }

    free(cand);
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return ok;
}

// Algorithm: Public entry point assigning exam sections to a room using the O(n log n) Greedy heuristic.
bool engine_allocate_room_greedy(ExamEngine* eng, uint8_t timeslot_id, uint32_t room_capacity,
                                 bool commit_removal, RoomPlan* out_plan, CmpCtx* ctx) {
    return allocate_room_internal(eng, timeslot_id, room_capacity, commit_removal, false, out_plan, ctx);
}

// Algorithm: Public entry point assigning exam sections to a room using exact O(n * 2^(n/2)) Meet-in-the-Middle Divide-and-Conquer.
bool engine_allocate_room_dnc(ExamEngine* eng, uint8_t timeslot_id, uint32_t room_capacity,
                              bool commit_removal, RoomPlan* out_plan, CmpCtx* ctx) {
    return allocate_room_internal(eng, timeslot_id, room_capacity, commit_removal, true, out_plan, ctx);
}