#include "../core/vm.h"

#include <stdio.h>

static size_t choose_least_recently_used_frame(VMState *state,
                                const uint64_t *trace_pages,
                                size_t trace_length,
                                size_t next_access,
                                char *reason,
                                size_t reason_capacity) {
    (void)trace_pages;
    (void)trace_length;
    (void)next_access;
    if (state == NULL || state->frame_count == 0U) {
        return 0U;
    }
    size_t victim = 0U;
    for (size_t i = 1U; i < state->frame_count; ++i) {
        if (state->frames[i].last_used < state->frames[victim].last_used) {
            victim = i;
        }
    }
    if (reason != NULL && reason_capacity > 0U) {
        (void)snprintf(reason, reason_capacity, "least recently used (LRU)");
    }
    return victim;
}

const VMAlgorithmOps VM_LRU = {"lru", choose_least_recently_used_frame};
