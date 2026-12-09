#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_FILE "input/input.txt"
#define N_SHAPES 6
#define ALL_SHAPES ((1u << N_SHAPES) - 1)

enum { N = 1, E = 2, S = 4, W = 8 };

typedef struct { int dr, dc; uint8_t dir, opp; } Dir;

static const char SHAPES[N_SHAPES] = {'|', '-', 'F', '7', 'L', 'J'};
static const uint8_t CONN[N_SHAPES] = {N|S, E|W, S|E, S|W, N|E, N|W};
static const int COSTS[N_SHAPES] = {2, 3, 5, 7, 11, 13};
static const Dir DIRS[4] = {
    {-1, 0, N, S}, {0, 1, E, W}, {1, 0, S, N}, {0, -1, W, E}
};

static int shape_idx(char ch) {
    for (int i = 0; i < N_SHAPES; i++)
        if (SHAPES[i] == ch) return i;
    return -1;
}

static int single_shape(uint8_t dom) {
    return (dom && !(dom & (dom - 1))) ? __builtin_ctz((unsigned)dom) : -1;
}

static int count_shapes(uint8_t dom) {
    return __builtin_popcount((unsigned)dom);
}

static uint8_t *load_domains(const char *path, int *rows_out, int *cols_out) {
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return NULL; }

    char *line = NULL, *grid = NULL;
    size_t cap = 0;
    ssize_t len;
    int rows = 0, cols = -1;

    while ((len = getline(&line, &cap, f)) != -1) {
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        if (len == 0) continue;
        if (cols == -1) cols = (int)len;
        if (len != cols) {
            fprintf(stderr, "Input board is not rectangular.\n");
            free(line); free(grid); fclose(f);
            return NULL;
        }
        char *next = realloc(grid, (size_t)(rows + 1) * (size_t)cols);
        if (!next) { free(line); free(grid); fclose(f); return NULL; }
        grid = next;
        memcpy(grid + (size_t)rows * (size_t)cols, line, (size_t)cols);
        rows++;
    }
    free(line);
    fclose(f);

    if (rows <= 0 || cols <= 0) {
        fprintf(stderr, "Input board is empty.\n");
        free(grid);
        return NULL;
    }

    size_t total = (size_t)rows * (size_t)cols;
    uint8_t *dom = malloc(total);
    if (!dom) { free(grid); return NULL; }

    for (size_t i = 0; i < total; i++) {
        char ch = grid[i];
        int idx = shape_idx(ch);
        if (ch == '#') dom[i] = 0;
        else if (ch == '.') dom[i] = ALL_SHAPES;
        else if (idx >= 0) dom[i] = (uint8_t)(1u << idx);
        else {
            fprintf(stderr, "Invalid tile '%c' at row %zu, column %zu.\n",
                    ch, i / (size_t)cols, i % (size_t)cols);
            free(grid); free(dom);
            return NULL;
        }
    }

    free(grid);
    *rows_out = rows;
    *cols_out = cols;
    return dom;
}

static int shape_valid(const uint8_t *dom, int rows, int cols, int r, int c, int s) {
    uint8_t mask = CONN[s];
    for (int d = 0; d < 4; d++) {
        int nr = r + DIRS[d].dr, nc = c + DIRS[d].dc;
        int conn = (mask & DIRS[d].dir) != 0;
        if (nr < 0 || nr >= rows || nc < 0 || nc >= cols) {
            if (conn) return 0;
            continue;
        }
        uint8_t nb = dom[(size_t)nr * (size_t)cols + (size_t)nc];
        if (!nb) {
            if (conn) return 0;
            continue;
        }
        int ok = 0;
        for (int i = 0; i < N_SHAPES; i++) {
            if (!(nb & (1u << i))) continue;
            int nb_conn = (CONN[i] & DIRS[d].opp) != 0;
            if (conn == nb_conn) { ok = 1; break; }
        }
        if (!ok) return 0;
    }
    return 1;
}

static int propagate(uint8_t *dom, int rows, int cols) {
    size_t total = (size_t)rows * (size_t)cols;
    int changed;
    do {
        changed = 0;
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                size_t idx = (size_t)r * (size_t)cols + (size_t)c;
                uint8_t cur = dom[idx], next = cur;
                if (!cur) continue;
                for (int i = 0; i < N_SHAPES; i++) {
                    if ((cur & (1u << i)) && !shape_valid(dom, rows, cols, r, c, i))
                        next &= (uint8_t)~(1u << i);
                }
                if (!next) return 0;
                if (next != cur) { dom[idx] = next; changed = 1; }
            }
        }
    } while (changed);
    (void)total;
    return 1;
}

static int edge_ok(const uint8_t *dom, int rows, int cols, int r, int c, int d, int forced) {
    int nr = r + DIRS[d].dr, nc = c + DIRS[d].dc;
    if (nr < 0 || nr >= rows || nc < 0 || nc >= cols) return 0;
    uint8_t a = dom[(size_t)r * (size_t)cols + (size_t)c];
    uint8_t b = dom[(size_t)nr * (size_t)cols + (size_t)nc];
    if (!a || !b) return 0;

    if (forced) {
        for (int i = 0; i < N_SHAPES; i++) {
            if ((a & (1u << i)) && !(CONN[i] & DIRS[d].dir)) return 0;
            if ((b & (1u << i)) && !(CONN[i] & DIRS[d].opp)) return 0;
        }
        return 1;
    }

    for (int i = 0; i < N_SHAPES; i++) {
        if (!(a & (1u << i)) || !(CONN[i] & DIRS[d].dir)) continue;
        for (int j = 0; j < N_SHAPES; j++)
            if ((b & (1u << j)) && (CONN[j] & DIRS[d].opp)) return 1;
    }
    return 0;
}

