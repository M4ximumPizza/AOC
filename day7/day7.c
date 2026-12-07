#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdbool.h>
#include <math.h>

#define MAX_LOCATIONS 10000
#define MAX_CONSTRAINTS 2000
#define MAX_NAME 64
#define MAX_LINE 256
#define EPSILON 1e-10

typedef enum {
    TYPE_ABSOLUTE,
    TYPE_RELATIVE,
    TYPE_MIDPOINT
} ConstraintType;

typedef struct {
    char name[MAX_NAME];
} Location;

typedef struct {
    ConstraintType type;

    int location;
    int ref1;
    int ref2;

    int64_t x;
    int64_t y;
} Constraint;

static Location locations[MAX_LOCATIONS];
static Constraint constraints[MAX_CONSTRAINTS];

static size_t location_count = 0;
static size_t constraint_count = 0;


// Find an existing location.
static int find_location(const char *name)
{
    for (size_t i = 0; i < location_count; i++) {
        if (strcmp(locations[i].name, name) == 0)
            return (int)i;
    }

    return -1;
}


// Find or create a location.
static int get_location(const char *name)
{
    int index = find_location(name);

    if (index >= 0)
        return index;

    if (location_count >= MAX_LOCATIONS)
        return -1;

    index = (int)location_count++;

    snprintf(locations[index].name,
             MAX_NAME,
             "%s",
             name);

    return index;
}


// Add a constraint without overwriting previous definitions.
static bool add_constraint(Constraint constraint)
{
    if (constraint_count >= MAX_CONSTRAINTS)
        return false;

    constraints[constraint_count++] = constraint;

    return true;
}


// Parse one instruction.
static bool parse_line(char *line)
{
    char name[MAX_NAME];
    char ref1[MAX_NAME];
    char ref2[MAX_NAME];

    int64_t x, y;


    // Absolute coordinates:
    // X is at 123,456

    if (sscanf(line,
               "%63s is at %" SCNd64 ",%" SCNd64,
               name, &x, &y) == 3) {

        int location = get_location(name);

        if (location < 0)
            return false;

        Constraint c = {
            .type = TYPE_ABSOLUTE,
            .location = location,
            .ref1 = -1,
            .ref2 = -1,
            .x = x,
            .y = y
        };

        return add_constraint(c);
    }


    // Relative coordinates:
    // Y is +17,-161 from X

    if (sscanf(line,
               "%63s is %" SCNd64 ",%" SCNd64 " from %63s",
               name, &x, &y, ref1) == 4) {

        int location = get_location(name);
        int reference = get_location(ref1);

        if (location < 0 || reference < 0)
            return false;

        Constraint c = {
            .type = TYPE_RELATIVE,
            .location = location,
            .ref1 = reference,
            .ref2 = -1,
            .x = x,
            .y = y
        };

        return add_constraint(c);
    }


    // Midpoint coordinates:
    // Z is between X and Y

    if (sscanf(line,
               "%63s is between %63s and %63s",
               name, ref1, ref2) == 3) {

        int location = get_location(name);
        int a = get_location(ref1);
        int b = get_location(ref2);

        if (location < 0 || a < 0 || b < 0)
            return false;

        Constraint c = {
            .type = TYPE_MIDPOINT,
            .location = location,
            .ref1 = a,
            .ref2 = b,
            .x = 0,
            .y = 0
        };

        return add_constraint(c);
    }

    return false;
}


// Build the linear system.
//
// Absolute:
//     location = coordinate
//
// Relative:
//     location - reference = displacement
//
// Midpoint:
//     2 * location - reference1 - reference2 = 0
//
// The final two columns contain the X and Y coordinates.
static double *build_matrix(size_t *width_out)
{
    size_t rows = constraint_count;
    size_t columns = location_count;

    size_t width = columns + 2;

    double *matrix = calloc(rows * width, sizeof(double));

    if (!matrix)
        return NULL;

    for (size_t r = 0; r < rows; r++) {

        Constraint *c = &constraints[r];

        double *row = &matrix[r * width];


        if (c->type == TYPE_ABSOLUTE) {

            row[c->location] = 1.0;

            row[columns] = (double)c->x;
            row[columns + 1] = (double)c->y;
        }


        else if (c->type == TYPE_RELATIVE) {

            row[c->location] = 1.0;
            row[c->ref1] = -1.0;

            row[columns] = (double)c->x;
            row[columns + 1] = (double)c->y;
        }


        else if (c->type == TYPE_MIDPOINT) {

            row[c->location] = 2.0;
            row[c->ref1] = -1.0;
            row[c->ref2] = -1.0;

            row[columns] = 0.0;
            row[columns + 1] = 0.0;
        }
    }

    *width_out = width;

    return matrix;
}


