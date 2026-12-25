#ifndef VM_H
#define VM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint64_t *pages;
    size_t length;
    size_t capacity;
} VMTrace;

typedef struct {
    uint64_t page_number;
    size_t frame_number;
    bool occupied;
    bool valid;
} PageTableEntry;

typedef struct {
    PageTableEntry *entries;
    size_t capacity;
} PageTable;

typedef struct {
    uint64_t page_number;
    uint64_t last_used;
    bool occupied;
    bool referenced;
} VMFrame;

typedef struct {
    VMFrame *frames;
    size_t frame_count;
    PageTable page_table;
    uint64_t hits;
    uint64_t faults;
    uint64_t evictions;
    uint64_t logical_clock;
    size_t fifo_next;
    size_t clock_hand;
} VMState;

typedef struct {
    uint64_t page_number;
    size_t frame_index;
    bool hit;
    bool evicted;
    uint64_t evicted_page;
    char reason[64];
} VMAccessEvent;

typedef struct {
    uint64_t accesses;
    uint64_t hits;
    uint64_t faults;
    uint64_t evictions;
    double elapsed_ms;
    VMAccessEvent *events;
    uint64_t *frame_snapshots;
    size_t frame_count;
    size_t event_count;
    bool timeline_enabled;
} VMResult;

typedef struct VMAlgorithmOps {
    const char *name;
    size_t (*choose_victim_frame)(VMState *state,
                                  const uint64_t *trace_pages,
                                  size_t trace_length,
                                  size_t next_access,
                                  char *reason,
                                  size_t reason_capacity);
} VMAlgorithmOps;

void vm_trace_init(VMTrace *trace);
void vm_trace_free(VMTrace *trace);
bool vm_trace_push(VMTrace *trace, uint64_t page_number, char *error, size_t error_capacity);
bool vm_trace_load_file(VMTrace *trace, const char *path, char *error, size_t error_capacity);
bool vm_trace_write_file(const VMTrace *trace, const char *path, char *error, size_t error_capacity);
bool vm_trace_generate(VMTrace *trace, size_t count, size_t page_count,
                       const char *pattern, uint64_t seed,
                       char *error, size_t error_capacity);

const VMAlgorithmOps *vm_algorithm_by_name(const char *name);
const VMAlgorithmOps *const *vm_all_algorithms(size_t *count);

bool vm_run(const VMTrace *trace, size_t frame_count,
            const VMAlgorithmOps *algorithm, bool capture_timeline,
            VMResult *result, char *error, size_t error_capacity);
bool vm_result_check(const VMResult *result, char *error, size_t error_capacity);
void vm_result_free(VMResult *result);
void vm_print_timeline(FILE *stream, const VMTrace *trace, const VMResult *result);

#endif
