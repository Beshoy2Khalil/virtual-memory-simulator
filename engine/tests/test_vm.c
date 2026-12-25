#include "../src/core/vm.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void run_expected_faults(const VMTrace *trace, size_t frames,
                                const char *algorithm_name, uint64_t expected_faults) {
    const VMAlgorithmOps *algorithm = vm_algorithm_by_name(algorithm_name);
    assert(algorithm != NULL);
    VMResult result;
    char error[256] = {0};
    assert(vm_run(trace, frames, algorithm, true, &result, error, sizeof(error)));
    assert(result.faults == expected_faults);
    assert(result.hits + result.faults == result.accesses);
    assert(result.evictions <= result.faults);
    assert(result.event_count == trace->length);
    for (size_t i = 0U; i < result.event_count; ++i) {
        assert(result.events[i].frame_index < frames);
    }
    vm_result_free(&result);
}

static VMTrace make_trace(const uint64_t *pages, size_t count) {
    VMTrace trace;
    vm_trace_init(&trace);
    char error[256] = {0};
    for (size_t i = 0U; i < count; ++i) {
        assert(vm_trace_push(&trace, pages[i], error, sizeof(error)));
    }
    return trace;
}

static void test_belady_anomaly(void) {
    const uint64_t pages[] = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};
    VMTrace trace = make_trace(pages, sizeof(pages) / sizeof(pages[0]));
    run_expected_faults(&trace, 3U, "fifo", 9U);
    run_expected_faults(&trace, 4U, "fifo", 10U);
    vm_trace_free(&trace);
}

static void test_algorithm_invariants(void) {
    const uint64_t pages[] = {7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2};
    VMTrace trace = make_trace(pages, sizeof(pages) / sizeof(pages[0]));
    const VMAlgorithmOps *const *algorithms = NULL;
    size_t algorithm_count = 0U;
    algorithms = vm_all_algorithms(&algorithm_count);
    assert(algorithm_count == 4U);
    uint64_t optimal_faults = UINT64_MAX;
    for (size_t i = 0U; i < algorithm_count; ++i) {
        VMResult result;
        char error[256] = {0};
        assert(vm_run(&trace, 3U, algorithms[i], false, &result, error, sizeof(error)));
        assert(result.hits + result.faults == trace.length);
        assert(result.evictions <= result.faults);
        if (strcmp(algorithms[i]->name, "optimal") == 0) optimal_faults = result.faults;
        vm_result_free(&result);
    }
    assert(optimal_faults != UINT64_MAX);
    for (size_t i = 0U; i < algorithm_count; ++i) {
        VMResult result;
        char error[256] = {0};
        assert(vm_run(&trace, 3U, algorithms[i], false, &result, error, sizeof(error)));
        assert(optimal_faults <= result.faults);
        vm_result_free(&result);
    }
    vm_trace_free(&trace);
}

static void test_edge_cases(void) {
    const uint64_t pages[] = {4, 4, 5, 5, 6, 4};
    VMTrace trace = make_trace(pages, sizeof(pages) / sizeof(pages[0]));
    run_expected_faults(&trace, 1U, "lru", 4U);
    run_expected_faults(&trace, 8U, "clock", 3U);

    VMTrace empty;
    vm_trace_init(&empty);
    const VMAlgorithmOps *fifo = vm_algorithm_by_name("fifo");
    VMResult result;
    char error[256] = {0};
    assert(vm_run(&empty, 1U, fifo, true, &result, error, sizeof(error)));
    assert(result.accesses == 0U && result.hits == 0U && result.faults == 0U);
    vm_result_free(&result);
    assert(!vm_run(&trace, 0U, fifo, false, &result, error, sizeof(error)));
    vm_trace_free(&empty);
    vm_trace_free(&trace);
}

static void test_seeded_trace_repeatability(void) {
    VMTrace first;
    VMTrace second;
    vm_trace_init(&first);
    vm_trace_init(&second);
    char error[256] = {0};
    assert(vm_trace_generate(&first, 500U, 32U, "locality", 2026U, error, sizeof(error)));
    assert(vm_trace_generate(&second, 500U, 32U, "locality", 2026U, error, sizeof(error)));
    assert(first.length == second.length);
    assert(memcmp(first.pages, second.pages, first.length * sizeof(*first.pages)) == 0);
    vm_trace_free(&first);
    vm_trace_free(&second);
}

static void test_locality_generation_at_size_limit(void) {
    VMTrace trace;
    vm_trace_init(&trace);
    char error[256] = {0};
    assert(vm_trace_generate(&trace, 64U, SIZE_MAX, "locality", 2026U,
                             error, sizeof(error)));
    assert(trace.length == 64U);
    for (size_t i = 0U; i < trace.length; ++i) {
        assert(trace.pages[i] < (uint64_t)SIZE_MAX);
    }
    vm_trace_free(&trace);
}

static void test_large_page_ids(void) {
    const uint64_t pages[] = {UINT64_C(4294967297), UINT64_C(18446744073709551600),
                              UINT64_C(4294967297)};
    VMTrace trace = make_trace(pages, sizeof(pages) / sizeof(pages[0]));
    run_expected_faults(&trace, 2U, "fifo", 2U);
    vm_trace_free(&trace);
}

int main(void) {
    test_belady_anomaly();
    test_algorithm_invariants();
    test_edge_cases();
    test_seeded_trace_repeatability();
    test_locality_generation_at_size_limit();
    test_large_page_ids();
    (void)puts("All virtual-memory simulator tests passed.");
    return EXIT_SUCCESS;
}