// Solve the system using Gauss-Jordan elimination.
// https://en.wikipedia.org/wiki/Gaussian_elimination
//
// This handles dependencies that cannot be solved through
// simple forward or reverse coordinate propagation.
static bool solve_system(double *matrix,
                         size_t rows,
                         size_t columns,
                         size_t width,
                         int *pivot_rows)
{
    size_t pivot_row = 0;


    for (size_t col = 0; col < columns; col++) {

        if (pivot_row >= rows)
            break;


        // Find the best available pivot.
        size_t best = pivot_row;

        double best_value = 0.0;

        for (size_t r = pivot_row; r < rows; r++) {

            double value = fabs(
                matrix[r * width + col]
            );

            if (value > best_value) {
                best_value = value;
                best = r;
            }
        }


        // No pivot in this column.
        if (best_value < EPSILON)
            continue;


        // Swap rows.
        if (best != pivot_row) {

            for (size_t c = 0; c < width; c++) {

                double temp =
                    matrix[pivot_row * width + c];

                matrix[pivot_row * width + c] =
                    matrix[best * width + c];

                matrix[best * width + c] = temp;
            }
        }


        // Normalize pivot row.
        double pivot =
            matrix[pivot_row * width + col];

        for (size_t c = col; c < width; c++) {

            matrix[pivot_row * width + c] /= pivot;
        }


        // Eliminate this column from every other row.
        for (size_t r = 0; r < rows; r++) {

            if (r == pivot_row)
                continue;

            double factor =
                matrix[r * width + col];

            if (fabs(factor) < EPSILON)
                continue;

            for (size_t c = col; c < width; c++) {

                matrix[r * width + c] -=
                    factor * matrix[pivot_row * width + c];
            }
        }


        pivot_rows[col] = (int)pivot_row;

        pivot_row++;
    }


    // Check for inconsistent equations.
    for (size_t r = 0; r < rows; r++) {

        bool all_zero = true;

        for (size_t c = 0; c < columns; c++) {

            if (fabs(matrix[r * width + c]) >= EPSILON) {
                all_zero = false;
                break;
            }
        }

        if (all_zero) {

            double rhs_x = matrix[r * width + columns];
            double rhs_y = matrix[r * width + columns + 1];

            if (fabs(rhs_x) >= EPSILON ||
                fabs(rhs_y) >= EPSILON) {

                fprintf(stderr,
                        "Inconsistent coordinate constraints.\n");

                return false;
            }
        }
    }

    return true;
}


// Extract a uniquely determined coordinate.
//
// A pivot variable is not necessarily unique if its equation
// still depends on one or more free variables.
static bool get_unique_coordinate(
    double *matrix,
    size_t width,
    size_t columns,
    int *pivot_rows,
    int location,
    int64_t *x,
    int64_t *y)
{
    int row = pivot_rows[location];

    if (row < 0)
        return false;


    double *pivot = &matrix[(size_t)row * width];


    // Check whether this coordinate depends on any free variable.
    for (size_t col = 0; col < columns; col++) {

        if (pivot_rows[col] == -1) {

            if (fabs(pivot[col]) >= EPSILON)
                return false;
        }
    }


    double result_x = pivot[columns];
    double result_y = pivot[columns + 1];


    // The puzzle uses integer coordinates.
    double rounded_x = round(result_x);
    double rounded_y = round(result_y);

    if (fabs(result_x - rounded_x) >= EPSILON ||
        fabs(result_y - rounded_y) >= EPSILON) {

        return false;
    }


    *x = (int64_t)rounded_x;
    *y = (int64_t)rounded_y;

    return true;
}


int main(void)
{
    FILE *file = fopen("input/input.txt", "r");

    if (!file) {
        perror("input/input.txt");
        return EXIT_FAILURE;
    }


    // Parse the entire input.
    char line[MAX_LINE];

    while (fgets(line, sizeof(line), file)) {

        // Ignore blank lines.
        if (line[0] == '\n' ||
            line[0] == '\r' ||
            line[0] == '\0') {

            continue;
        }

        if (!parse_line(line)) {

            fprintf(stderr,
                    "Failed to parse input: %s",
                    line);

            fclose(file);

            return EXIT_FAILURE;
        }
    }

    fclose(file);


    // Find both targets.
    int shovel = find_location("SHOVEL");
    int target_x = find_location("X");

    if (shovel < 0 || target_x < 0) {

        fprintf(stderr, "Missing target location.\n");

        return EXIT_FAILURE;
    }


    // Construct the system of equations.
    size_t width;

    double *matrix = build_matrix(&width);

    if (!matrix) {

        fprintf(stderr, "Failed to allocate matrix.\n");

        return EXIT_FAILURE;
    }


    // Allocate pivot information.
    int *pivot_rows = malloc(
        location_count * sizeof(int)
    );

    if (!pivot_rows) {

        fprintf(stderr, "Failed to allocate pivot array.\n");

        free(matrix);

        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < location_count; i++)
        pivot_rows[i] = -1;


    // Solve all constraints.
    if (!solve_system(
            matrix,
            constraint_count,
            location_count,
            width,
            pivot_rows)) {

        free(pivot_rows);
        free(matrix);

        return EXIT_FAILURE;
    }


    // Extract Part 1.
    int64_t shovel_x, shovel_y;

    if (!get_unique_coordinate(
            matrix,
            width,
            location_count,
            pivot_rows,
            shovel,
            &shovel_x,
            &shovel_y)) {

        fprintf(stderr,
                "Unable to uniquely resolve SHOVEL.\n");

        free(pivot_rows);
        free(matrix);

        return EXIT_FAILURE;
    }


    // Extract Part 2.
    int64_t x, y;

    if (!get_unique_coordinate(
            matrix,
            width,
            location_count,
            pivot_rows,
            target_x,
            &x,
            &y)) {

        fprintf(stderr,
                "Unable to uniquely resolve X.\n");

        free(pivot_rows);
        free(matrix);

        return EXIT_FAILURE;
    }


    printf("\n");
    printf("=== RESULTS ===\n");

    printf("Part 1: %" PRId64 ",%" PRId64 "\n",
           shovel_x, shovel_y);

    printf("Part 2: %" PRId64 ",%" PRId64 "\n",
           x, y);


    free(pivot_rows);
    free(matrix);

    return EXIT_SUCCESS;
}