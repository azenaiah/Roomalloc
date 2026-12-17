#ifndef ENGINE_H
#define ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_ROOM_SECTIONS 32

typedef struct ExamEngine ExamEngine;
typedef struct ExamSection ExamSection;
typedef struct RoomPlan RoomPlan;

typedef enum {
    SORT_INSERTION,
    SORT_MERGE,
    SORT_HEAP,
    SORT_QUICK
} SortAlgo;

typedef enum {
    SEARCH_LINEAR,
    SEARCH_BINARY
} SearchMode;

typedef struct {
    uint64_t comparisons;
    uint64_t swaps;
    uint64_t probes;
    size_t aux_bytes;
    double elapsed_ms;
} CmpCtx;

struct ExamSection {
    uint32_t course_id;
    char course_code[24];
    uint16_t seat_count;
    uint16_t priority_score;
    uint8_t timeslot_id;
    uint8_t proctors_req;
};

struct RoomPlan {
    ExamSection sections[MAX_ROOM_SECTIONS];
    size_t count;
    uint32_t room_capacity;
    uint32_t seats_used;
    uint32_t seats_wasted;
    uint32_t total_score;
};

// Lifecycle & Pool Management (core/engine.c)
ExamEngine* engine_create(size_t initial_capacity);
void engine_destroy(ExamEngine* eng);
bool engine_add_section(ExamEngine* eng, ExamSection sec, CmpCtx* ctx);
bool engine_remove_section(ExamEngine* eng, uint32_t course_id, CmpCtx* ctx);
size_t engine_load_csv(ExamEngine* eng, const char* filepath, CmpCtx* ctx);
size_t engine_section_count(const ExamEngine* eng);
bool engine_is_sorted(const ExamEngine* eng);
const ExamSection* engine_get_sections(const ExamEngine* eng);

// Sorting (core/sort.c)
void engine_sort_sections(ExamEngine* eng, SortAlgo algo, CmpCtx* ctx);

// Searching & Runtime Decision Framework (core/search.c)
SearchMode search_decide(size_t n, size_t query_count, bool is_sorted);
int engine_search_linear(const ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx);
int engine_search_binary(const ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx);
int engine_find_section_by_seats(ExamEngine* eng, uint16_t target_seats, uint16_t tolerance, CmpCtx* ctx);
size_t engine_find_sections_batch(ExamEngine* eng, const uint16_t* targets, size_t query_count,
                                  uint16_t tolerance, int* out_indices, CmpCtx* ctx);

// Open-Addressing Hash Table (core/hash.c)
bool engine_lookup_course(const ExamEngine* eng, uint32_t course_id, ExamSection* out_sec, CmpCtx* ctx);
double engine_load_factor(const ExamEngine* eng);
void engine_set_auto_rehash(ExamEngine* eng, bool enabled);

// Room Assignment 0/1 Knapsack: Greedy vs. Divide-and-Conquer (core/allocator.c)
bool engine_allocate_room_greedy(ExamEngine* eng, uint8_t timeslot_id, uint32_t room_capacity,
                                 bool commit_removal, RoomPlan* out_plan, CmpCtx* ctx);
bool engine_allocate_room_dnc(ExamEngine* eng, uint8_t timeslot_id, uint32_t room_capacity,
                              bool commit_removal, RoomPlan* out_plan, CmpCtx* ctx);

#endif