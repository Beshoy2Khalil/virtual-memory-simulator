#include "core/vm.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#define ERROR_CAPACITY 512U

typedef struct
{
    size_t *values;
    size_t count;
    size_t capacity;
} FrameList;

typedef struct
{
    const char *algorithm_name;
    const char *trace_path;
    const char *write_trace_path;
    const char *csv_path;
    const char *pattern;
    size_t generated_count;
    size_t generated_pages;
    uint64_t seed;
    bool generate_trace;
    bool show_timeline;
    FrameList frames;
} CommandOptions;

static void print_help(FILE *stream)
{
    (void)fprintf(stream,
                  "Virtual Memory Simulator (CET212)\n"
                  "Usage:\n"
                  "  vm_sim --algorithm fifo|lru|optimal|clock|all "
                  "--frames 3[,4,...] --trace FILE [options]\n"
                  "  vm_sim --algorithm all --frames 2,4,8 --generate 1000 "
                  "--pattern locality --pages 32 [options]\n\n"
                  "Options:\n"
                  "  --algorithm NAME   Replacement algorithm; default: all\n"
                  "  --frames LIST      Positive frame counts; default: 3\n"
                  "  --trace FILE       Read non-negative page numbers\n"
                  "  --generate N       Generate N page accesses\n"
                  "  --pattern NAME     sequential, random, or locality\n"
                  "  --pages N          Number of generated page IDs; default: 32\n"
                  "  --seed N           Random seed; default: 2026\n"
                  "  --write-trace FILE Save a generated trace\n"
                  "  --csv FILE         Write CSV output, or use - for stdout\n"
                  "  --timeline         Show every access and frame state\n"
                  "  --help             Show this help\n");
}

