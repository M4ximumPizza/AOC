#include <stdio.h>
#include <stdlib.h>

int main(void) {
    // Open puzzle input
    FILE *file = fopen("input/input.txt", "r");

    if (file == NULL) {
        perror("Failed to open file");
        return 1;
    }

    char colors[] = "roygbv";

    // Count available instructions
    int counts[6] = {0};

    // Part 1 variables
    int current = 0;
    long long part1_distance = 0;

    int instruction;

    // Read input
    while ((instruction = fgetc(file)) != EOF) {

        if (instruction == '\n' || instruction == '\r') {
            continue;
        }

        int target = -1;

        for (int i = 0; i < 6; i++) {
            if (instruction == colors[i]) {
                target = i;
                break;
            }
        }

        if (target == -1) {
            continue;
        }

        // Count instruction for Part 2
        counts[target]++;

        // Part 1: Follow instructions in original order
        int distance = (target - current + 6) % 6;

        if (distance == 0) {
            distance = 6;
        }

        part1_distance += distance;
        current = target;
    }

    fclose(file);

    // Part 2: Rearrange instructions to maximize distance

    current = 0;

    long long part2_distance = 0;

    int remaining = 0;

    for (int i = 0; i < 6; i++) {
        remaining += counts[i];
    }

    while (remaining > 0) {

        int best_color = -1;
        int best_distance = -1;

        // Find the available instruction that travels furthest
        for (int i = 0; i < 6; i++) {

            if (counts[i] == 0) {
                continue;
            }

            int distance = (i - current + 6) % 6;

            if (distance == 0) {
                distance = 6;
            }

            if (distance > best_distance) {
                best_distance = distance;
                best_color = i;
            }
        }

        // Apply selected instruction
        part2_distance += best_distance;
        current = best_color;

        // Remove used instruction
        counts[best_color]--;
        remaining--;
    }

    // Display results
    printf("Part 1: %lld\n", part1_distance);
    printf("Part 2: %lld\n", part2_distance);

    return 0;
}