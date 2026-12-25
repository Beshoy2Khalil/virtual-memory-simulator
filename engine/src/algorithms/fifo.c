#include "../core/vm.h"

#include <stdio.h>

static size_t choose_oldest_frame(VMState *state,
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
    const size_t victim = state->fifo_next % state->frame_count;
    state->fifo_next = (victim + 1U) % state->frame_count;
    if (reason != NULL && reason_capacity > 0U) {
        (void)snprintf(reason, reason_capacity, "oldest arrival (FIFO)");
    }
    return victim;
}

const VMAlgorithmOps VM_FIFO = {"fifo", choose_oldest_frame};
