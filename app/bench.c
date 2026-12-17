#include "engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    DIST_RANDOM,
    DIST_SORTED,
    DIST_REVERSE
} InputDist;

// Algorithm: Deterministic O(n) generator creating random, strictly sorted, or strictly reverse-sorted ExamSection datasets.
static void populate_sections(ExamEngine* eng, size_t n, InputDist dist) {
    srand(42U);
    for (size_t i = 0; i < n; i++) {
        ExamSection sec;
        memset(&sec, 0, sizeof(sec));
        if (dist == DIST_SORTED) {
            sec.course_id = (uint32_t)(10000 + i);
            sec.seat_count = (uint16_t)(20 + (i * 450) / (n > 0 ? n : 1));
        } else if (dist == DIST_REVERSE) {
            sec.course_id = (uint32_t)(10000 + (n - 1 - i));
            sec.seat_count = (uint16_t)(470 - (i * 450) / (n > 0 ? n : 1));
        } else {
            sec.course_id = (uint32_t)(10000 + i);
            sec.seat_count = (uint16_t)(20 + (rand() % 450));
        }
        snprintf(sec.course_code, sizeof(sec.course_code), "EX%zu", i);
        sec.priority_score = (uint16_t)(1 + (i % 20));
        sec.timeslot_id = (uint8_t)(i % 4);
        sec.proctors_req = 2;
        engine_add_section(eng, sec, NULL);
    }
}

// Algorithm: Linear O(n) invariant checker verifying non-decreasing (seat_count, course_id) order.
static bool verify_sorted(const ExamEngine* eng) {
    const ExamSection* arr = engine_get_sections(eng);
    size_t n = engine_section_count(eng);
    for (size_t i = 1; i < n; i++) {
        if (arr[i - 1].seat_count > arr[i].seat_count) return false;
        if (arr[i - 1].seat_count == arr[i].seat_count &&
            arr[i - 1].course_id > arr[i].course_id) {
            return false;
        }
    }
    return true;
}

// Algorithm: Benchmarks all four sorting algorithms across random, sorted, and reverse input distributions.
static void bench_sorting(size_t n) {
    const char* algo_names[] = {"Insertion", "Merge", "Heap", "Quick"};
    const SortAlgo algos[] = {SORT_INSERTION, SORT_MERGE, SORT_HEAP, SORT_QUICK};
    const char* dist_names[] = {"Random", "Sorted", "Reverse"};
    const InputDist dists[] = {DIST_RANDOM, DIST_SORTED, DIST_REVERSE};

    printf("=== Sorting Benchmark (n = %zu) ===\n", n);
    printf("%-10s %-8s %12s %12s %10s %10s %-4s\n",
           "Algorithm", "Dist", "Comparisons", "Swaps", "AuxBytes", "Time(ms)", "OK");

    for (size_t d = 0; d < 3; d++) {
        for (size_t a = 0; a < 4; a++) {
            ExamEngine* eng = engine_create(n * 2);
            populate_sections(eng, n, dists[d]);

            CmpCtx ctx;
            engine_sort_sections(eng, algos[a], &ctx);
            bool ok = verify_sorted(eng);

            printf("%-10s %-8s %12llu %12llu %10zu %10.3f %-4s\n",
                   algo_names[a], dist_names[d],
                   (unsigned long long)ctx.comparisons,
                   (unsigned long long)ctx.swaps,
                   ctx.aux_bytes, ctx.elapsed_ms, ok ? "YES" : "NO");
            engine_destroy(eng);
        }
    }
    printf("\n");
}

// Algorithm: Empirical break-even benchmark comparing unsorted linear batch search against adaptive sort+binary search across query counts.
static void bench_search_breakeven(size_t n) {
    const size_t query_counts[] = {1, 5, 10, 20, 40, 80, 160};
    printf("=== Search Break-Even Benchmark (Unsorted n = %zu) ===\n", n);
    printf("%-8s %-10s %14s %14s %10s\n",
           "Queries", "Decided", "LinearComps", "AdaptiveComps", "Time(ms)");

    for (size_t i = 0; i < sizeof(query_counts) / sizeof(query_counts[0]); i++) {
        size_t q = query_counts[i];
        uint16_t* targets = malloc(q * sizeof(uint16_t));
        if (!targets) return;
        for (size_t k = 0; k < q; k++) {
            targets[k] = (k % 2 == 0) ? (uint16_t)(20 + ((k * 37) % 450)) : (uint16_t)(600 + k);
        }

        ExamEngine* lin_eng = engine_create(n * 2);
        populate_sections(lin_eng, n, DIST_RANDOM);
        uint64_t lin_comps = 0;
        for (size_t k = 0; k < q; k++) {
            CmpCtx c;
            engine_search_linear(lin_eng, targets[k], 0, &c);
            lin_comps += c.comparisons;
        }
        engine_destroy(lin_eng);

        ExamEngine* adp_eng = engine_create(n * 2);
        populate_sections(adp_eng, n, DIST_RANDOM);
        SearchMode decided = search_decide(n, q, engine_is_sorted(adp_eng));
        CmpCtx adp_ctx;
        engine_find_sections_batch(adp_eng, targets, q, 0, NULL, &adp_ctx);
        engine_destroy(adp_eng);

        printf("%-8zu %-10s %14llu %14llu %10.3f\n",
               q, (decided == SEARCH_BINARY) ? "BINARY" : "LINEAR",
               (unsigned long long)lin_comps,
               (unsigned long long)adp_ctx.comparisons,
               adp_ctx.elapsed_ms);
        free(targets);
    }
    printf("\n");
}

