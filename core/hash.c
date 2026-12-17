#include "internal.h"
#include <stdlib.h>

// Algorithm: Computes the smallest power of two >= max(n, 16) via bit-shift doubling in O(log n) time.
static size_t next_power_of_two(size_t n) {
    size_t p = 16;
    while (p < n) p <<= 1;
    return p;
}

// Algorithm: Murmur3 32-bit finalizer avalanche hash mapping course_id uniformly in O(1) time.
static uint32_t hash_course_id(uint32_t x) {
    x ^= x >> 16;
    x *= 0x85ebca6bU;
    x ^= x >> 13;
    x *= 0xc2b2ae35U;
    x ^= x >> 16;
    return x;
}

// Algorithm: Allocates a zero-initialized power-of-two open-addressing hash table in O(m) time.
bool ht_init(ExamEngine* eng, size_t min_capacity) {
    size_t sz = next_power_of_two(min_capacity);
    eng->hash_table = calloc(sz, sizeof(HashSlot));
    if (!eng->hash_table) return false;
    eng->table_size = sz;
    eng->table_occupied = 0;
    eng->table_tombstones = 0;
    return true;
}

// Algorithm: Frees the hash table buffer and resets table metadata counters in O(1) time.
void ht_free(ExamEngine* eng) {
    if (!eng) return;
    free(eng->hash_table);
    eng->hash_table = NULL;
    eng->table_size = 0;
    eng->table_occupied = 0;
    eng->table_tombstones = 0;
}

// Algorithm: Rebuilds the hash table to new_size by reinserting all active entries via linear probing and purging tombstones in O(m) time.
static bool ht_rehash(ExamEngine* eng, size_t new_size) {
    HashSlot* next_tbl = calloc(new_size, sizeof(HashSlot));
    if (!next_tbl) return false;

    size_t mask = new_size - 1;
    for (size_t i = 0; i < eng->table_size; i++) {
        if (eng->hash_table[i].state != SLOT_OCCUPIED) continue;
        size_t idx = (size_t)hash_course_id(eng->hash_table[i].data.course_id) & mask;
        while (next_tbl[idx].state == SLOT_OCCUPIED) {
            idx = (idx + 1) & mask;
        }
        next_tbl[idx] = eng->hash_table[i];
    }

    free(eng->hash_table);
    eng->hash_table = next_tbl;
    eng->table_size = new_size;
    eng->table_tombstones = 0;
    return true;
}

// Algorithm: Open-addressing linear probe search stepping across tombstones and stopping on EMPTY or full cycle; O(1/(1-a)) average, O(m) worst case.
int ht_find_slot(const ExamEngine* eng, uint32_t course_id, CmpCtx* ctx) {
    if (!eng || !eng->hash_table || eng->table_size == 0) return -1;

    size_t mask = eng->table_size - 1;
    size_t idx = (size_t)hash_course_id(course_id) & mask;

    for (size_t step = 0; step < eng->table_size; step++) {
        if (ctx) ctx->probes++;
        const HashSlot* slot = &eng->hash_table[idx];
        if (slot->state == SLOT_EMPTY) {
            return -1;
        }
        if (slot->state == SLOT_OCCUPIED && slot->data.course_id == course_id) {
            return (int)idx;
        }
        idx = (idx + 1) & mask;
    }
    return -1;
}

