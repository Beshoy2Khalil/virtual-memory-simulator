#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    size_t pages;
    const char *pattern;
    uint64_t seed;
    bool csv;
} Options;

typedef struct {
    unsigned long vm_size_kb;
    unsigned long vm_rss_kb;
} ProcMemory;

static uint64_t get_next_random_value(uint64_t *state) {
    uint64_t value = *state;
    if (value == 0U) value = UINT64_C(0x9E3779B97F4A7C15);
    value ^= value >> 12U;
    value ^= value << 25U;
    value ^= value >> 27U;
    *state = value;
    return value * UINT64_C(0x2545F4914F6CDD1D);
}

static bool parse_page_count(const char *text, size_t *value) {
    if (text == NULL || *text == '\0' || *text == '-') return false;
    errno = 0;
    char *end = NULL;
    const unsigned long long parsed = strtoull(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || parsed == 0ULL ||
        parsed > (unsigned long long)SIZE_MAX) return false;
    *value = (size_t)parsed;
    return true;
}

static bool parse_random_seed(const char *text, uint64_t *value) {
    if (text == NULL || *text == '\0' || *text == '-') return false;
    errno = 0;
    char *end = NULL;
    const unsigned long long parsed = strtoull(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0') return false;
    *value = (uint64_t)parsed;
    return true;
}

static void print_help(const char *program) {
    (void)fprintf(stderr,
        "Usage: %s [--pages N] [--pattern sequential|random] [--seed N] [--csv]\n"
        "Maps an anonymous region, touches one byte in each system page, and reports actual Linux counters.\n",
        program);
}

static bool parse_options(int argc, char **argv, Options *options) {
    options->pages = 2048U;
    options->pattern = "sequential";
    options->seed = 2026U;
    options->csv = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--csv") == 0) {
            options->csv = true;
            continue;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_help(argv[0]);
            return false;
        }
        if (i + 1 >= argc) return false;
        const char *value = argv[++i];
        if (strcmp(argv[i - 1], "--pages") == 0) {
            if (!parse_page_count(value, &options->pages)) return false;
        } else if (strcmp(argv[i - 1], "--pattern") == 0) {
            options->pattern = value;
        } else if (strcmp(argv[i - 1], "--seed") == 0) {
            if (!parse_random_seed(value, &options->seed)) return false;
        } else {
            return false;
        }
    }
    return strcmp(options->pattern, "sequential") == 0 || strcmp(options->pattern, "random") == 0;
}

static ProcMemory read_process_memory(void) {
    ProcMemory memory = {0UL, 0UL};
    FILE *file = fopen("/proc/self/status", "r");
    if (file == NULL) return memory;
    char line[256];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (sscanf(line, "VmSize: %lu kB", &memory.vm_size_kb) == 1) continue;
        if (sscanf(line, "VmRSS: %lu kB", &memory.vm_rss_kb) == 1) continue;
    }
    (void)fclose(file);
    return memory;
}

static double calculate_elapsed_milliseconds(const struct timespec *start, const struct timespec *finish) {
    const double seconds = (double)(finish->tv_sec - start->tv_sec);
    const double nanoseconds = (double)(finish->tv_nsec - start->tv_nsec) / 1000000000.0;
    return (seconds + nanoseconds) * 1000.0;
}