// Algorithm: Empirical hash-table evaluation measuring insert, hit, miss, and post-delete lookup probes across alpha in [0.25, 0.90].
static void bench_hash_load_factors(void) {
    const size_t table_cap = 4096;
    const double alphas[] = {0.25, 0.40, 0.55, 0.70, 0.80, 0.90};

    printf("=== Hash Table Load-Factor Sweep (Fixed Table Size = %zu) ===\n", table_cap);
    printf("%-8s %-8s %11s %11s %11s %12s\n",
           "TargetA", "ActualA", "InsProbes", "HitProbes", "MissProbes", "PostDelOK");

    for (size_t a = 0; a < sizeof(alphas) / sizeof(alphas[0]); a++) {
        size_t count = (size_t)(alphas[a] * (double)table_cap);
        ExamEngine* eng = engine_create(table_cap);
        engine_set_auto_rehash(eng, false);

        uint64_t ins_probes = 0;
        for (size_t i = 0; i < count; i++) {
            ExamSection sec;
            memset(&sec, 0, sizeof(sec));
            sec.course_id = (uint32_t)(50000 + i * 3);
            snprintf(sec.course_code, sizeof(sec.course_code), "HT%zu", i);
            sec.seat_count = (uint16_t)(30 + (i % 200));
            sec.priority_score = 10;
            sec.timeslot_id = 1;
            sec.proctors_req = 1;

            CmpCtx c;
            engine_add_section(eng, sec, &c);
            ins_probes += c.probes;
        }

        double actual_alpha = engine_load_factor(eng);

        uint64_t hit_probes = 0;
        for (size_t i = 0; i < count; i++) {
            CmpCtx c;
            engine_lookup_course(eng, (uint32_t)(50000 + i * 3), NULL, &c);
            hit_probes += c.probes;
        }

        uint64_t miss_probes = 0;
        size_t miss_trials = 500;
        for (size_t i = 0; i < miss_trials; i++) {
            CmpCtx c;
            engine_lookup_course(eng, (uint32_t)(900000 + i), NULL, &c);
            miss_probes += c.probes;
        }

        size_t del_count = count / 10;
        for (size_t i = 0; i < del_count; i++) {
            engine_remove_section(eng, (uint32_t)(50000 + i * 3), NULL);
        }
        bool chain_ok = true;
        for (size_t i = del_count; i < count; i++) {
            if (!engine_lookup_course(eng, (uint32_t)(50000 + i * 3), NULL, NULL)) {
                chain_ok = false;
                break;
            }
        }

        printf("%-8.2f %-8.3f %11.2f %11.2f %11.2f %12s\n",
               alphas[a], actual_alpha,
               (double)ins_probes / (double)count,
               (double)hit_probes / (double)count,
               (double)miss_probes / (double)miss_trials,
               chain_ok ? "YES" : "NO");

        engine_destroy(eng);
    }
    printf("\n");
}

// Algorithm: Comparative benchmark evaluating Greedy vs. Meet-in-the-Middle DnC RoomPlan optimality and runtime across increasing n.
static void bench_room_allocator(void) {
    const size_t sizes[] = {8, 12, 16, 20, 24};
    const uint32_t room_cap = 500;

    printf("=== Room Allocation Benchmark: Greedy vs. DnC (Capacity = %u) ===\n", room_cap);
    printf("%-4s | %-18s %10s %10s | %-18s %10s %10s\n",
           "n", "Greedy Used/Waste", "G_Comps", "G_Time",
           "DnC Used/Waste", "D_Comps", "D_Time");

    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        size_t n = sizes[s];
        ExamEngine* eng = engine_create(n * 2);
        srand(100U + (unsigned int)n);
        for (size_t i = 0; i < n; i++) {
            ExamSection sec;
            memset(&sec, 0, sizeof(sec));
            sec.course_id = (uint32_t)(7000 + i);
            snprintf(sec.course_code, sizeof(sec.course_code), "RM%zu", i);
            sec.seat_count = (uint16_t)(45 + (rand() % 180));
            sec.priority_score = (uint16_t)(5 + (i % 15));
            sec.timeslot_id = 1;
            sec.proctors_req = 2;
            engine_add_section(eng, sec, NULL);
        }

        RoomPlan g_plan, d_plan;
        CmpCtx g_ctx, d_ctx;
        engine_allocate_room_greedy(eng, 1, room_cap, false, &g_plan, &g_ctx);
        engine_allocate_room_dnc(eng, 1, room_cap, false, &d_plan, &d_ctx);

        char g_buf[32], d_buf[32];
        snprintf(g_buf, sizeof(g_buf), "%u / %u", g_plan.seats_used, g_plan.seats_wasted);
        snprintf(d_buf, sizeof(d_buf), "%u / %u", d_plan.seats_used, d_plan.seats_wasted);

        printf("%-4zu | %-18s %10llu %10.3f | %-18s %10llu %10.3f\n",
               n, g_buf, (unsigned long long)g_ctx.comparisons, g_ctx.elapsed_ms,
               d_buf, (unsigned long long)d_ctx.comparisons, d_ctx.elapsed_ms);

        engine_destroy(eng);
    }
    printf("\n");
}

// Algorithm: Top-level benchmark runner executing all four rubric empirical evaluation suites.
int main(void) {
    bench_sorting(2000);
    bench_search_breakeven(2000);
    bench_hash_load_factors();
    bench_room_allocator();
    return 0;
}