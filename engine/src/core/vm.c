#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "vm.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

extern const VMAlgorithmOps VM_FIFO;
extern const VMAlgorithmOps VM_LRU;
extern const VMAlgorithmOps VM_OPTIMAL;
extern const VMAlgorithmOps VM_CLOCK;

static void set_error_message(char *error, size_t capacity, const char *message)
{
    if (error != NULL && capacity > 0U)
    {
        (void)snprintf(error, capacity, "%s", message);
    }
}

static double get_time_in_milliseconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER frequency;
    LARGE_INTEGER counter;

    if (QueryPerformanceFrequency(&frequency) == 0 ||
        QueryPerformanceCounter(&counter) == 0 || frequency.QuadPart <= 0)
    {
        return 0.0;
    }

    return (double)counter.QuadPart * 1000.0 /
           (double)frequency.QuadPart;
#else
    struct timespec time_value;

    if (clock_gettime(CLOCK_MONOTONIC, &time_value) != 0)
    {
        return 0.0;
    }

    return (double)time_value.tv_sec * 1000.0 +
           (double)time_value.tv_nsec / 1000000.0;
#endif
}

void vm_trace_init(VMTrace *trace)
{
    if (trace != NULL)
    {
        memset(trace, 0, sizeof(*trace));
    }
}

void vm_trace_free(VMTrace *trace)
{
    if (trace != NULL)
    {
        free(trace->pages);
        memset(trace, 0, sizeof(*trace));
    }
}

static bool grow_trace(VMTrace *trace, char *error, size_t error_capacity)
{
    size_t new_capacity;
    uint64_t *new_pages;

    if (trace->capacity == 0U)
    {
        new_capacity = 64U;
    }
    else
    {
        if (trace->capacity > SIZE_MAX / 2U)
        {
            set_error_message(error, error_capacity, "trace is too large");
            return false;
        }

        new_capacity = trace->capacity * 2U;
    }

    if (new_capacity > SIZE_MAX / sizeof(*trace->pages))
    {
        set_error_message(error, error_capacity, "trace is too large");
        return false;
    }

    new_pages = realloc(trace->pages, new_capacity * sizeof(*new_pages));
    if (new_pages == NULL)
    {
        set_error_message(error, error_capacity,
                          "out of memory while growing trace");
        return false;
    }

    trace->pages = new_pages;
    trace->capacity = new_capacity;
    return true;
}

bool vm_trace_push(VMTrace *trace, uint64_t page_number,
                   char *error, size_t error_capacity)
{
    if (trace == NULL)
    {
        set_error_message(error, error_capacity, "trace pointer is null");
        return false;
    }

    if (trace->length == trace->capacity &&
        !grow_trace(trace, error, error_capacity))
    {
        return false;
    }

    trace->pages[trace->length] = page_number;
    trace->length++;
    return true;
}

static bool parse_page_number(char **cursor, uint64_t *page_number,
                              size_t line_number, char *error,
                              size_t error_capacity)
{
    char *end;
    unsigned long long parsed;

    while (isspace((unsigned char)**cursor) || **cursor == ',')
    {
        (*cursor)++;
    }

    if (**cursor == '\0' || **cursor == '#')
    {
        return true;
    }

    if (**cursor == '-')
    {
        (void)snprintf(error, error_capacity,
                       "negative page number at line %zu", line_number);
        return false;
    }

    errno = 0;
    parsed = strtoull(*cursor, &end, 10);
    if (errno == ERANGE || end == *cursor || parsed > UINT64_MAX)
    {
        (void)snprintf(error, error_capacity,
                       "invalid page number at line %zu", line_number);
        return false;
    }

    if (*end != '\0' && *end != '#' && *end != ',' &&
        !isspace((unsigned char)*end))
    {
        (void)snprintf(error, error_capacity,
                       "unexpected character at line %zu", line_number);
        return false;
    }

    *page_number = (uint64_t)parsed;
    *cursor = end;
    return true;
}

