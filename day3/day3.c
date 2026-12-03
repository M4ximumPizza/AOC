#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int r;
    int c;
} Point;

int main(void) {
    // Open puzzle input
    FILE *file = fopen("input/input.txt", "r");

    if (file == NULL) {
        perror("Failed to open file");
        return 1;
    }

    // Grid variables
    char **grid = NULL;
    int rows = 0;
    int cols = 0;

    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;

    // Tree coordinates
    Point *trees = NULL;
    int tree_count = 0;

    // Read input
    while ((length = getline(&line, &capacity, file)) != -1) {

        // Remove newline characters
        while (length > 0 &&
               (line[length - 1] == '\n' || line[length - 1] == '\r')) {
            line[--length] = '\0';
        }

        if (length == 0) {
            continue;
        }

        if (cols == 0) {
            cols = (int)length;
        }

        grid = realloc(grid, (rows + 1) * sizeof(char *));
        grid[rows] = malloc(cols * sizeof(char));

        memcpy(grid[rows], line, cols);

        // Record tree positions
        for (int c = 0; c < cols; c++) {
            if (grid[rows][c] == '#') {
                trees = realloc(trees, (tree_count + 1) * sizeof(Point));

                trees[tree_count].r = rows;
                trees[tree_count].c = c;

                tree_count++;
            }
        }

        rows++;
    }

    free(line);
    fclose(file);

    // Count squares
    long long part1 = 0;
    long long part2 = 0;

    // Part 1: Grid-aligned squares
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {

            if (grid[r][c] != '#') {
                continue;
            }

            for (int size = 1;
                 r + size < rows && c + size < cols;
                 size++) {

                if (grid[r][c + size] == '#' &&
                    grid[r + size][c] == '#' &&
                    grid[r + size][c + size] == '#') {

                    part1++;
                }
            }
        }
    }

    // Part 2: Rotated squares
    for (int i = 0; i < tree_count; i++) {
        for (int j = i + 1; j < tree_count; j++) {

            int r1 = trees[i].r;
            int c1 = trees[i].c;

            int r2 = trees[j].r;
            int c2 = trees[j].c;

            // Diagonal vector
            int dr = r2 - r1;
            int dc = c2 - c1;

            // Calculate remaining corners (doubled coordinates)
            int r3 = r1 + r2 - dc;
            int c3 = c1 + c2 + dr;

            int r4 = r1 + r2 + dc;
            int c4 = c1 + c2 - dr;

            // Ensure integer coordinates
            if (r3 % 2 != 0 || c3 % 2 != 0 ||
                r4 % 2 != 0 || c4 % 2 != 0) {
                continue;
            }

            // Convert doubled coordinates
            r3 /= 2;
            c3 /= 2;

            r4 /= 2;
            c4 /= 2;

            // Check grid boundaries
            if (r3 < 0 || r3 >= rows || c3 < 0 || c3 >= cols ||
                r4 < 0 || r4 >= rows || c4 < 0 || c4 >= cols) {
                continue;
            }

            // Check remaining corners
            if (grid[r3][c3] == '#' && grid[r4][c4] == '#') {
                part2++;
            }
        }
    }

    // Each square has two diagonals
    part2 /= 2;

    // Display results
    printf("Part 1: %lld\n", part1);
    printf("Part 2: %lld\n", part2);

    // Free allocated memory
    for (int r = 0; r < rows; r++) {
        free(grid[r]);
    }

    free(grid);
    free(trees);

    return 0;
}