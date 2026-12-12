#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define INPUT_FILE "input/input.txt"

typedef __int128 i128;

typedef struct {
    int operation;      // 0 = acc + X, 1 = X - acc
    long long value;

    int condition;      // 0 = none, 1 = <, 2 = >
    long long threshold;
} Instruction;

typedef struct {
    i128 lo;
    i128 hi; // I say hi back
} Interval;

typedef struct {
    Interval *data;
    int count;
    int capacity;
} IntervalSet;

// Add an interval to a set.
void add_interval(IntervalSet *set, i128 lo, i128 hi)
{
    if (lo > hi)
        return;

    if (set->count == set->capacity) {
        set->capacity = set->capacity ? set->capacity * 2 : 16;
        set->data = realloc(set->data,
                            set->capacity * sizeof(Interval));

        if (set->data == NULL) {
            perror("realloc");
            exit(1);
        }
    }

    set->data[set->count++] = (Interval){lo, hi};
}

// Sort intervals by their lower bounds.
int compare_intervals(const void *a, const void *b)
{
    const Interval *x = a;
    const Interval *y = b;

    if (x->lo < y->lo) return -1;
    if (x->lo > y->lo) return 1;

    return 0;
}

// Merge overlapping or adjacent intervals.
void normalize(IntervalSet *set)
{
    if (set->count == 0)
        return;

    qsort(set->data, set->count,
          sizeof(Interval), compare_intervals);

    int merged = 0;

    for (int i = 0; i < set->count; i++) {
        Interval current = set->data[i];

        if (merged > 0 &&
            current.lo <= set->data[merged - 1].hi + 1) {

            if (current.hi > set->data[merged - 1].hi)
                set->data[merged - 1].hi = current.hi;
        }
        else {
            set->data[merged++] = current;
        }
    }

    set->count = merged;
}

// Add the intersection of two intervals.
void add_intersection(IntervalSet *set,
                      i128 lo, i128 hi,
                      i128 limit_lo, i128 limit_hi)
{
    if (lo < limit_lo)
        lo = limit_lo;

    if (hi > limit_hi)
        hi = limit_hi;

    add_interval(set, lo, hi);
}

// Print a potentially large integer.
void print_i128(i128 value)
{
    if (value < 0) {
        putchar('-');
        value = -value;
    }

    if (value >= 10)
        print_i128(value / 10);

    putchar('0' + value % 10);
}

int main(void)
{
    FILE *file = fopen(INPUT_FILE, "r");

    if (file == NULL) {
        perror("Failed to open input file");
        return 1;
    }

    Instruction instructions[10000];
    int count = 0;

    char line[256];

    // Read and parse instructions.
    while (fgets(line, sizeof(line), file)) {
        Instruction inst = {0};

        char *ptr = strstr(line, "acc = ");

        if (ptr == NULL)
            continue;

        ptr += 6;

        if (strncmp(ptr, "acc + ", 6) == 0) {
            inst.operation = 0;
            inst.value = atoll(ptr + 6);
        }
        else {
            inst.operation = 1;
            inst.value = atoll(ptr);
        }

        char *condition = strstr(line, "if acc ");

        if (condition != NULL) {
            condition += 7;

            if (*condition == '<')
                inst.condition = 1;
            else if (*condition == '>')
                inst.condition = 2;

            inst.threshold = atoll(condition + 1);
        }

        instructions[count++] = inst;
    }

    fclose(file);

    // -------------------------
    // Part 1
    // -------------------------

    i128 acc = 2026;

    for (int i = 0; i < count; i++) {
        Instruction inst = instructions[i];

        if (inst.condition == 1 &&
            !(acc < inst.threshold))
            continue;

        if (inst.condition == 2 &&
            !(acc > inst.threshold))
            continue;

        if (inst.operation == 0)
            acc += inst.value;
        else
            acc = inst.value - acc;
    }

    printf("Part 1: ");
    print_i128(acc);
    printf("\n");

    // -------------------------
    // Part 2
    // -------------------------

    IntervalSet possible = {0};

    // We want the final accumulator to equal 2026.
    add_interval(&possible, 2026, 2026);

    // Process instructions backwards.
    for (int i = count - 1; i >= 0; i--) {
        Instruction inst = instructions[i];

        IntervalSet next = {0};

        // Define the ranges where the instruction
        // executes and where it gets skipped.

        i128 exec_lo = LLONG_MIN;
        i128 exec_hi = LLONG_MAX;

        i128 skip_lo = LLONG_MIN;
        i128 skip_hi = LLONG_MAX;

        if (inst.condition == 1) {
            exec_hi = (i128)inst.threshold - 1;
            skip_lo = inst.threshold;
        }
        else if (inst.condition == 2) {
            exec_lo = (i128)inst.threshold + 1;
            skip_hi = inst.threshold;
        }

        for (int j = 0; j < possible.count; j++) {
            Interval current = possible.data[j];

            // Case 1: The instruction executed.
            // Reverse its arithmetic operation.

            i128 lo, hi;

            if (inst.operation == 0) {
                // Forward: acc = acc + X
                // Reverse: acc = acc - X

                lo = current.lo - inst.value;
                hi = current.hi - inst.value;
            }
            else {
                // Forward: acc = X - acc
                // Reverse: acc = X - acc

                lo = inst.value - current.hi;
                hi = inst.value - current.lo;
            }

            add_intersection(&next,
                             lo, hi,
                             exec_lo, exec_hi);

            // Case 2: The instruction was skipped.
            // The accumulator remained unchanged.

            if (inst.condition != 0) {
                add_intersection(&next,
                                 current.lo, current.hi,
                                 skip_lo, skip_hi);
            }
        }

        free(possible.data);

        possible = next;

        normalize(&possible);
    }

    // Count all possible starting accumulator values.
    i128 total = 0;

    for (int i = 0; i < possible.count; i++) {
        total += possible.data[i].hi -
                 possible.data[i].lo + 1;
    }

    printf("Part 2: ");
    print_i128(total);
    printf("\n");

    free(possible.data);

    return 0;
}