#include "core/vm.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#define ERROR_CAPACITY 512U
#define TOKEN_CAPACITY 128U

static bool parse_positive_size(const char *text, size_t *value)
{
    char *end = NULL;
    unsigned long long parsed;

    if (text == NULL || *text == '\0' || *text == '-')
    {
        return false;
    }

    errno = 0;
    parsed = strtoull(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || parsed == 0ULL ||
        parsed > (unsigned long long)SIZE_MAX)
    {
        return false;
    }

    *value = (size_t)parsed;
    return true;
}

static bool push_token(VMTrace *trace, char *token, size_t *length,
                       char *error, size_t error_capacity)
{
    char *end = NULL;
    unsigned long long parsed;

    if (*length == 0U)
    {
        return true;
    }

    token[*length] = '\0';
    if (token[0] == '-')
    {
        (void)snprintf(error, error_capacity,
                       "page numbers cannot be negative: %s", token);
        return false;
    }

    errno = 0;
    parsed = strtoull(token, &end, 10);
    if (errno == ERANGE || end == token || *end != '\0')
    {
        (void)snprintf(error, error_capacity,
                       "invalid page number: %s", token);
        return false;
    }

    if (!vm_trace_push(trace, (uint64_t)parsed, error, error_capacity))
    {
        return false;
    }

    *length = 0U;
    return true;
}

static bool read_trace(VMTrace *trace, char *error, size_t error_capacity)
{
    char token[TOKEN_CAPACITY];
    size_t length = 0U;
    int character;

    while ((character = fgetc(stdin)) != EOF)
    {
        if (isspace((unsigned char)character) || character == ',')
        {
            if (!push_token(trace, token, &length, error, error_capacity))
            {
                return false;
            }
            continue;
        }

        if (length + 1U >= sizeof(token))
        {
            (void)snprintf(error, error_capacity,
                           "page number is too long");
            return false;
        }

        token[length++] = (char)character;
    }

    if (ferror(stdin) != 0)
    {
        (void)snprintf(error, error_capacity, "cannot read trace input");
        return false;
    }

    if (!push_token(trace, token, &length, error, error_capacity))
    {
        return false;
    }

    if (trace->length == 0U)
    {
        (void)snprintf(error, error_capacity,
                       "enter at least one page reference");
        return false;
    }

    return true;
}

static void write_json_string(FILE *stream, const char *text)
{
    (void)fputc('"', stream);
    for (const unsigned char *character =
             (const unsigned char *)text;
         *character != '\0'; character++)
    {
        if (*character == '"' || *character == '\\')
        {
            (void)fputc('\\', stream);
            (void)fputc((int)*character, stream);
        }
        else if (*character == '\n')
        {
            (void)fputs("\\n", stream);
        }
        else if (*character == '\r')
        {
            (void)fputs("\\r", stream);
        }
        else if (*character == '\t')
        {
            (void)fputs("\\t", stream);
        }
        else if (*character < 0x20U)
        {
            (void)fprintf(stream, "\\u%04x", (unsigned int)*character);
        }
        else
        {
            (void)fputc((int)*character, stream);
        }
    }
    (void)fputc('"', stream);
}

static void write_result(const VMResult *result, const char *algorithm_name)
{
    (void)printf("{\"algorithm\":");
    write_json_string(stdout, algorithm_name);
    (void)printf(",\"accesses\":%" PRIu64
                 ",\"hits\":%" PRIu64
                 ",\"faults\":%" PRIu64
                 ",\"evictions\":%" PRIu64
                 ",\"elapsed_ms\":%.6f,\"steps\":[",
                 result->accesses, result->hits, result->faults,
                 result->evictions, result->elapsed_ms);

    for (size_t index = 0U; index < result->event_count; index++)
    {
        const VMAccessEvent *event = &result->events[index];
        if (index > 0U)
        {
            (void)fputc(',', stdout);
        }

        (void)printf("{\"page\":%" PRIu64
                     ",\"hit\":%s,\"evicted\":%s",
                     event->page_number, event->hit ? "true" : "false",
                     event->evicted ? "true" : "false");
        if (event->evicted)
        {
            (void)printf(",\"evicted_page\":%" PRIu64,
                         event->evicted_page);
        }
        else
        {
            (void)fputs(",\"evicted_page\":null", stdout);
        }
        (void)fputs(",\"reason\":", stdout);
        write_json_string(stdout, event->reason);
        (void)fputs(",\"frames\":[", stdout);

        for (size_t frame = 0U; frame < result->frame_count; frame++)
        {
            uint64_t page = result->frame_snapshots[
                index * result->frame_count + frame];
            if (frame > 0U)
            {
                (void)fputc(',', stdout);
            }
            if (page == UINT64_MAX)
            {
                (void)fputs("null", stdout);
            }
            else
            {
                (void)printf("%" PRIu64, page);
            }
        }
        (void)fputs("]}", stdout);
    }

    (void)fputs("]}\n", stdout);
}

int main(int argc, char **argv)
{
    const VMAlgorithmOps *algorithm = NULL;
    size_t frame_count = 0U;
    VMTrace trace;
    VMResult result;
    char error[ERROR_CAPACITY] = {0};

    for (int index = 1; index < argc; index++)
    {
        if (strcmp(argv[index], "--algorithm") == 0 && index + 1 < argc)
        {
            algorithm = vm_algorithm_by_name(argv[++index]);
        }
        else if (strcmp(argv[index], "--frames") == 0 && index + 1 < argc)
        {
            if (!parse_positive_size(argv[++index], &frame_count))
            {
                (void)fprintf(stderr, "frames must be a positive integer\n");
                return EXIT_FAILURE;
            }
        }
        else
        {
            (void)fprintf(stderr, "unknown or incomplete option: %s\n",
                          argv[index]);
            return EXIT_FAILURE;
        }
    }

    if (algorithm == NULL || frame_count == 0U)
    {
        (void)fprintf(stderr,
                      "usage: vm_gui --algorithm fifo|lru|optimal|clock "
                      "--frames N < page-references.txt\n");
        return EXIT_FAILURE;
    }

    vm_trace_init(&trace);
    if (!read_trace(&trace, error, sizeof(error)))
    {
        (void)fprintf(stderr, "Trace error: %s\n", error);
        vm_trace_free(&trace);
        return EXIT_FAILURE;
    }

    if (!vm_run(&trace, frame_count, algorithm, true, &result,
                error, sizeof(error)))
    {
        (void)fprintf(stderr, "Simulation error: %s\n", error);
        vm_trace_free(&trace);
        return EXIT_FAILURE;
    }

    write_result(&result, algorithm->name);
    const bool output_ok = fflush(stdout) == 0;
    vm_result_free(&result);
    vm_trace_free(&trace);
    return output_ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