int main(int argc, char **argv) {
    if (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        print_help(argv[0]);
        return EXIT_SUCCESS;
    }
    Options options;
    if (!parse_options(argc, argv, &options)) {
        if (argc == 1 || (argc > 1 && strcmp(argv[1], "--help") != 0 && strcmp(argv[1], "-h") != 0)) {
            print_help(argv[0]);
        }
        return EXIT_FAILURE;
    }

    const long page_size_long = sysconf(_SC_PAGESIZE);
    if (page_size_long <= 0) {
        (void)fprintf(stderr, "sysconf(_SC_PAGESIZE) failed.\n");
        return EXIT_FAILURE;
    }
    const size_t page_size = (size_t)page_size_long;
    if (options.pages > SIZE_MAX / page_size) {
        (void)fprintf(stderr, "Requested mapping is too large.\n");
        return EXIT_FAILURE;
    }
    const size_t bytes = options.pages * page_size;
    const int flags = MAP_PRIVATE | MAP_ANONYMOUS;
    unsigned char *region = (unsigned char *)mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                                                 flags, -1, 0);
    if (region == MAP_FAILED) {
        (void)fprintf(stderr, "mmap failed: %s\n", strerror(errno));
        return EXIT_FAILURE;
    }

    size_t *order = (size_t *)malloc(options.pages * sizeof(*order));
    if (order == NULL) {
        (void)fprintf(stderr, "Could not allocate page-order array.\n");
        (void)munmap(region, bytes);
        return EXIT_FAILURE;
    }
    for (size_t i = 0U; i < options.pages; ++i) order[i] = i;
    if (strcmp(options.pattern, "random") == 0) {
        uint64_t random_state = options.seed;
        for (size_t i = options.pages; i > 1U; --i) {
            const size_t j = (size_t)(get_next_random_value(&random_state) % (uint64_t)i);
            const size_t temp = order[i - 1U];
            order[i - 1U] = order[j];
            order[j] = temp;
        }
    }

    struct rusage before_usage;
    struct rusage after_usage;
    if (getrusage(RUSAGE_SELF, &before_usage) != 0) {
        (void)fprintf(stderr, "getrusage before touch failed: %s\n", strerror(errno));
        free(order);
        (void)munmap(region, bytes);
        return EXIT_FAILURE;
    }
    const ProcMemory before_memory = read_process_memory();
    struct timespec start;
    struct timespec finish;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        (void)fprintf(stderr, "clock_gettime failed: %s\n", strerror(errno));
        free(order);
        (void)munmap(region, bytes);
        return EXIT_FAILURE;
    }

    volatile uint64_t checksum = 0U;
    for (size_t i = 0U; i < options.pages; ++i) {
        const size_t offset = order[i] * page_size;
        region[offset] = (unsigned char)((order[i] % 251U) + 1U);
        checksum += region[offset];
    }

    if (clock_gettime(CLOCK_MONOTONIC, &finish) != 0 ||
        getrusage(RUSAGE_SELF, &after_usage) != 0) {
        (void)fprintf(stderr, "Failed to read post-touch counters: %s\n", strerror(errno));
        free(order);
        (void)munmap(region, bytes);
        return EXIT_FAILURE;
    }
    const ProcMemory after_memory = read_process_memory();
    const long minor_faults = after_usage.ru_minflt - before_usage.ru_minflt;
    const long major_faults = after_usage.ru_majflt - before_usage.ru_majflt;
    const double milliseconds = calculate_elapsed_milliseconds(&start, &finish);

    if (options.csv) {
        (void)printf("pattern,pages,page_size_bytes,mapped_bytes,elapsed_ms,minor_faults,major_faults,vm_size_kb_before,rss_kb_before,vm_size_kb_after,rss_kb_after,checksum\n");
        (void)printf("%s,%zu,%zu,%zu,%.6f,%ld,%ld,%lu,%lu,%lu,%lu,%" PRIu64 "\n",
                     options.pattern, options.pages, page_size, bytes, milliseconds,
                     minor_faults, major_faults, before_memory.vm_size_kb,
                     before_memory.vm_rss_kb, after_memory.vm_size_kb,
                     after_memory.vm_rss_kb, (uint64_t)checksum);
    } else {
        (void)printf("Linux mmap first-touch experiment\n");
        (void)printf("Pattern: %s | pages: %zu | page size: %zu bytes | mapping: %zu bytes\n",
                     options.pattern, options.pages, page_size, bytes);
        (void)printf("Touch time: %.6f ms | minor faults: %ld | major faults: %ld\n",
                     milliseconds, minor_faults, major_faults);
        (void)printf("/proc/self/status VmSize: %lu -> %lu kB | VmRSS: %lu -> %lu kB\n",
                     before_memory.vm_size_kb, after_memory.vm_size_kb,
                     before_memory.vm_rss_kb, after_memory.vm_rss_kb);
        (void)printf("Checksum: %" PRIu64 "\n", (uint64_t)checksum);
        (void)printf("Note: OS-level counters depend on the Linux kernel, page size, and memory policy.\n");
    }

    free(order);
    if (munmap(region, bytes) != 0) {
        (void)fprintf(stderr, "munmap failed: %s\n", strerror(errno));
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
