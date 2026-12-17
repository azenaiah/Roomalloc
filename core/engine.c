#include "internal.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Algorithm: Allocates and initializes an opaque ExamEngine with a dynamic section array and open-addressing hash table in O(cap) time.
ExamEngine* engine_create(size_t initial_capacity) {
    size_t cap = (initial_capacity < 16) ? 16 : initial_capacity;
    ExamEngine* eng = calloc(1, sizeof(ExamEngine));
    if (!eng) return NULL;

    eng->sections = malloc(cap * sizeof(ExamSection));
    if (!eng->sections) {
        free(eng);
        return NULL;
    }

    eng->capacity = cap;
    eng->is_sorted_by_seats = true;
    eng->auto_rehash = true;
    if (!ht_init(eng, cap)) {
        free(eng->sections);
        free(eng);
        return NULL;
    }
    return eng;
}

// Algorithm: Releases all heap memory owned by the ExamEngine (hash table, section array, and handle) in O(1) time.
void engine_destroy(ExamEngine* eng) {
    if (!eng) return;
    ht_free(eng);
    free(eng->sections);
    free(eng);
}

// Algorithm: Amortized O(1) insertion using duplicate check via hash lookup, geometric 2x array doubling, hash insertion, and array append.
bool engine_add_section(ExamEngine* eng, ExamSection sec, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng) return false;
    clock_t start = clock();

    // Reject duplicate keys before growing the backing array
    if (ht_find_slot(eng, sec.course_id, NULL) >= 0) {
        if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
        return false;
    }

    if (eng->count == eng->capacity) {
        size_t new_cap = eng->capacity * 2;
        ExamSection* grown = realloc(eng->sections, new_cap * sizeof(ExamSection));
        if (!grown) {
            if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
            return false;
        }
        eng->sections = grown;
        eng->capacity = new_cap;
    }

    size_t idx = eng->count;
    if (!ht_insert(eng, sec, idx, ctx)) {
        if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
        return false;
    }

    eng->sections[idx] = sec;
    eng->count++;
    if (eng->count > 1) {
        eng->is_sorted_by_seats = false;
    }
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return true;
}

// Algorithm: Average O(1) removal via hash tombstone deletion followed by O(1) swap-with-last compaction and hash array_idx update.
bool engine_remove_section(ExamEngine* eng, uint32_t course_id, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || eng->count == 0) return false;
    clock_t start = clock();

    size_t removed_idx = 0;
    if (!ht_remove(eng, course_id, &removed_idx, ctx)) {
        if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
        return false;
    }

    size_t last_idx = eng->count - 1;
    if (removed_idx < last_idx) {
        eng->sections[removed_idx] = eng->sections[last_idx];
        ht_update_index(eng, eng->sections[removed_idx].course_id, removed_idx);
        eng->is_sorted_by_seats = false;
    }

    eng->count--;
    if (eng->count <= 1) {
        eng->is_sorted_by_seats = true;
    }

    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return true;
}

// Algorithm: Linear O(k) line-by-line CSV parser that skips headers/comments and inserts each valid record into the engine.
size_t engine_load_csv(ExamEngine* eng, const char* filepath, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng || !filepath) return 0;
    clock_t start = clock();

    FILE* fp = fopen(filepath, "r");
    if (!fp) return 0;

    char line[256];
    size_t loaded = 0;
    while (fgets(line, sizeof(line), fp)) {
        const char* p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0' || !isdigit((unsigned char)*p)) {
            continue;
        }

        ExamSection sec;
        memset(&sec, 0, sizeof(sec));
        unsigned int course_id = 0;
        unsigned int seats = 0;
        unsigned int priority = 0;
        unsigned int timeslot = 0;
        unsigned int proctors = 0;

        if (sscanf(p, "%u,%23[^,],%u,%u,%u,%u",
                   &course_id, sec.course_code, &seats, &priority, &timeslot, &proctors) == 6) {
            sec.course_id = (uint32_t)course_id;
            sec.seat_count = (uint16_t)seats;
            sec.priority_score = (uint16_t)priority;
            sec.timeslot_id = (uint8_t)timeslot;
            sec.proctors_req = (uint8_t)proctors;

            CmpCtx row_ctx;
            if (engine_add_section(eng, sec, ctx ? &row_ctx : NULL)) {
                loaded++;
                if (ctx) ctx->probes += row_ctx.probes;
            }
        }
    }

    fclose(fp);
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);
    return loaded;
}

// Algorithm: Constant-time O(1) accessor returning the current number of stored sections.
size_t engine_section_count(const ExamEngine* eng) {
    return eng ? eng->count : 0;
}

// Algorithm: Constant-time O(1) accessor reporting whether sections are currently sorted by seat_count.
bool engine_is_sorted(const ExamEngine* eng) {
    return eng ? eng->is_sorted_by_seats : false;
}

// Algorithm: Constant-time O(1) read-only accessor returning the backing ExamSection array pointer.
const ExamSection* engine_get_sections(const ExamEngine* eng) {
    return eng ? eng->sections : NULL;
}