bool vm_trace_load_file(VMTrace *trace, const char *path,
                        char *error, size_t error_capacity)
{
    FILE *file;
    char line[8192];
    size_t line_number = 0U;

    if (trace == NULL || path == NULL)
    {
        set_error_message(error, error_capacity, "trace or path is null");
        return false;
    }

    file = fopen(path, "r");
    if (file == NULL)
    {
        (void)snprintf(error, error_capacity, "cannot open trace '%s': %s",
                       path, strerror(errno));
        return false;
    }

    while (fgets(line, sizeof(line), file) != NULL)
    {
        char *cursor = line;
        size_t line_length = strlen(line);
        line_number++;

        if (line_length > 0U && line[line_length - 1U] != '\n' &&
            !feof(file))
        {
            (void)snprintf(error, error_capacity,
                           "line %zu exceeds %zu characters",
                           line_number, sizeof(line) - 2U);
            (void)fclose(file);
            vm_trace_free(trace);
            return false;
        }

        while (*cursor != '\0' && *cursor != '#')
        {
            uint64_t page_number;

            if (!parse_page_number(&cursor, &page_number,
                                   line_number, error, error_capacity))
            {
                (void)fclose(file);
                vm_trace_free(trace);
                return false;
            }

            if (*cursor == '\0' || *cursor == '#')
            {
                break;
            }

            if (!vm_trace_push(trace, page_number, error, error_capacity))
            {
                (void)fclose(file);
                vm_trace_free(trace);
                return false;
            }
        }
    }

    if (ferror(file) != 0)
    {
        set_error_message(error, error_capacity,
                          "error while reading trace file");
        (void)fclose(file);
        vm_trace_free(trace);
        return false;
    }

    (void)fclose(file);
    return true;
}

bool vm_trace_write_file(const VMTrace *trace, const char *path,
                         char *error, size_t error_capacity)
{
    FILE *file;

    if (trace == NULL || path == NULL)
    {
        set_error_message(error, error_capacity, "trace or path is null");
        return false;
    }

    file = fopen(path, "w");
    if (file == NULL)
    {
        (void)snprintf(error, error_capacity, "cannot write trace '%s': %s",
                       path, strerror(errno));
        return false;
    }

    for (size_t i = 0U; i < trace->length; i++)
    {
        if (fprintf(file, "%" PRIu64 "\n", trace->pages[i]) < 0)
        {
            set_error_message(error, error_capacity,
                              "error while writing trace file");
            (void)fclose(file);
            return false;
        }
    }

    if (fclose(file) != 0)
    {
        set_error_message(error, error_capacity,
                          "error while closing trace file");
        return false;
    }

    return true;
}

static uint64_t next_random_value(uint64_t *state)
{
    uint64_t value = *state;

    if (value == 0U)
    {
        value = UINT64_C(0x9E3779B97F4A7C15);
    }

    value ^= value >> 12U;
    value ^= value << 25U;
    value ^= value >> 27U;
    *state = value;
    return value * UINT64_C(0x2545F4914F6CDD1D);
}

static bool is_valid_pattern(const char *pattern)
{
    return strcmp(pattern, "sequential") == 0 ||
           strcmp(pattern, "random") == 0 ||
           strcmp(pattern, "locality") == 0;
}

static size_t get_hot_page_count(size_t page_count)
{
    if (page_count < 5U)
    {
        return page_count;
    }

    return page_count / 5U + (page_count % 5U != 0U ? 1U : 0U);
}

static uint64_t generate_page_number(size_t index, size_t page_count,
                                     size_t hot_page_count,
                                     const char *pattern, uint64_t *seed)
{
    if (strcmp(pattern, "sequential") == 0)
    {
        return (uint64_t)(index % page_count);
    }

    if (strcmp(pattern, "random") == 0)
    {
        return next_random_value(seed) % (uint64_t)page_count;
    }

    if (next_random_value(seed) % 100U < 85U)
    {
        return next_random_value(seed) % (uint64_t)hot_page_count;
    }

    return next_random_value(seed) % (uint64_t)page_count;
}

