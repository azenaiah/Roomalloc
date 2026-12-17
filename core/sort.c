#include "internal.h"
#include <stdlib.h>
#include <string.h>

#define QUICK_INSERTION_CUTOFF 16

// Algorithm: Constant-time O(1) in-place exchange of two ExamSection records with swap instrumentation.
static inline void swap_sections(ExamSection* a, ExamSection* b, CmpCtx* ctx) {
    if (a == b) return;
    ExamSection tmp = *a;
    *a = *b;
    *b = tmp;
    if (ctx) ctx->swaps++;
}

// Algorithm: Iterative Insertion Sort shifting greater elements right to insert each key; Omega(n) sorted, Theta(n^2) average, O(n^2) worst, O(1) space.
static void sort_insertion(ExamSection* arr, size_t n, CmpCtx* ctx) {
    for (size_t i = 1; i < n; i++) {
        ExamSection key = arr[i];
        size_t j = i;
        while (j > 0 && cmp_section_seats(&arr[j - 1], &key, ctx) > 0) {
            arr[j] = arr[j - 1];
            if (ctx) ctx->swaps++;
            j--;
        }
        arr[j] = key;
    }
}

// Algorithm: Linear O(n) stable two-way merge combining two sorted adjacent subarrays via auxiliary buffer tmp.
static void merge_ranges(ExamSection* arr, ExamSection* tmp, size_t mid, size_t n, CmpCtx* ctx) {
    size_t i = 0;
    size_t j = mid;
    size_t k = 0;

    while (i < mid && j < n) {
        if (cmp_section_seats(&arr[i], &arr[j], ctx) <= 0) {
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

// Algorithm: Top-down recursive Divide-and-Conquer Merge Sort solving T(n) = 2T(n/2) + Theta(n) = Theta(n log n) across all inputs.
static void sort_merge_rec(ExamSection* arr, ExamSection* tmp, size_t n, CmpCtx* ctx) {
    if (n < 2) return;
    size_t mid = n / 2;
    sort_merge_rec(arr, tmp, mid, ctx);
    sort_merge_rec(arr + mid, tmp + mid, n - mid, ctx);
    merge_ranges(arr, tmp, mid, n, ctx);
}

// Algorithm: Allocates a single O(n) auxiliary buffer, runs recursive Merge Sort in Theta(n log n) time, and frees the buffer cleanly.
static bool sort_merge(ExamSection* arr, size_t n, CmpCtx* ctx) {
    if (n < 2) return true;
    size_t bytes = n * sizeof(ExamSection);
    ExamSection* tmp = malloc(bytes);
    if (!tmp) return false;
    if (ctx) ctx->aux_bytes += bytes;

    sort_merge_rec(arr, tmp, n, ctx);
    free(tmp);
    return true;
}

// Algorithm: Iterative max-heap sift-down restoring the heap property from root downward in O(log n) worst-case time and O(1) space.
static void sift_down(ExamSection* arr, size_t n, size_t root, CmpCtx* ctx) {
    for (;;) {
        size_t largest = root;
        size_t left = 2 * root + 1;
        size_t right = 2 * root + 2;

        if (left < n && cmp_section_seats(&arr[left], &arr[largest], ctx) > 0) {
            largest = left;
        }
        if (right < n && cmp_section_seats(&arr[right], &arr[largest], ctx) > 0) {
            largest = right;
        }
        if (largest == root) break;

        swap_sections(&arr[root], &arr[largest], ctx);
        root = largest;
    }
}

// Algorithm: In-place Heap Sort using Floyd's O(n) bottom-up heapify followed by n-1 extractions in Theta(n log n) worst/average time and O(1) space.
static void sort_heap(ExamSection* arr, size_t n, CmpCtx* ctx) {
    if (n < 2) return;
    for (size_t i = n / 2; i > 0; i--) {
        sift_down(arr, n, i - 1, ctx);
    }
    for (size_t end = n - 1; end > 0; end--) {
        swap_sections(&arr[0], &arr[end], ctx);
        sift_down(arr, end, 0, ctx);
    }
}

// Algorithm: Median-of-three Quick Sort with two-way partitioning, insertion cutoff, and smaller-first recursion; Theta(n log n) average, O(n^2) worst, O(log n) stack.
void internal_quick_sort(ExamSection* arr, size_t n, CmpCtx* ctx) {
    while (n > QUICK_INSERTION_CUTOFF) {
        size_t mid = n / 2;
        if (cmp_section_seats(&arr[mid], &arr[0], ctx) < 0) {
            swap_sections(&arr[0], &arr[mid], ctx);
        }
        if (cmp_section_seats(&arr[n - 1], &arr[0], ctx) < 0) {
            swap_sections(&arr[0], &arr[n - 1], ctx);
        }
        if (cmp_section_seats(&arr[n - 1], &arr[mid], ctx) < 0) {
            swap_sections(&arr[mid], &arr[n - 1], ctx);
        }

        swap_sections(&arr[mid], &arr[n - 2], ctx);
        ExamSection pivot = arr[n - 2];

        size_t i = 0;
        size_t j = n - 2;
        for (;;) {
            while (cmp_section_seats(&arr[++i], &pivot, ctx) < 0) {}
            while (cmp_section_seats(&arr[--j], &pivot, ctx) > 0) {}
            if (i >= j) break;
            swap_sections(&arr[i], &arr[j], ctx);
        }
        swap_sections(&arr[i], &arr[n - 2], ctx);

        size_t left_n = i;
        size_t right_n = n - i - 1;
        if (left_n < right_n) {
            internal_quick_sort(arr, left_n, ctx);
            arr += i + 1;
            n = right_n;
        } else {
            internal_quick_sort(arr + i + 1, right_n, ctx);
            n = left_n;
        }
    }
    sort_insertion(arr, n, ctx);
}

// Algorithm: Dispatches the chosen sorting algorithm with clock() timing, marks sorted state on success, and resynchronizes hash table array indices.
void engine_sort_sections(ExamEngine* eng, SortAlgo algo, CmpCtx* ctx) {
    ctx_reset(ctx);
    if (!eng) return;
    if (eng->count < 2) {
        eng->is_sorted_by_seats = true;
        return;
    }

    bool ok = true;
    clock_t start = clock();
    switch (algo) {
        case SORT_INSERTION:
            sort_insertion(eng->sections, eng->count, ctx);
            break;
        case SORT_MERGE:
            ok = sort_merge(eng->sections, eng->count, ctx);
            break;
        case SORT_HEAP:
            sort_heap(eng->sections, eng->count, ctx);
            break;
        case SORT_QUICK:
            internal_quick_sort(eng->sections, eng->count, ctx);
            break;
    }
    if (ctx) ctx->elapsed_ms = elapsed_ms_since(start);

    if (ok) {
        eng->is_sorted_by_seats = true;
        ht_sync_indices(eng);
    }
}