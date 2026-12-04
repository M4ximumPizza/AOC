#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_LINE 100000

int minimum_instructions(const char *barcode, int len) {
    for (int k = 1; k <= len; k++) {
        char *pattern = calloc(k, sizeof(char));

        if (!pattern)
            return -1;

        int valid = 1;

        for (int i = 0; i < len; i++) {
            if (barcode[i] == '?')
                continue;

            int pos = i % k;

            if (pattern[pos] == '\0') {
                pattern[pos] = barcode[i];
            } else if (pattern[pos] != barcode[i]) {
                valid = 0;
                break;
            }
        }

        free(pattern);

        if (valid)
            return k;
    }

    return 1;
}

int main(void) {
    FILE *file = fopen("input/input.txt", "r");

    if (!file) {
        perror("Failed to open input/input.txt");
        return 1;
    }

    char line[MAX_LINE];

    long long part1 = 0;
    int count = 0;

    // Dynamically allocated buffer for the giant barcode.
    size_t capacity = 65536;
    size_t length = 0;

    char *barcode = malloc(capacity);

    if (!barcode) {
        perror("Memory allocation failed");
        fclose(file);
        return 1;
    }

    // Read input and calculate Part 1.
    while (fgets(line, sizeof(line), file)) {
        int len = strcspn(line, "\r\n");
        line[len] = '\0';

        if (len == 0)
            continue;

        int instructions = minimum_instructions(line, len);

        if (instructions < 0) {
            fprintf(stderr, "Memory allocation failed\n");
            free(barcode);
            fclose(file);
            return 1;
        }

        part1 += instructions;
        count++;

        // Expand the giant barcode buffer when necessary.
        if (length + len + 1 > capacity) {
            capacity *= 2;

            while (length + len + 1 > capacity)
                capacity *= 2;

            char *temp = realloc(barcode, capacity);

            if (!temp) {
                perror("Memory allocation failed");
                free(barcode);
                fclose(file);
                return 1;
            }

            barcode = temp;
        }

        // Append this line to the giant barcode.
        memcpy(barcode + length, line, len);
        length += len;
    }

    fclose(file);

    barcode[length] = '\0';

    // Part 2: Treat the entire input as one barcode.
    int part2 = minimum_instructions(barcode, (int)length);

    printf("Part 1: %lld\n", part1);
    printf("Part 2: %d\n", part2);

    printf("\nBarcodes processed: %d\n", count);
    printf("Giant barcode length: %zu\n", length);

    free(barcode);

    return 0;
}