bool vm_trace_generate(VMTrace *trace, size_t count, size_t page_count,
                       const char *pattern, uint64_t seed,
                       char *error, size_t error_capacity)
{
    size_t hot_page_count;

    if (trace == NULL || pattern == NULL)
    {
        set_error_message(error, error_capacity, "trace or pattern is null");
        return false;
    }

    if (page_count == 0U)
    {
        set_error_message(error, error_capacity,
                          "page count must be greater than zero");
        return false;
    }

    if (!is_valid_pattern(pattern))
    {
        set_error_message(error, error_capacity,
                          "pattern must be sequential, random, or locality");
        return false;
    }

    hot_page_count = get_hot_page_count(page_count);

    for (size_t i = 0U; i < count; i++)
    {
        uint64_t page_number = generate_page_number(
            i, page_count, hot_page_count, pattern, &seed);

        if (!vm_trace_push(trace, page_number, error, error_capacity))
        {
            return false;
        }
    }

    return true;
}

const VMAlgorithmOps *vm_algorithm_by_name(const char *name)
{
    if (name == NULL)
    {
        return NULL;
    }

    if (strcmp(name, VM_FIFO.name) == 0)
    {
        return &VM_FIFO;
    }

    if (strcmp(name, VM_LRU.name) == 0)
    {
        return &VM_LRU;
    }

    if (strcmp(name, VM_OPTIMAL.name) == 0)
    {
        return &VM_OPTIMAL;
    }

    if (strcmp(name, VM_CLOCK.name) == 0)
    {
        return &VM_CLOCK;
    }

    return NULL;
}

const VMAlgorithmOps *const *vm_all_algorithms(size_t *count)
{
    static const VMAlgorithmOps *const algorithms[] = {
        &VM_FIFO,
        &VM_LRU,
        &VM_OPTIMAL,
        &VM_CLOCK
    };

    if (count != NULL)
    {
        *count = sizeof(algorithms) / sizeof(algorithms[0]);
    }

    return algorithms;
}

static bool allocate_page_table(PageTable *table, size_t trace_length)
{
    size_t capacity = trace_length == 0U ? 1U : trace_length;

    if (capacity > SIZE_MAX / sizeof(*table->entries))
    {
        return false;
    }

    table->entries = calloc(capacity, sizeof(*table->entries));
    if (table->entries == NULL)
    {
        return false;
    }

    table->capacity = capacity;
    return true;
}

static PageTableEntry *find_page_entry(PageTable *table, uint64_t page_number,
                                       bool create)
{
    for (size_t i = 0U; i < table->capacity; i++)
    {
        PageTableEntry *entry = &table->entries[i];

        if (entry->occupied && entry->page_number == page_number)
        {
            return entry;
        }

        if (!entry->occupied && create)
        {
            entry->occupied = true;
            entry->valid = false;
            entry->page_number = page_number;
            entry->frame_number = SIZE_MAX;
            return entry;
        }
    }

    return NULL;
}

static size_t find_free_frame(const VMState *state)
{
    for (size_t i = 0U; i < state->frame_count; i++)
    {
        if (!state->frames[i].occupied)
        {
            return i;
        }
    }

    return SIZE_MAX;
}

static void save_frame_snapshot(const VMState *state, uint64_t *snapshot)
{
    for (size_t i = 0U; i < state->frame_count; i++)
    {
        snapshot[i] = state->frames[i].occupied
                          ? state->frames[i].page_number
                          : UINT64_MAX;
    }
}

static bool allocate_timeline(VMResult *result, size_t access_count,
                              size_t frame_count, char *error,
                              size_t error_capacity)
{
    if (access_count == 0U)
    {
        result->timeline_enabled = true;
        return true;
    }

    if (access_count > SIZE_MAX / sizeof(*result->events) ||
        frame_count > SIZE_MAX / access_count ||
        access_count * frame_count >
            SIZE_MAX / sizeof(*result->frame_snapshots))
    {
        set_error_message(error, error_capacity,
                          "timeline is too large to capture");
        return false;
    }

    result->events = calloc(access_count, sizeof(*result->events));
    result->frame_snapshots = malloc(access_count * frame_count *
                                     sizeof(*result->frame_snapshots));
    if (result->events == NULL || result->frame_snapshots == NULL)
    {
        set_error_message(error, error_capacity,
                          "out of memory while capturing timeline");
        vm_result_free(result);
        return false;
    }

    result->timeline_enabled = true;
    return true;
}