static bool parse_unsigned_number(const char *text, uint64_t *value)
{
    char *end;
    unsigned long long parsed;

    if (text == NULL || *text == '\0' || *text == '-')
    {
        return false;
    }

    errno = 0;
    parsed = strtoull(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0')
    {
        return false;
    }

    if (value != NULL)
    {
        *value = (uint64_t)parsed;
    }

    return true;
}

static bool add_frame_count(FrameList *frames, size_t frame_count)
{
    size_t new_capacity;
    size_t *new_values;

    for (size_t i = 0U; i < frames->count; i++)
    {
        if (frames->values[i] == frame_count)
        {
            return true;
        }
    }

    if (frames->count == frames->capacity)
    {
        new_capacity = frames->capacity == 0U ? 4U : frames->capacity * 2U;
        if (new_capacity < frames->capacity ||
            new_capacity > SIZE_MAX / sizeof(*frames->values))
        {
            return false;
        }

        new_values = realloc(frames->values,
                             new_capacity * sizeof(*new_values));
        if (new_values == NULL)
        {
            return false;
        }

        frames->values = new_values;
        frames->capacity = new_capacity;
    }

    frames->values[frames->count] = frame_count;
    frames->count++;
    return true;
}

static bool parse_frame_list(const char *text, FrameList *frames)
{
    const char *cursor = text;

    while (*cursor != '\0')
    {
        char *end;
        unsigned long long parsed;

        while (isspace((unsigned char)*cursor))
        {
            cursor++;
        }

        if (*cursor == '\0' || *cursor == ',')
        {
            return false;
        }

        errno = 0;
        parsed = strtoull(cursor, &end, 10);
        if (errno == ERANGE || end == cursor || parsed == 0ULL ||
            parsed > (unsigned long long)SIZE_MAX)
        {
            return false;
        }

        if (!add_frame_count(frames, (size_t)parsed))
        {
            return false;
        }

        cursor = end;
        while (isspace((unsigned char)*cursor))
        {
            cursor++;
        }

        if (*cursor == ',')
        {
            cursor++;
            continue;
        }

        if (*cursor != '\0')
        {
            return false;
        }
    }

    return frames->count > 0U;
}

static bool parse_command_line(int argc, char **argv,
                               CommandOptions *options)
{
    memset(options, 0, sizeof(*options));
    options->algorithm_name = "all";
    options->pattern = "locality";
    options->generated_pages = 32U;
    options->seed = UINT64_C(2026);

    if (!add_frame_count(&options->frames, 3U))
    {
        return false;
    }

    for (int index = 1; index < argc; index++)
    {
        const char *argument = argv[index];
        const char *value;

        if (strcmp(argument, "--timeline") == 0)
        {
            options->show_timeline = true;
            continue;
        }

        if (index + 1 >= argc)
        {
            (void)fprintf(stderr, "Missing value after %s\n", argument);
            return false;
        }

        value = argv[++index];

        if (strcmp(argument, "--algorithm") == 0 ||
            strcmp(argument, "--algo") == 0)
        {
            options->algorithm_name = value;
        }
        else if (strcmp(argument, "--frames") == 0)
        {
            free(options->frames.values);
            memset(&options->frames, 0, sizeof(options->frames));
            if (!parse_frame_list(value, &options->frames))
            {
                (void)fprintf(stderr, "Invalid --frames list: %s\n", value);
                return false;
            }
        }
        else if (strcmp(argument, "--trace") == 0)
        {
            options->trace_path = value;
        }
        else if (strcmp(argument, "--generate") == 0)
        {
            uint64_t count;
            if (!parse_unsigned_number(value, &count) ||
                count > (uint64_t)SIZE_MAX)
            {
                (void)fprintf(stderr, "Invalid --generate count: %s\n", value);
                return false;
            }

            options->generated_count = (size_t)count;
            options->generate_trace = true;
        }
        else if (strcmp(argument, "--pattern") == 0)
        {
            options->pattern = value;
        }
        else if (strcmp(argument, "--pages") == 0)
        {
            uint64_t page_count;
            if (!parse_unsigned_number(value, &page_count) ||
                page_count == 0U || page_count > (uint64_t)SIZE_MAX)
            {
                (void)fprintf(stderr, "Invalid --pages count: %s\n", value);
                return false;
            }

            options->generated_pages = (size_t)page_count;
        }
        else if (strcmp(argument, "--seed") == 0)
        {
            if (!parse_unsigned_number(value, &options->seed))
            {
                (void)fprintf(stderr, "Invalid --seed value: %s\n", value);
                return false;
            }
        }
        else if (strcmp(argument, "--write-trace") == 0)
        {
            options->write_trace_path = value;
        }
        else if (strcmp(argument, "--csv") == 0)
        {
            options->csv_path = value;
        }
        else
        {
            (void)fprintf(stderr, "Unknown option: %s\n", argument);
            return false;
        }
    }

    if (options->generate_trace == (options->trace_path != NULL))
    {
        (void)fprintf(stderr,
                      "Choose exactly one of --trace FILE or --generate N.\n");
        return false;
    }

    if (options->write_trace_path != NULL && !options->generate_trace)
    {
        (void)fprintf(stderr,
                      "--write-trace can only be used with --generate.\n");
        return false;
    }

    if (strcmp(options->algorithm_name, "all") != 0 &&
        vm_algorithm_by_name(options->algorithm_name) == NULL)
    {
        (void)fprintf(stderr, "Unknown algorithm: %s\n",
                      options->algorithm_name);
        return false;
    }

    if (options->show_timeline &&
        (options->frames.count != 1U ||
         strcmp(options->algorithm_name, "all") == 0))
    {
        (void)fprintf(stderr,
                      "--timeline needs one algorithm and one frame count.\n");
        return false;
    }

    if (options->show_timeline && options->csv_path != NULL &&
        strcmp(options->csv_path, "-") == 0)
    {
        (void)fprintf(stderr,
                      "Do not combine --timeline with --csv -.\n");
        return false;
    }

    return true;
}

static void write_csv_text(FILE *stream, const char *text)
{
    bool needs_quotes = false;

    for (const char *character = text; *character != '\0'; character++)
    {
        if (*character == ',' || *character == '"' ||
            *character == '\n' || *character == '\r')
        {
            needs_quotes = true;
        }
    }

    if (!needs_quotes)
    {
        (void)fputs(text, stream);
        return;
    }

    (void)fputc('"', stream);
    for (const char *character = text; *character != '\0'; character++)
    {
        if (*character == '"')
        {
            (void)fputc('"', stream);
        }
        (void)fputc(*character, stream);
    }
    (void)fputc('"', stream);
}

static const char *get_workload_name(const CommandOptions *options)
{
    if (options->trace_path != NULL)
    {
        const char *name = options->trace_path;

        for (const char *character = options->trace_path;
             *character != '\0'; character++)
        {
            if (*character == '/' || *character == '\\')
            {
                name = character + 1;
            }
        }

        return name;
    }

    return options->pattern;
}

static void print_result(FILE *stream, bool csv, const char *workload,
                         const VMAlgorithmOps *algorithm, size_t frame_count,
                         const VMResult *result)
{
    double hit_ratio = result->accesses == 0U
                           ? 0.0
                           : (double)result->hits / (double)result->accesses;
    double fault_rate = result->accesses == 0U
                            ? 0.0
                            : (double)result->faults /
                                  (double)result->accesses;

    if (csv)
    {
        write_csv_text(stream, workload);
        (void)fprintf(stream,
                      ",%s,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64
                      ",%" PRIu64 ",%.8f,%.8f,%.6f\n",
                      algorithm->name, frame_count, result->accesses,
                      result->hits, result->faults, result->evictions,
                      hit_ratio, fault_rate, result->elapsed_ms);
        return;
    }

    (void)fprintf(stream,
                  "%-8s %6zu %9" PRIu64 " %9" PRIu64 " %9" PRIu64
                  " %9" PRIu64 " %9.2f %9.2f %10.4f\n",
                  algorithm->name, frame_count, result->accesses,
                  result->hits, result->faults, result->evictions,
                  hit_ratio * 100.0, fault_rate * 100.0,
                  result->elapsed_ms);
}

static bool load_trace_from_options(const CommandOptions *options,
                                    VMTrace *trace, char *error,
                                    size_t error_capacity)
{
    if (options->generate_trace)
    {
        if (!vm_trace_generate(trace, options->generated_count,
                               options->generated_pages, options->pattern,
                               options->seed, error, error_capacity))
        {
            return false;
        }

        if (options->write_trace_path != NULL &&
            !vm_trace_write_file(trace, options->write_trace_path,
                                 error, error_capacity))
        {
            return false;
        }

        return true;
    }

    return vm_trace_load_file(trace, options->trace_path,
                              error, error_capacity);
}

static bool run_all_requested_simulations(const CommandOptions *options,
                                          const VMTrace *trace,
                                          FILE *output, bool csv,
                                          char *error, size_t error_capacity)
{
    size_t algorithm_count;
    const VMAlgorithmOps *const *algorithms = vm_all_algorithms(
        &algorithm_count);
    size_t run_count = strcmp(options->algorithm_name, "all") == 0
                           ? algorithm_count
                           : 1U;

    for (size_t algorithm_index = 0U;
         algorithm_index < run_count; algorithm_index++)
    {
        const VMAlgorithmOps *algorithm = strcmp(options->algorithm_name,
                                                  "all") == 0
                                              ? algorithms[algorithm_index]
                                              : vm_algorithm_by_name(
                                                    options->algorithm_name);

        for (size_t frame_index = 0U;
             frame_index < options->frames.count; frame_index++)
        {
            VMResult result;
            size_t frame_count = options->frames.values[frame_index];

            if (!vm_run(trace, frame_count, algorithm,
                        options->show_timeline, &result,
                        error, error_capacity))
            {
                return false;
            }

            if (options->show_timeline)
            {
                vm_print_timeline(stdout, trace, &result);
            }

            print_result(output, csv, get_workload_name(options),
                         algorithm, frame_count, &result);
            vm_result_free(&result);
        }
    }

    return true;
}

int main(int argc, char **argv)
{
    CommandOptions options;
    VMTrace trace;
    char error[ERROR_CAPACITY] = {0};
    FILE *output = stdout;
    bool csv_output;

    for (int index = 1; index < argc; index++)
    {
        if (strcmp(argv[index], "--help") == 0 ||
            strcmp(argv[index], "-h") == 0)
        {
            print_help(stdout);
            return EXIT_SUCCESS;
        }
    }

    if (!parse_command_line(argc, argv, &options))
    {
        free(options.frames.values);
        print_help(stderr);
        return EXIT_FAILURE;
    }

    vm_trace_init(&trace);
    if (!load_trace_from_options(&options, &trace,
                                 error, sizeof(error)))
    {
        (void)fprintf(stderr, "Trace error: %s\n", error);
        vm_trace_free(&trace);
        free(options.frames.values);
        return EXIT_FAILURE;
    }

    csv_output = options.csv_path != NULL;
    if (csv_output && strcmp(options.csv_path, "-") != 0)
    {
        output = fopen(options.csv_path, "w");
        if (output == NULL)
        {
            (void)fprintf(stderr, "Cannot write CSV '%s': %s\n",
                          options.csv_path, strerror(errno));
            vm_trace_free(&trace);
            free(options.frames.values);
            return EXIT_FAILURE;
        }
    }

    if (csv_output)
    {
        (void)fprintf(output,
                      "workload,algorithm,frames,accesses,hits,faults,"
                      "evictions,hit_ratio,fault_rate,elapsed_ms\n");
    }
    else
    {
        (void)fprintf(output, "Workload: %s | accesses: %zu\n",
                      get_workload_name(&options), trace.length);
        (void)fprintf(output,
                      "Algorithm   Frames  Accesses      Hits    Faults "
                      "Evictions      Hit%%    Fault%%  Elapsed ms\n");
    }

    if (!run_all_requested_simulations(&options, &trace, output,
                                       csv_output, error, sizeof(error)))
    {
        (void)fprintf(stderr, "Simulation error: %s\n", error);
        if (output != stdout)
        {
            (void)fclose(output);
        }
        vm_trace_free(&trace);
        free(options.frames.values);
        return EXIT_FAILURE;
    }

    bool output_ok = fflush(output) == 0;
    if (output != stdout && fclose(output) != 0)
    {
        output_ok = false;
    }

    vm_trace_free(&trace);
    free(options.frames.values);

    if (!output_ok)
    {
        (void)fprintf(stderr, "Error while writing output.\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