// Algorithm: Linear-probing insertion with optional auto-rehash at 0.70 effective load and tombstone reuse; O(1/(1-a)) average, O(m) worst case.
bool ht_insert(ExamEngine* eng, ExamSection sec, size_t array_idx, CmpCtx* ctx) {
    if (!eng || !eng->hash_table || eng->table_size == 0) return false;

    if (eng->auto_rehash) {
        if ((eng->table_occupied + eng->table_tombstones + 1) * 10 >= eng->table_size * 7) {
            size_t next_size = (eng->table_occupied * 10 >= eng->table_size * 5)
                ? (eng->table_size * 2)
                : eng->table_size;
            if (!ht_rehash(eng, next_size)) return false;
        }
    } else {
        if (eng->table_occupied + 1 >= eng->table_size) {
            return false;
        }
        if (eng->table_occupied + eng->table_tombstones + 1 >= eng->table_size) {
            if (!ht_rehash(eng, eng->table_size)) return false;
        }
    }

    size_t mask = eng->table_size - 1;
    size_t idx = (size_t)hash_course_id(sec.course_id) & mask;
    size_t first_tombstone = (size_t)-1;

    for (size_t step = 0; step < eng->table_size; step++) {
        if (ctx) ctx->probes++;
        HashSlot* slot = &eng->hash_table[idx];
        if (slot->state == SLOT_OCCUPIED) {
            if (slot->data.course_id == sec.course_id) {
                return false;
            }
        } else if (slot->state == SLOT_TOMBSTONE) {
            if (first_tombstone == (size_t)-1) {
                first_tombstone = idx;
            }
        } else {
            size_t target = (first_tombstone != (size_t)-1) ? first_tombstone : idx;
            if (eng->hash_table[target].state == SLOT_TOMBSTONE) {
                eng->table_tombstones--;
            }
            eng->hash_table[target].data = sec;
            eng->hash_table[target].array_idx = array_idx;
            eng->hash_table[target].state = SLOT_OCCUPIED;
            eng->table_occupied++;
            return true;
        }
        idx = (idx + 1) & mask;
    }

    if (first_tombstone != (size_t)-1) {
        eng->table_tombstones--;
        eng->hash_table[first_tombstone].data = sec;
        eng->hash_table[first_tombstone].array_idx = array_idx;
        eng->hash_table[first_tombstone].state = SLOT_OCCUPIED;
        eng->table_occupied++;
        return true;
    }
    return false;
}

// Algorithm: Lazy open-addressing deletion marking the located slot as SLOT_TOMBSTONE to preserve probe chains in O(1/(1-a)) average time.
bool ht_remove(ExamEngine* eng, uint32_t course_id, size_t* out_array_idx, CmpCtx* ctx) {
    int slot_idx = ht_find_slot(eng, course_id, ctx);
    if (slot_idx < 0) return false;

    if (out_array_idx) {
        *out_array_idx = eng->hash_table[slot_idx].array_idx;
    }
    eng->hash_table[slot_idx].state = SLOT_TOMBSTONE;
    eng->table_occupied--;
    eng->table_tombstones++;
    return true;
}

// Algorithm: Locates a key via linear probing and updates its stored backing-array index in O(1/(1-a)) average time.
void ht_update_index(ExamEngine* eng, uint32_t course_id, size_t new_array_idx) {
    int slot_idx = ht_find_slot(eng, course_id, NULL);
    if (slot_idx >= 0) {
        eng->hash_table[slot_idx].array_idx = new_array_idx;
    }
}

// Algorithm: Linear O(n) pass synchronizing every hash slot's array_idx after eng->sections is reordered by sorting.
void ht_sync_indices(ExamEngine* eng) {
    if (!eng) return;
    for (size_t i = 0; i < eng->count; i++) {
        ht_update_index(eng, eng->sections[i].course_id, i);
    }
}

// Algorithm: Instrumented public wrapper over ht_find_slot returning a copy of the matching ExamSection in O(1/(1-a)) average time.
bool engine_lookup_course(const ExamEngine* eng, uint32_t course_id, ExamSection* out_sec, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng) return false;
    clock_t start = clock();
    int slot_idx = ht_find_slot(eng, course_id, ctx);
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    if (slot_idx < 0) return false;
    if (out_sec) *out_sec = eng->hash_table[slot_idx].data;
    return true;
}

// Algorithm: Constant-time O(1) calculation of the active load factor alpha = table_occupied / table_size.
double engine_load_factor(const ExamEngine* eng) {
    if (!eng || eng->table_size == 0) return 0.0;
    return (double)eng->table_occupied / (double)eng->table_size;
}

// Algorithm: Constant-time O(1) mutator enabling or disabling automatic rehashing for load-factor experiments.
void engine_set_auto_rehash(ExamEngine* eng, bool enabled) {
    if (!eng) return;
    eng->auto_rehash = enabled;
}