static bool is_valid_frame_mapping(const VMState *state,
                                   const PageTableEntry *entry,
                                   uint64_t page_number)
{
    if (entry == NULL || !entry->valid ||
        entry->frame_number >= state->frame_count)
    {
        return false;
    }

    return state->frames[entry->frame_number].occupied &&
           state->frames[entry->frame_number].page_number == page_number;
}

static void record_page_hit(VMState *state, VMAccessEvent *event,
                            size_t frame_number)
{
    state->frames[frame_number].last_used = state->logical_clock;
    state->frames[frame_number].referenced = true;
    state->hits++;
    event->hit = true;
    event->frame_index = frame_number;
    (void)snprintf(event->reason, sizeof(event->reason),
                   "page already resident");
}

static bool replace_page(VMState *state, const VMTrace *trace,
                         const VMAlgorithmOps *algorithm,
                         size_t access_number, VMAccessEvent *event,
                         char *error, size_t error_capacity)
{
    size_t frame_number = find_free_frame(state);

    if (frame_number == SIZE_MAX)
    {
        frame_number = algorithm->choose_victim_frame(
            state, trace->pages, trace->length, access_number + 1U,
            event->reason, sizeof(event->reason));

        if (frame_number >= state->frame_count ||
            !state->frames[frame_number].occupied)
        {
            set_error_message(error, error_capacity,
                              "replacement algorithm returned an invalid frame");
            return false;
        }

        PageTableEntry *old_entry = find_page_entry(
            &state->page_table, state->frames[frame_number].page_number, false);
        if (old_entry == NULL || !old_entry->valid ||
            old_entry->frame_number != frame_number)
        {
            set_error_message(error, error_capacity,
                              "page table/frame mapping is invalid");
            return false;
        }

        old_entry->valid = false;
        old_entry->frame_number = SIZE_MAX;
        event->evicted = true;
        event->evicted_page = state->frames[frame_number].page_number;
        state->evictions++;
    }
    else
    {
        (void)snprintf(event->reason, sizeof(event->reason),
                       "empty frame available");
    }

    PageTableEntry *new_entry = find_page_entry(
        &state->page_table, event->page_number, true);
    if (new_entry == NULL)
    {
        set_error_message(error, error_capacity, "page table is full");
        return false;
    }

    state->frames[frame_number].page_number = event->page_number;
    state->frames[frame_number].occupied = true;
    state->frames[frame_number].last_used = state->logical_clock;
    state->frames[frame_number].referenced = true;
    new_entry->frame_number = frame_number;
    new_entry->valid = true;
    event->frame_index = frame_number;
    return true;
}

static bool process_page_access(VMState *state, const VMTrace *trace,
                                const VMAlgorithmOps *algorithm,
                                size_t access_number, VMAccessEvent *event,
                                char *error, size_t error_capacity)
{
    PageTableEntry *entry = find_page_entry(
        &state->page_table, event->page_number, false);

    state->logical_clock++;

    if (entry != NULL && entry->valid)
    {
        if (!is_valid_frame_mapping(state, entry, event->page_number))
        {
            set_error_message(error, error_capacity,
                              "page table/frame mapping is invalid");
            return false;
        }

        record_page_hit(state, event, entry->frame_number);
        return true;
    }

    state->faults++;
    return replace_page(state, trace, algorithm, access_number,
                        event, error, error_capacity);
}

