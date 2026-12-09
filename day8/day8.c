#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>

#define INPUT_FILE "input/input.txt"
#define MAX_SEED_LENGTH 256
#define PART2_OFFSET UINT64_C(100000000000000)

/*
 * Calculate string length after N extension steps.
 */
static __uint128_t string_length(size_t seed_length, uint64_t n)
{
    return (__uint128_t)seed_length +
           ((__uint128_t)n * (n + 1)) / 2;
}

/*
 * Retrieve a character at a zero-indexed position
 * without generating the entire extended string.
 */
static char get_character(
    const char *seed,
    size_t seed_length,
    uint64_t index)
{
    if (index < seed_length)
        return seed[index];

    /*
     * Find the extension step containing this position.
     */
    uint64_t low = 1;
    uint64_t high = 1;

    while (string_length(seed_length, high) <= index)
        high *= 2;

    while (low < high)
    {
        uint64_t mid = low + (high - low) / 2;

        if (string_length(seed_length, mid) > index)
            high = mid;
        else
            low = mid + 1;
    }

    uint64_t step = low;

    /*
     * Walk backward through the extension steps.
     */
    while (step > 0)
    {
        __uint128_t previous_length =
            (__uint128_t)seed_length +
            ((__uint128_t)(step - 1) * step) / 2;

        /*
         * Check whether the character belongs to
         * the section appended during this step.
         */
        if ((__uint128_t)index >= previous_length)
        {
            uint64_t offset =
                index - (uint64_t)previous_length;

            /*
             * Reverse mapping:
             *
             * Appended position:
             *     previous_length + offset
             *
             * Original position:
             *     2 * step - 2 - offset
             */
            index = 2 * step - 2 - offset;
        }

        step--;
    }

    return seed[index];
}

/*
 * Extract a password from the extended string.
 */
static char *get_password(
    const char *seed,
    size_t seed_length,
    uint64_t password_start,
    size_t password_length)
{
    if (password_start == 0)
        return NULL;

    char *password = malloc(password_length + 1);

    if (password == NULL)
        return NULL;

    for (size_t i = 0; i < password_length; i++)
    {
        password[i] = get_character(
            seed,
            seed_length,
            password_start + i - 1
        );
    }

    password[password_length] = '\0';

    return password;
}

int main(void)
{
    /*
     * Read input file.
     */
    FILE *file = fopen(INPUT_FILE, "r");

    if (file == NULL)
    {
        perror("Failed to open input/input.txt");
        return 1;
    }

    char seed[MAX_SEED_LENGTH];
    uint64_t password_start;
    size_t password_length;

    if (fscanf(file, " Seed: %255s", seed) != 1 ||
        fscanf(file, " Password start: %" SCNu64,
               &password_start) != 1 ||
        fscanf(file, " Password length: %zu",
               &password_length) != 1)
    {
        fprintf(stderr, "Failed to parse input file.\n");
        fclose(file);
        return 1;
    }

    fclose(file);

    if (password_start == 0 || password_length == 0 ||
        password_start > UINT64_MAX - PART2_OFFSET ||
        password_length - 1 > UINT64_MAX - password_start - PART2_OFFSET)
    {
        fprintf(stderr, "Invalid password parameters.\n");
        return 1;
    }

    size_t seed_length = strlen(seed);

    printf("Advent of Code - Day 8\n");
    printf("======================\n\n");

    printf("Seed: %s\n", seed);
    printf("Password start: %" PRIu64 "\n", password_start);
    printf("Password length: %zu\n\n", password_length);

    /*
     * PART 1
     */
    printf("--- Part 1 ---\n");

    char *part1 = get_password(
        seed,
        seed_length,
        password_start,
        password_length
    );

    if (part1 == NULL)
    {
        fprintf(stderr, "Part 1 failed.\n");
        return 1;
    }

    printf("Password: %s\n\n", part1);

    /*
     * PART 2
     *
     * Add 100,000,000,000,000 to Password start.
     */
    printf("--- Part 2 ---\n");

    uint64_t part2_start = password_start + PART2_OFFSET;

    printf("New password start: %" PRIu64 "\n",
           part2_start);

    char *part2 = get_password(
        seed,
        seed_length,
        part2_start,
        password_length
    );

    if (part2 == NULL)
    {
        fprintf(stderr, "Part 2 failed.\n");
        free(part1);
        return 1;
    }

    printf("Password: %s\n", part2);

    /*
     * Cleanup.
     */
    free(part1);
    free(part2);

    return 0;
}