static int topology_ok(const uint8_t *dom, int rows, int cols) {
    size_t total = (size_t)rows * (size_t)cols;
    unsigned char *vis = calloc(total, 1);
    size_t *q = malloc(total * sizeof(*q));
    if (!vis || !q) { free(vis); free(q); return 0; }

    size_t active = 0, start = total;
    for (size_t i = 0; i < total; i++) {
        if (dom[i]) {
            if (start == total) start = i;
            active++;
        }
    }
    if (!active) { free(vis); free(q); return 0; }

    /* 1. All active cells must be reachable via possible edges. */
    size_t head = 0, tail = 0, reached = 0;
    vis[start] = 1;
    q[tail++] = start;
    while (head < tail) {
        size_t cur = q[head++];
        int r = (int)(cur / (size_t)cols), c = (int)(cur % (size_t)cols);
        reached++;
        for (int d = 0; d < 4; d++) {
            if (!edge_ok(dom, rows, cols, r, c, d, 0)) continue;
            size_t nxt = (size_t)(r + DIRS[d].dr) * (size_t)cols + (size_t)(c + DIRS[d].dc);
            if (!vis[nxt]) { vis[nxt] = 1; q[tail++] = nxt; }
        }
    }
    if (reached != active) { free(vis); free(q); return 0; }

    /* 2. Forced-edge components cannot form a closed cycle before covering all active cells. */
    memset(vis, 0, total);
    for (size_t s = 0; s < total; s++) {
        if (!dom[s] || vis[s]) continue;
        head = tail = 0;
        size_t comp = 0;
        int closed = 1;
        vis[s] = 1;
        q[tail++] = s;
        while (head < tail) {
            size_t cur = q[head++];
            int r = (int)(cur / (size_t)cols), c = (int)(cur % (size_t)cols);
            int deg = 0;
            comp++;
            for (int d = 0; d < 4; d++) {
                if (!edge_ok(dom, rows, cols, r, c, d, 1)) continue;
                deg++;
                size_t nxt = (size_t)(r + DIRS[d].dr) * (size_t)cols + (size_t)(c + DIRS[d].dc);
                if (!vis[nxt]) { vis[nxt] = 1; q[tail++] = nxt; }
            }
            if (deg != 2) closed = 0;
        }
        if (closed && comp < active) { free(vis); free(q); return 0; }
    }

    free(vis); free(q);
    return 1;
}

static int solve(uint8_t *dom, int rows, int cols) {
    if (!propagate(dom, rows, cols) || !topology_ok(dom, rows, cols))
        return 0;

    size_t total = (size_t)rows * (size_t)cols, best = total;
    int best_cnt = N_SHAPES + 1;
    for (size_t i = 0; i < total; i++) {
        int cnt = count_shapes(dom[i]);
        if (cnt > 1 && cnt < best_cnt) { best_cnt = cnt; best = i; }
    }
    if (best == total) return 1;

    uint8_t *next = malloc(total);
    if (!next) return 0;

    for (int i = 0; i < N_SHAPES; i++) {
        if (!(dom[best] & (1u << i))) continue;
        memcpy(next, dom, total);
        next[best] = (uint8_t)(1u << i);
        if (solve(next, rows, cols)) {
            memcpy(dom, next, total);
            free(next);
            return 1;
        }
    }

    free(next);
    return 0;
}

static uint64_t print_time(const uint8_t *dom, int rows, int cols) {
    uint64_t sum = 0;
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            int s = single_shape(dom[(size_t)r * (size_t)cols + (size_t)c]);
            if (s >= 0)
                sum += (uint64_t)COSTS[s] * (1u + (uint64_t)r + 1000u * (uint64_t)c);
        }
    }
    return sum;
}

static void show_board(const uint8_t *dom, int rows, int cols) {
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            uint8_t d = dom[(size_t)r * (size_t)cols + (size_t)c];
            int s = single_shape(d);
            putchar(!d ? '#' : (s >= 0 ? SHAPES[s] : '.'));
        }
        putchar('\n');
    }
}

int main(void) {
    int rows = 0, cols = 0, rc = EXIT_FAILURE;
    uint8_t *init = load_domains(INPUT_FILE, &rows, &cols);
    if (!init) return EXIT_FAILURE;

    size_t total = (size_t)rows * (size_t)cols;
    uint8_t *p1 = malloc(total), *p2 = malloc(total);
    if (!p1 || !p2) { fprintf(stderr, "Memory allocation failed.\n"); goto cleanup; }

    memcpy(p1, init, total);
    memcpy(p2, init, total);

    printf("--- Part 1 ---\n");
    if (!propagate(p1, rows, cols)) {
        fprintf(stderr, "Part 1 constraint propagation failed.\n");
        goto cleanup;
    }
    show_board(p1, rows, cols);
    printf("Print time: %" PRIu64 "\n\n", print_time(p1, rows, cols));

    printf("--- Part 2 ---\n");
    if (!solve(p2, rows, cols)) {
        fprintf(stderr, "No valid single-loop solution found.\n");
        goto cleanup;
    }
    show_board(p2, rows, cols);
    printf("Print time: %" PRIu64 "\n", print_time(p2, rows, cols));
    rc = EXIT_SUCCESS;

cleanup:
    free(p1); free(p2); free(init);
    return rc;
}