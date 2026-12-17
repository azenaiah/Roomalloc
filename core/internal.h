#ifndef INTERNAL_H
#define INTERNAL_H

#include "engine.h"
#include <time.h>

typedef enum {
    SLOT_EMPTY,
    SLOT_OCCUPIED,
    SLOT_TOMBSTONE
} SlotState;

typedef struct {
    ExamSection data;
    size_t array_idx;
    SlotState state;
} HashSlot;

struct ExamEngine {
    ExamSection* sections;
    size_t count;
    size_t capacity;
    bool is_sorted_by_seats;

    HashSlot* hash_table;
    size_t table_size;
    size_t table_occupied;
    size_t table_tombstones;
    bool auto_rehash;
};

// Algorithm: Constant-time O(1) zero-initialization of all CmpCtx instrumentation counters.
static inline void ctx_reset(CmpCtx* ctx) {
    if (!ctx) return;
    ctx->comparisons = 0;
    ctx->swaps = 0;
    ctx->probes = 0;
    ctx->aux_bytes = 0;
    ctx->elapsed_ms = 0.0;
}

// Algorithm: Constant-time O(1) conversion of elapsed clock() ticks since start into milliseconds.
static inline double elapsed_ms_since(clock_t start) {
    return ((double)(clock() - start) * 1000.0) / (double)CLOCKS_PER_SEC;
}

// Algorithm: Constant-time O(1) lexicographic comparator ordering sections by seat_count ASC, then course_id ASC.
static inline int cmp_section_seats(const ExamSection* a, const ExamSection* b, CmpCtx* ctx) {
    if (ctx) ctx->comparisons++;
    if (a->seat_count != b->seat_count) {
        return (a->seat_count < b->seat_count) ? -1 : 1;
    }
    if (a->course_id != b->course_id) {
        return (a->course_id < b->course_id) ? -1 : 1;
    }
    return 0;
}

// Internal cross-module entry points
void internal_quick_sort(ExamSection* arr, size_t n, CmpCtx* ctx);
bool ht_init(ExamEngine* eng, size_t min_capacity);
void ht_free(ExamEngine* eng);
bool ht_insert(ExamEngine* eng, ExamSection sec, size_t array_idx, CmpCtx* ctx);
int ht_find_slot(const ExamEngine* eng, uint32_t course_id, CmpCtx* ctx);
bool ht_remove(ExamEngine* eng, uint32_t course_id, size_t* out_array_idx, CmpCtx* ctx);
void ht_update_index(ExamEngine* eng, uint32_t course_id, size_t new_array_idx);
void ht_sync_indices(ExamEngine* eng);

#endif