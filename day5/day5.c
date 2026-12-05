#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define MAX_BUTTONS 64
#define MAX_PART1_STATES 1000
#define MAX_VALUE 9999

typedef enum {
    APPEND,
    MULTIPLY,
    DIVIDE,
    REPLACE,
    OCTAL,
    BACKSPACE
} ButtonType;

typedef struct {
    ButtonType type;
    int a;
    int b;
} Button;

Button buttons[MAX_BUTTONS];
int button_count = 0;

// Apply a button to the displayed number.
unsigned long long press_button(unsigned long long value, Button button) {
    switch (button.type) {

        case APPEND:
            return value == 0 ? button.a : value * 10 + button.a;

        case MULTIPLY:
            return value * button.a;

        case DIVIDE:
            return value / button.a;

        case REPLACE: {
            unsigned long long result = 0;
            unsigned long long place = 1;

            do {
                int digit = value % 10;

                if (digit == button.a)
                    digit = button.b;

                result += digit * place;

                place *= 10;
                value /= 10;

            } while (value > 0);

            return result;
        }

        case OCTAL: {
            unsigned long long result = 0;
            unsigned long long place = 1;

            if (value == 0)
                return 0;

            // Convert the number to its octal representation.
            while (value > 0) {
                result += (value % 8) * place;

                place *= 10;
                value /= 8;
            }

            return result;
        }

        case BACKSPACE:
            return value / 10;
    }

    return value;
}

// Check whether a number has already been discovered.
int contains(unsigned long long values[], int count, unsigned long long value) {
    for (int i = 0; i < count; i++) {
        if (values[i] == value)
            return 1;
    }

    return 0;
}

int main(void) {
    FILE *file = fopen("input/input.txt", "r");

    if (!file) {
        perror("Failed to open input/input.txt");
        return 1;
    }

    char token[64];

    // Read and parse the available buttons.
    while (fscanf(file, "%63s", token) == 1) {
        if (button_count >= MAX_BUTTONS) {
            fprintf(stderr, "Too many buttons\n");
            fclose(file);
            return 1;
        }

        Button button;

        if (strcmp(token, "[oct]") == 0) {
            button.type = OCTAL;
        } else if (strcmp(token, "[bksp]") == 0) {
            button.type = BACKSPACE;
        } else if (token[1] == '*') {
            button.type = MULTIPLY;
            button.a = atoi(token + 2);
        } else if (token[1] == '/') {
            button.type = DIVIDE;
            button.a = atoi(token + 2);

            if (button.a == 0) {
                fprintf(stderr, "Invalid divisor\n");
                fclose(file);
                return 1;
            }
        } else if (strstr(token, "->") != NULL) {
            button.type = REPLACE;

            if (sscanf(token, "[%d->%d]", &button.a, &button.b) != 2) {
                fprintf(stderr, "Invalid replacement button: %s\n", token);
                fclose(file);
                return 1;
            }
        } else {
            button.type = APPEND;
            button.a = atoi(token + 1);
        }

        buttons[button_count++] = button;
    }

    fclose(file);

    if (button_count == 0) {
        fprintf(stderr, "No buttons found in input\n");
        return 1;
    }

    // Part 1: Explore every possible sequence of at most three presses.
    unsigned long long seen[MAX_PART1_STATES];
    unsigned long long frontier[MAX_PART1_STATES];
    unsigned long long next[MAX_PART1_STATES];

    int seen_count = 1;
    int frontier_count = 1;

    // The microwave initially displays 0.
    seen[0] = 0;
    frontier[0] = 0;

    // Explore three levels of button presses.
    for (int depth = 0; depth < 3; depth++) {
        int next_count = 0;

        for (int i = 0; i < frontier_count; i++) {
            unsigned long long current = frontier[i];

            for (int j = 0; j < button_count; j++) {
                unsigned long long result = press_button(current, buttons[j]);

                // Only keep numbers that have not been discovered.
                if (!contains(seen, seen_count, result)) {
                    if (seen_count >= MAX_PART1_STATES) {
                        fprintf(stderr, "Part 1 state limit exceeded\n");
                        return 1;
                    }

                    seen[seen_count++] = result;
                    next[next_count++] = result;
                }
            }
        }

        // Move to the next level of the search.
        memcpy(frontier, next, next_count * sizeof(unsigned long long));
        frontier_count = next_count;
    }

    // Calculate the sum of all distinct reachable numbers.
    long long part1 = 0;

    for (int i = 0; i < seen_count; i++)
        part1 += seen[i];

    // Part 2: Explore every reachable number with a four-digit limit.
    uint8_t visited[MAX_VALUE + 1] = {0};
    uint16_t queue[MAX_VALUE + 1];

    int head = 0;
    int tail = 0;

    // Start the BFS from 0.
    queue[tail++] = 0;
    visited[0] = 1;

    // Continue until every reachable number has been explored.
    while (head < tail) {
        unsigned long long current = queue[head++];

        for (int i = 0; i < button_count; i++) {
            unsigned long long result = press_button(current, buttons[i]);

            // Buttons producing more than four digits do nothing.
            if (result > MAX_VALUE)
                result = current;

            // Add newly discovered numbers to the queue.
            if (!visited[result]) {
                visited[result] = 1;
                queue[tail++] = result;
            }
        }
    }

    // Calculate the sum of every reachable number.
    long long part2 = 0;
    int reachable = 0;

    for (int i = 0; i <= MAX_VALUE; i++) {
        if (visited[i]) {
            part2 += i;
            reachable++;
        }
    }

    printf("Part 1: %lld\n", part1);
    printf("Part 2: %lld\n", part2);

    printf("\nButtons loaded: %d\n", button_count);
    printf("Part 1 distinct numbers: %d\n", seen_count);
    printf("Part 2 distinct numbers: %d\n", reachable);

    return 0;
}