bool vm_run(const VMTrace *trace, size_t frame_count,
            const VMAlgorithmOps *algorithm, bool capture_timeline,
            VMResult *result, char *error, size_t error_capacity)
{
    VMState state;
    double start_time;

    if (trace == NULL || result == NULL || algorithm == NULL ||
        algorithm->choose_victim_frame == NULL)
    {
        set_error_message(error, error_capacity,
                          "trace, result, and algorithm are required");
        return false;
    }

    if (frame_count == 0U)
    {
        set_error_message(error, error_capacity,
                          "frame count must be greater than zero");
        return false;
    }

    memset(result, 0, sizeof(*result));
    memset(&state, 0, sizeof(state));
    state.frame_count = frame_count;
    state.frames = calloc(frame_count, sizeof(*state.frames));

    if (state.frames == NULL || !allocate_page_table(&state.page_table,
                                                      trace->length))
    {
        free(state.frames);
        free(state.page_table.entries);
        set_error_message(error, error_capacity,
                          "out of memory while creating simulation state");
        return false;
    }

    if (capture_timeline && !allocate_timeline(
            result, trace->length, frame_count, error, error_capacity))
    {
        free(state.frames);
        free(state.page_table.entries);
        return false;
    }

    start_time = get_time_in_milliseconds();

    for (size_t access = 0U; access < trace->length; access++)
    {
        VMAccessEvent event;
        memset(&event, 0, sizeof(event));
        event.page_number = trace->pages[access];
        event.frame_index = SIZE_MAX;

        if (!process_page_access(&state, trace, algorithm, access,
                                 &event, error, error_capacity))
        {
            free(state.frames);
            free(state.page_table.entries);
            vm_result_free(result);
            return false;
        }

        if (capture_timeline)
        {
            result->events[access] = event;
            save_frame_snapshot(
                &state, result->frame_snapshots + access * frame_count);
        }
    }

    double finish_time = get_time_in_milliseconds();
    result->elapsed_ms = finish_time >= start_time
                             ? finish_time - start_time
                             : 0.0;
    result->accesses = (uint64_t)trace->length;
    result->hits = state.hits;
    result->faults = state.faults;
    result->evictions = state.evictions;
    result->frame_count = frame_count;
    result->event_count = capture_timeline ? trace->length : 0U;

    free(state.frames);
    free(state.page_table.entries);

    if (!vm_result_check(result, error, error_capacity))
    {
        vm_result_free(result);
        return false;
    }

    return true;
}

bool vm_result_check(const VMResult *result, char *error, size_t error_capacity)
{
    if (result == NULL)
    {
        set_error_message(error, error_capacity, "result pointer is null");
        return false;
    }

    if (result->hits > UINT64_MAX - result->faults ||
        result->hits + result->faults != result->accesses)
    {
        set_error_message(error, error_capacity,
                          "hits + faults must equal accesses");
        return false;
    }

    if (result->evictions > result->faults)
    {
        set_error_message(error, error_capacity,
                          "evictions cannot exceed faults");
        return false;
    }

    if (result->timeline_enabled && result->event_count != result->accesses)
    {
        set_error_message(error, error_capacity,
                          "captured event count differs from accesses");
        return false;
    }

    return true;
}

void vm_result_free(VMResult *result)
{
    if (result != NULL)
    {
        free(result->events);
        free(result->frame_snapshots);
        memset(result, 0, sizeof(*result));
    }
}

void vm_print_timeline(FILE *stream, const VMTrace *trace,
                       const VMResult *result)
{
    if (stream == NULL || trace == NULL || result == NULL ||
        !result->timeline_enabled)
    {
        return;
    }

    (void)fprintf(stream,
                  "\nTimeline (access, page, outcome, frame, victim, decision, frames)\n");

    for (size_t i = 0U; i < result->event_count; i++)
    {
        const VMAccessEvent *event = &result->events[i];
        const uint64_t *snapshot = result->frame_snapshots +
                                   i * result->frame_count;

        (void)fprintf(stream, "%5zu  page=%" PRIu64 "  %-5s  frame=%zu  ",
                      i + 1U, event->page_number,
                      event->hit ? "HIT" : "FAULT", event->frame_index);

        if (event->evicted)
        {
            (void)fprintf(stream, "victim=%" PRIu64 "  ",
                          event->evicted_page);
        }
        else
        {
            (void)fprintf(stream, "victim=--  ");
        }

        (void)fprintf(stream, "decision=%s  frames=[", event->reason);
        for (size_t frame = 0U; frame < result->frame_count; frame++)
        {
            if (frame > 0U)
            {
                (void)fprintf(stream, " ");
            }

            if (snapshot[frame] == UINT64_MAX)
            {
                (void)fprintf(stream, "--");
            }
            else
            {
                (void)fprintf(stream, "%" PRIu64, snapshot[frame]);
            }
        }

        (void)fprintf(stream, "]\n");
    }
}
