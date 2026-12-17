#include "engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Algorithm: Deterministic O(n) fixture loader populating 20 exam sections across two timeslots.
static void seed_exam_sections(ExamEngine* eng) {
    const uint16_t preset_seats[] = {
        200, 150, 150, 120, 95, 85, 75, 65, 60, 55,
        180, 140, 110, 90, 80, 70, 50, 45, 40, 35
    };
    const char* depts[] = {"CS", "MATH", "PHYS", "CHEM", "STAT"};

    for (size_t i = 0; i < 20; i++) {
        ExamSection sec;
        memset(&sec, 0, sizeof(sec));
        sec.course_id = (uint32_t)(2000 + i);
        snprintf(sec.course_code, sizeof(sec.course_code), "%s%zu", depts[i % 5], 101 + i * 7);
        sec.seat_count = preset_seats[i];
        sec.priority_score = (uint16_t)(10 + (i % 4) * 5);
        sec.timeslot_id = (uint8_t)(i < 10 ? 1 : 2);
        sec.proctors_req = (uint8_t)(1 + sec.seat_count / 60);
        engine_add_section(eng, sec, NULL);
    }
}

// Algorithm: Linear O(k) formatter printing a RoomPlan summary and its CmpCtx instrumentation metrics.
static void print_plan(const char* label, const RoomPlan* plan, const CmpCtx* ctx) {
    printf("[%s] Room Used: %u / %u seats (Wasted: %u | PriorityScore: %u | Comps: %llu | AuxBytes: %zu | Time: %.3f ms)\n",
           label, plan->seats_used, plan->room_capacity, plan->seats_wasted,
           plan->total_score, (unsigned long long)ctx->comparisons,
           ctx->aux_bytes, ctx->elapsed_ms);
    printf("   Sections (%zu): ", plan->count);
    for (size_t i = 0; i < plan->count; i++) {
        printf("%s(%u) ", plan->sections[i].course_code, plan->sections[i].seat_count);
    }
    printf("\n");
}

// Algorithm: Verification routine exercising empty, single-element, unsorted-binary guard, duplicate, and missing-key search edge cases.
static void demo_search_edge_cases(ExamEngine* eng) {
    CmpCtx ctx;
    printf("--- Search & Decision Framework Verification ---\n");

    ExamEngine* empty = engine_create(16);
    printf("Empty Linear(100): %d | Empty Binary(100): %d\n",
           engine_search_linear(empty, 100, 0, &ctx),
           engine_search_binary(empty, 100, 0, &ctx));

    ExamSection single = {9999, "CS999", 80, 15, 1, 2};
    engine_add_section(empty, single, NULL);
    printf("Single Linear(80): %d | Single Binary(80): %d | Missing(42): %d\n",
           engine_search_linear(empty, 80, 0, &ctx),
           engine_search_binary(empty, 80, 0, &ctx),
           engine_search_binary(empty, 42, 0, &ctx));
    engine_destroy(empty);

    printf("Unsorted Binary Guard(150): %d (expected -1)\n",
           engine_search_binary(eng, 150, 0, &ctx));

    engine_sort_sections(eng, SORT_QUICK, &ctx);
    printf("Sorted with QuickSort: comps=%llu swaps=%llu time=%.3f ms\n",
           (unsigned long long)ctx.comparisons, (unsigned long long)ctx.swaps, ctx.elapsed_ms);

    int lin_dup = engine_search_linear(eng, 150, 0, &ctx);
    uint64_t lin_comps = ctx.comparisons;
    int bin_dup = engine_search_binary(eng, 150, 0, &ctx);
    uint64_t bin_comps = ctx.comparisons;
    printf("Duplicate Key(150): Linear idx=%d (comps=%llu) | Binary idx=%d (comps=%llu)\n",
           lin_dup, (unsigned long long)lin_comps, bin_dup, (unsigned long long)bin_comps);
    printf("Missing Key(999): Binary idx=%d (expected -1)\n\n",
           engine_search_binary(eng, 999, 0, &ctx));
}

// Algorithm: Verification routine testing hash table lookup, tombstone deletion, and load-factor reporting.
static void demo_hash_operations(ExamEngine* eng) {
    CmpCtx ctx;
    ExamSection found;
    printf("--- Hash Table Verification ---\n");
    if (engine_lookup_course(eng, 2005, &found, &ctx)) {
        printf("Lookup 2005: Found %s (%u seats, probes=%llu, alpha=%.3f)\n",
               found.course_code, found.seat_count,
               (unsigned long long)ctx.probes, engine_load_factor(eng));
    }

    if (engine_remove_section(eng, 2005, &ctx)) {
        uint64_t del_probes = ctx.probes;
        bool still_exists = engine_lookup_course(eng, 2005, NULL, &ctx);
        printf("Removed 2005 (del_probes=%llu). Re-lookup exists: %s (miss_probes=%llu) | Remaining: %zu\n\n",
               (unsigned long long)del_probes,
               still_exists ? "yes" : "no",
               (unsigned long long)ctx.probes,
               engine_section_count(eng));
    }
}

// Algorithm: Comparative demo contrasting Greedy and Meet-in-the-Middle DnC RoomPlan assignments before committing the optimal plan.
static void demo_room_allocation(ExamEngine* eng) {
    CmpCtx greedy_ctx, dnc_ctx;
    RoomPlan greedy_plan, dnc_plan;
    uint32_t room_cap = 300;

    printf("--- Room Assignment Comparison (Timeslot 1, Capacity %u) ---\n", room_cap);
    if (engine_allocate_room_greedy(eng, 1, room_cap, false, &greedy_plan, &greedy_ctx)) {
        print_plan("Greedy RoomPlan", &greedy_plan, &greedy_ctx);
    }
    if (engine_allocate_room_dnc(eng, 1, room_cap, true, &dnc_plan, &dnc_ctx)) {
        print_plan("DnC RoomPlan (Committed)", &dnc_plan, &dnc_ctx);
    }
    printf("Remaining unassigned sections: %zu\n", engine_section_count(eng));
}

// Algorithm: Top-level driver loading CSV input or synthetic fixture and orchestrating search, sort, hash, and RoomPlan demos.
int main(int argc, char** argv) {
    ExamEngine* eng = engine_create(64);
    if (!eng) {
        fprintf(stderr, "Failed to create ExamEngine.\n");
        return 1;
    }

    CmpCtx ctx;
    if (argc > 1) {
        size_t n = engine_load_csv(eng, argv[1], &ctx);
        printf("Loaded %zu exam sections from %s (probes=%llu, time=%.3f ms)\n\n",
               n, argv[1], (unsigned long long)ctx.probes, ctx.elapsed_ms);
    } else {
        seed_exam_sections(eng);
        printf("Seeded %zu synthetic exam sections (Hash Load Factor: %.3f)\n\n",
               engine_section_count(eng), engine_load_factor(eng));
    }

    demo_search_edge_cases(eng);
    demo_hash_operations(eng);
    demo_room_allocation(eng);

    engine_destroy(eng);
    return 0;
}