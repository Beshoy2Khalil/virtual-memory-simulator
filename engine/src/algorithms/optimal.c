#include "../core/vm.h"

#include <stdio.h>

static size_t choose_frame_used_farthest_in_future(VMState *state,
                                    const uint64_t *trace_pages,
                                    size_t trace_length,
                                    size_t next_access,
                                    char *reason,
                                    size_t reason_capacity) {
    if (state == NULL || state->frame_count == 0U) {
        return 0U;
    }
    size_t victim = 0U;
    size_t farthest_next_use = 0U;
    bool victim_is_never_used_again = false;

    for (size_t frame = 0U; frame < state->frame_count; ++frame) {
        size_t next_use = trace_length;
        for (size_t i = next_access; i < trace_length; ++i) {
            if (trace_pages[i] == state->frames[frame].page_number) {
                next_use = i;
                break;
            }
        }
        if (next_use == trace_length) {
            victim = frame;
            victim_is_never_used_again = true;
            break;
        }
        if (next_use > farthest_next_use) {
            farthest_next_use = next_use;
            victim = frame;
        }
    }

    if (reason != NULL && reason_capacity > 0U) {
        (void)snprintf(reason, reason_capacity,
                       victim_is_never_used_again
                           ? "not used again (Optimal)"
                           : "farthest next use (Optimal)");
    }
    return victim;
}

const VMAlgorithmOps VM_OPTIMAL = {"optimal", choose_frame_used_farthest_in_future};
