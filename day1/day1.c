#include <stdio.h>
#include <stdlib.h>
#include <limits.h>

int main(void) {
    FILE *file = fopen("input/input.txt", "r");

    if (file == NULL) {
        perror("Failed to open file");
        return 1;
    }

    char line[2000];
    int numbers[2000];
    int count = 0;

    // Read input file
	while (fgets(line, sizeof(line), file)) {
	    char *end;
	    long value = strtol(line, &end, 10);

	    // Skip empty lines
	    if (end == line) {
	        continue;
	    }

	    if (count >= 2000) {
	        fprintf(stderr, "Too many input lines!\n");
	        fclose(file);
	        return 1;
	    }

	    numbers[count] = (int)value;
	    count++;
	}

    fclose(file);

    // Track processed IDs
    int processed[2000];
    int processedCount = 0;

    // Track three most frequent IDs
    int topIDs[3] = {0, 0, 0};
    int topFrequencies[3] = {0, 0, 0};

    // Track three least frequent IDs
    int lowestIDs[3] = {0, 0, 0};
    int lowestFrequencies[3] = {
        INT_MAX, INT_MAX, INT_MAX
    };

    // Count frequencies
    for (int i = 0; i < count; i++) {

        int alreadyProcessed = 0;

        for (int j = 0; j < processedCount; j++) {
            if (processed[j] == numbers[i]) {
                alreadyProcessed = 1;
                break;
            }
        }

        if (alreadyProcessed) {
            continue;
        }

        int target = numbers[i];
        int frequency = 0;

        for (int j = 0; j < count; j++) {
            if (numbers[j] == target) {
                frequency++;
            }
        }

        // Update three most frequent IDs
        if (frequency > topFrequencies[0]) {
            topFrequencies[2] = topFrequencies[1];
            topIDs[2] = topIDs[1];

            topFrequencies[1] = topFrequencies[0];
            topIDs[1] = topIDs[0];

            topFrequencies[0] = frequency;
            topIDs[0] = target;

        } else if (frequency > topFrequencies[1]) {
            topFrequencies[2] = topFrequencies[1];
            topIDs[2] = topIDs[1];

            topFrequencies[1] = frequency;
            topIDs[1] = target;

        } else if (frequency > topFrequencies[2]) {
            topFrequencies[2] = frequency;
            topIDs[2] = target;
        }

        // Update three least frequent IDs
        if (frequency < lowestFrequencies[0]) {
            lowestFrequencies[2] = lowestFrequencies[1];
            lowestIDs[2] = lowestIDs[1];

            lowestFrequencies[1] = lowestFrequencies[0];
            lowestIDs[1] = lowestIDs[0];

            lowestFrequencies[0] = frequency;
            lowestIDs[0] = target;

        } else if (frequency < lowestFrequencies[1]) {
            lowestFrequencies[2] = lowestFrequencies[1];
            lowestIDs[2] = lowestIDs[1];

            lowestFrequencies[1] = frequency;
            lowestIDs[1] = target;

        } else if (frequency < lowestFrequencies[2]) {
            lowestFrequencies[2] = frequency;
            lowestIDs[2] = target;
        }

        // Remember processed ID
        processed[processedCount] = target;
        processedCount++;
    }

    // Print most frequent IDs
    printf("\n=== THREE MOST FREQUENT IDs ===\n");

    for (int i = 0; i < 3; i++) {
        printf("ID: %d | Frequency: %d\n",
               topIDs[i], topFrequencies[i]);
    }

    long long topResult = (long long)topIDs[0] *
                          topIDs[1] *
                          topIDs[2];

    printf("Part One Result: %lld\n", topResult);

    // Print least frequent IDs
    printf("\n=== THREE LEAST FREQUENT IDs ===\n");

    for (int i = 0; i < 3; i++) {
        printf("ID: %d | Frequency: %d\n",
               lowestIDs[i], lowestFrequencies[i]);
    }

    long long lowestResult = (long long)lowestIDs[0] *
                             lowestIDs[1] *
                             lowestIDs[2];

    printf("Part Two Result: %lld\n", lowestResult);

    return 0;
}