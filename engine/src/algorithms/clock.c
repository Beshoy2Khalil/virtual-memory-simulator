#include "../core/vm.h"

#include <stdio.h>

static size_t choose_frame_with_second_chance(VMState *state,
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

    for (;;) {
        const size_t candidate = state->clock_hand;
        state->clock_hand = (state->clock_hand + 1U) % state->frame_count;
        if (!state->frames[candidate].referenced) {
            if (reason != NULL && reason_capacity > 0U) {
                (void)snprintf(reason, reason_capacity,
                               "reference bit cleared (Clock)");
            }
            return candidate;
        }
        state->frames[candidate].referenced = false;
    }
}

const VMAlgorithmOps VM_CLOCK = {"clock", choose_frame_with_second_chance};
