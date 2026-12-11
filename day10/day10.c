// Day 10: Icy Expanse
// Each region is a grid. Part 1 moves one robot at a time. Part 2 broadcasts
// one direction to all robots. Both parts use A* search.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

// Maximum robots or shelters per region. Keeps the bitmasks and stack arrays small.
#define MAX_ROBOTS 16

// One block of map lines from the input.
typedef struct {
    char **rows;
    size_t count;
    size_t capacity;
} Region;

// Robot positions for one search state. Kept sorted so equal sets compare equal.
typedef struct {
    uint16_t pos[MAX_ROBOTS];
} StateKey;

// One entry in the A* priority queue.
typedef struct {
    uint32_t f;
    uint32_t tie_sum;
    uint32_t g;
    uint32_t state_idx;
} HeapNode;

// Storage for one A* run: states, visited table, and open heap.
typedef struct {
    StateKey *keys;
    uint32_t *g_cost;
    uint8_t *closed;
    uint32_t count;
    uint32_t capacity;

    uint32_t *table;
    uint32_t table_cap;

    HeapNode *heap;
    uint32_t heap_size;
    uint32_t heap_cap;

    uint16_t n;
} SearchSpace;

// Directions: 0=Up, 1=Down, 2=Left, 3=Right.
static const int DX[4] = { 0, 0, -1, 1 };
static const int DY[4] = { -1, 1, 0, 0 };

// Print the system error and exit.
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

// malloc that exits on failure.
static void *xmalloc(size_t sz)
{
    void *p = malloc(sz ? sz : 1);
    if (!p) die("malloc");
    return p;
}

// calloc that exits on failure.
static void *xcalloc(size_t n, size_t sz)
{
    void *p = calloc(n ? n : 1, sz ? sz : 1);
    if (!p) die("calloc");
    return p;
}

// realloc that exits on failure.
static void *xrealloc(void *ptr, size_t sz)
{
    void *p = realloc(ptr, sz ? sz : 1);
    if (!p) die("realloc");
    return p;
}

// Append one map line to a region. The row array doubles when full.
static void add_row(Region *r, const char *line)
{
    if (r->count == r->capacity) {
        r->capacity = r->capacity ? r->capacity * 2 : 16;
        r->rows = xrealloc(r->rows, r->capacity * sizeof(*r->rows));
    }
    size_t len = strlen(line);
    r->rows[r->count] = xmalloc(len + 1);
    memcpy(r->rows[r->count], line, len + 1);
    r->count++;
}

// Free all rows and reset the region.
static void free_region(Region *r)
{
    for (size_t i = 0; i < r->count; i++) free(r->rows[i]);
    free(r->rows);
    memset(r, 0, sizeof(*r));
}

// Insertion sort on robot positions. n is at most 16, so this is fast enough.
// Sorting makes equal sets of robot positions compare equal.
static inline void sort_positions(uint16_t *a, uint16_t n)
{
    for (uint16_t i = 1; i < n; i++) {
        uint16_t key = a[i];
        int j = (int)i - 1;
        while (j >= 0 && a[j] > key) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
}

// Hash a state's positions. Mixes 8 bytes at a time, then the leftover bytes.
// https://en.wikipedia.org/wiki/Hash_function
static inline uint64_t hash_key(const StateKey *k, uint16_t n)
{
    const uint8_t *bytes = (const uint8_t *)k->pos;
    size_t nbytes = (size_t)n * sizeof(uint16_t);
    uint64_t h = UINT64_C(0x9e3779b97f4a7c15) ^ ((uint64_t)n << 32);
    size_t off = 0;

    while (off + sizeof(uint64_t) <= nbytes) {
        uint64_t x = 0;
        memcpy(&x, bytes + off, sizeof(x));
        x ^= x >> 30;
        x *= UINT64_C(0xbf58476d1ce4e5b9);
        x ^= x >> 27;
        x *= UINT64_C(0x94d049bb133111eb);
        x ^= x >> 31;
        h ^= x + UINT64_C(0x9e3779b97f4a7c15) + (h << 6) + (h >> 2);
        off += sizeof(uint64_t);
    }

    if (off < nbytes) {
        uint64_t tail = 0;
        memcpy(&tail, bytes + off, nbytes - off);
        tail ^= tail >> 30;
        tail *= UINT64_C(0xbf58476d1ce4e5b9);
        h ^= tail;
    }

    return h;
}

// Two states are equal when their first n positions match.
static inline bool keys_equal(const StateKey *a, const StateKey *b, uint16_t n)
{
    return memcmp(a->pos, b->pos, (size_t)n * sizeof(uint16_t)) == 0;
}

// Allocate the search storage. The table size must be a power of two.
static void space_init(SearchSpace *s, uint16_t n)
{
    memset(s, 0, sizeof(*s));
    s->n = n;
    s->capacity = 16384;
    s->table_cap = 32768;
    s->heap_cap = 16384;

    s->keys = xmalloc(s->capacity * sizeof(StateKey));
    s->g_cost = xmalloc(s->capacity * sizeof(uint32_t));
    s->closed = xcalloc(s->capacity, sizeof(uint8_t));
    s->table = xcalloc(s->table_cap, sizeof(uint32_t));
    s->heap = xmalloc(s->heap_cap * sizeof(HeapNode));
}

// Free the search storage.
static void space_free(SearchSpace *s)
{
    free(s->keys);
    free(s->g_cost);
    free(s->closed);
    free(s->table);
    free(s->heap);
    memset(s, 0, sizeof(*s));
}

// Double the hash table and reinsert every state.
// Linear probing slows down when the table is too full, so we grow at 70% load.
// https://en.wikipedia.org/wiki/Linear_probing
static void space_rehash(SearchSpace *s)
{
    uint32_t new_cap = s->table_cap * 2;
    uint32_t *new_tbl = xcalloc(new_cap, sizeof(uint32_t));
    uint32_t mask = new_cap - 1;

    for (uint32_t i = 0; i < s->count; i++) {
        uint32_t slot = (uint32_t)hash_key(&s->keys[i], s->n) & mask;
        while (new_tbl[slot] != 0) slot = (slot + 1) & mask;
        new_tbl[slot] = i + 1;
    }

    free(s->table);
    s->table = new_tbl;
    s->table_cap = new_cap;
}

// Heap order: lower f first, then lower tie_sum, then higher g.
static inline bool node_less(HeapNode a, HeapNode b)
{
    if (a.f != b.f) return a.f < b.f;
    if (a.tie_sum != b.tie_sum) return a.tie_sum < b.tie_sum;
    return a.g > b.g;
}

// Insert a node into the binary min-heap. The new node moves up until its parent is smaller.
// https://en.wikipedia.org/wiki/Binary_heap
static void heap_push(SearchSpace *s, HeapNode node)
{
    if (s->heap_size == s->heap_cap) {
        s->heap_cap *= 2;
        s->heap = xrealloc(s->heap, s->heap_cap * sizeof(HeapNode));
    }
    uint32_t idx = s->heap_size++;
    while (idx > 0) {
        uint32_t parent = (idx - 1) >> 1;
        if (!node_less(node, s->heap[parent])) break;
        s->heap[idx] = s->heap[parent];
        idx = parent;
    }
    s->heap[idx] = node;
}

// Remove the smallest node from the heap.
// The last node is moved to the root and sifted down. Its children must be
// compared against that moving node, not against the old root. Comparing
// against the old root was the bug that made A* return suboptimal answers.
// https://en.wikipedia.org/wiki/Binary_heap
static HeapNode heap_pop(SearchSpace *s)
{
    HeapNode top = s->heap[0];
    HeapNode last = s->heap[--s->heap_size];
    uint32_t idx = 0;

    while (1) {
        uint32_t left = (idx << 1) + 1;
        uint32_t right = left + 1;
        uint32_t best = idx;
        HeapNode best_node = last;

        if (left < s->heap_size && node_less(s->heap[left], best_node)) {
            best = left;
            best_node = s->heap[left];
        }
        if (right < s->heap_size && node_less(s->heap[right], best_node)) {
            best = right;
            best_node = s->heap[right];
        }
        if (best == idx) break;
        s->heap[idx] = s->heap[best];
        idx = best;
    }
    s->heap[idx] = last;
    return top;
}

// Store a state, or improve it if this path is cheaper.
// A cheaper path reopens a closed state. Old heap entries are not removed. They
// are skipped when popped because their g no longer matches.
static void space_push(SearchSpace *s, const StateKey *key,
                       uint32_t g, uint32_t h, uint32_t tie_sum)
{
    if ((s->count + 1) * 10 >= s->table_cap * 7) {
        space_rehash(s);
    }

    uint32_t mask = s->table_cap - 1;
    uint32_t slot = (uint32_t)hash_key(key, s->n) & mask;

    while (s->table[slot] != 0) {
        uint32_t idx = s->table[slot] - 1;
        if (keys_equal(&s->keys[idx], key, s->n)) {
            if (g < s->g_cost[idx]) {
                s->g_cost[idx] = g;
                s->closed[idx] = 0;
                heap_push(s, (HeapNode){ .f = g + h, .tie_sum = tie_sum, .g = g, .state_idx = idx });
            }
            return;
        }
        slot = (slot + 1) & mask;
    }

    if (s->count == s->capacity) {
        s->capacity *= 2;
        s->keys = xrealloc(s->keys, s->capacity * sizeof(StateKey));
        s->g_cost = xrealloc(s->g_cost, s->capacity * sizeof(uint32_t));
        s->closed = xrealloc(s->closed, s->capacity * sizeof(uint8_t));
    }

    uint32_t idx = s->count++;
    s->keys[idx] = *key;
    s->g_cost[idx] = g;
    s->closed[idx] = 0;
    s->table[slot] = idx + 1;
    heap_push(s, (HeapNode){ .f = g + h, .tie_sum = tie_sum, .g = g, .state_idx = idx });
}

// Can every robot get its own shelter within limit steps?
// Uses Kuhn's augmenting-path algorithm, written as an iterative DFS.
// https://cp-algorithms.com/graph/kuhn_maximum_bipartite_matching.html
static bool can_match_within(uint16_t n, uint16_t m,
                             const uint32_t *robot_shelter_dist,
                             uint32_t limit)
{
    int match_shelter[MAX_ROBOTS];
    for (uint16_t j = 0; j < m; j++) match_shelter[j] = -1;

    for (uint16_t r = 0; r < n; r++) {
        uint16_t vis_mask = 0;
        int stack_r[MAX_ROBOTS];
        uint16_t next_s[MAX_ROBOTS];
        int chosen_s[MAX_ROBOTS];
        int top = 0;
        stack_r[0] = (int)r;
        next_s[0] = 0;
        chosen_s[0] = -1;
        bool augmented = false;

        while (top >= 0) {
            int cur_r = stack_r[top];
            uint16_t s = next_s[top];
            bool pushed = false;

            while (s < m) {
                next_s[top] = s + 1;
                if (!(vis_mask & (1u << s)) &&
                    robot_shelter_dist[(size_t)cur_r * m + s] <= limit) {
                    vis_mask |= (uint16_t)(1u << s);
                    chosen_s[top] = (int)s;
                    if (match_shelter[s] < 0) {
                        // Free shelter found. Flip the assignments along the path.
                        for (int k = 0; k <= top; k++) {
                            match_shelter[chosen_s[k]] = stack_r[k];
                        }
                        augmented = true;
                        break;
                    } else {
                        // Shelter is taken. Try to move its robot somewhere else.
                        top++;
                        stack_r[top] = match_shelter[s];
                        next_s[top] = 0;
                        chosen_s[top] = -1;
                        pushed = true;
                        break;
                    }
                }
                s++;
            }
            if (augmented) break;
            if (!pushed) top--;   // No options left at this level, so backtrack.
        }
        if (!augmented) return false;
    }
    return true;
}

// Part 2 lower bound: the smallest T such that every robot can reach a distinct
// shelter within T steps, ignoring other robots. Each broadcast moves a robot at
// most one step, so the real answer is never smaller. That makes it admissible.
// Binary search on T, between the largest nearest-shelter distance and a greedy upper bound.
// https://en.wikipedia.org/wiki/Bottleneck_traveling_salesman_problem
// https://en.wikipedia.org/wiki/Binary_search
static void eval_heuristic_broadcast(const StateKey *key, uint16_t n, uint16_t m,
                                     const uint32_t *all_shelter_dists,
                                     uint32_t *out_h, uint32_t *out_tie_sum)
{
    uint32_t mat[MAX_ROBOTS * MAX_ROBOTS];
    uint32_t lo = 0;
    uint32_t sum_nearest = 0;

    // Copy the distances. Track the largest nearest-shelter distance as the lower bound.
    for (uint16_t i = 0; i < n; i++) {
        const uint32_t *row = &all_shelter_dists[(size_t)key->pos[i] * m];
        uint32_t best_r = UINT32_MAX;
        for (uint16_t j = 0; j < m; j++) {
            uint32_t d = row[j];
            mat[(size_t)i * m + j] = d;
            if (d < best_r) best_r = d;
        }
        if (best_r > lo) lo = best_r;
        sum_nearest += best_r;
    }

    // Greedy: each robot takes its closest free shelter. This always gives a valid
    // matching, so its worst distance is an upper bound.
    uint16_t used_mask = 0;
    uint32_t greedy_max = 0;
    uint32_t greedy_sum = 0;
    for (uint16_t i = 0; i < n; i++) {
        uint32_t best_d = UINT32_MAX;
        uint16_t best_j = 0;
        for (uint16_t j = 0; j < m; j++) {
            if (!(used_mask & (1u << j))) {
                uint32_t d = mat[(size_t)i * m + j];
                if (d < best_d) {
                    best_d = d;
                    best_j = j;
                }
            }
        }
        used_mask |= (uint16_t)(1u << best_j);
        if (best_d > greedy_max) greedy_max = best_d;
        greedy_sum += best_d;
    }

    // Find the smallest T that still allows a full matching.
    uint32_t hi = greedy_max;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        if (can_match_within(n, m, mat, mid)) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }

    *out_h = lo;
    *out_tie_sum = (greedy_sum < UINT32_MAX / 4) ? greedy_sum : sum_nearest;
}

// True when every robot stands on a shelter.
static inline bool all_in_shelters(const uint8_t *is_shelter, const StateKey *k, uint16_t n)
{
    for (uint16_t i = 0; i < n; i++) {
        if (!is_shelter[k->pos[i]]) return false;
    }
    return true;
}

// Part 1 move: move one robot one step. Fails on a wall or an occupied cell.
static inline bool step_single(const int32_t *next_cell, const StateKey *cur,
                               StateKey *out, uint16_t n, uint16_t r_idx, int dir)
{
    int32_t dest = next_cell[(size_t)cur->pos[r_idx] * 4 + (size_t)dir];
    if (dest < 0) return false;
    uint16_t target = (uint16_t)dest;
    for (uint16_t i = 0; i < n; i++) {
        if (i != r_idx && cur->pos[i] == target) return false;
    }
    *out = *cur;
    out->pos[r_idx] = target;
    sort_positions(out->pos, n);
    return true;
}

// Part 2 move: apply one direction to all robots.
// A robot moves if its target cell is open, or if the robot in that cell also moves.
// Robots are processed from the front of the direction backward, so a chain can move together.
static inline bool step_broadcast(const int32_t *next_cell, int16_t *occ,
                                  const StateKey *cur, StateKey *out,
                                  uint16_t n, int dir)
{
    uint8_t moved[MAX_ROBOTS] = {0};

    // occ[cell] = index of the robot on that cell, or -1 if empty.
    for (uint16_t i = 0; i < n; i++) {
        occ[cur->pos[i]] = (int16_t)i;
    }

    bool any_moved = false;
    bool forward = (dir == 0 || dir == 2);   // Up and Left: process the front first.
    for (int step = 0; step < (int)n; step++) {
        uint16_t i = forward ? (uint16_t)step : (uint16_t)((int)n - 1 - step);
        int32_t dest = next_cell[(size_t)cur->pos[i] * 4 + (size_t)dir];
        if (dest < 0) continue;
        int16_t blocker = occ[dest];
        if (blocker < 0 || moved[blocker]) {
            moved[i] = 1;
            any_moved = true;
        }
    }

    for (uint16_t i = 0; i < n; i++) {
        out->pos[i] = moved[i]
            ? (uint16_t)next_cell[(size_t)cur->pos[i] * 4 + (size_t)dir]
            : cur->pos[i];
        occ[cur->pos[i]] = -1;
    }

    if (!any_moved) return false;   // Nothing moved, so this is not a new state.
    sort_positions(out->pos, n);
    return true;
}

// Shortest walking distance from every cell to every shelter.
// Runs a BFS from each shelter. Robots are ignored, so these are lower bounds.
// https://en.wikipedia.org/wiki/Breadth-first_search
static void compute_all_shelter_dists(size_t total, size_t width, size_t height,
                                      const char *grid, const uint16_t *shelters,
                                      uint16_t m, uint32_t *all_dists)
{
    const uint32_t INF = UINT32_MAX / 4;
    for (size_t i = 0; i < total * m; i++) all_dists[i] = INF;

    size_t *q = xmalloc(total * sizeof(size_t));

    for (uint16_t s = 0; s < m; s++) {
        size_t head = 0, tail = 0;
        uint16_t start = shelters[s];
        all_dists[(size_t)start * m + s] = 0;
        q[tail++] = start;

        while (head < tail) {
            size_t cur = q[head++];
            int x = (int)(cur % width);
            int y = (int)(cur / width);
            uint32_t nd = all_dists[cur * m + s] + 1;

            for (int d = 0; d < 4; d++) {
                int nx = x + DX[d];
                int ny = y + DY[d];
                if (nx < 0 || nx >= (int)width || ny < 0 || ny >= (int)height) continue;
                size_t nc = (size_t)ny * width + (size_t)nx;
                if (grid[nc] != '#' && nd < all_dists[nc * m + s]) {
                    all_dists[nc * m + s] = nd;
                    q[tail++] = nc;
                }
            }
        }
    }
    free(q);
}

// Part 1 search: A* where each step moves one robot.
// The heuristic is the sum of each robot's distance to its nearest shelter.
// One move changes that sum by at most 1, so it never overestimates.
// https://en.wikipedia.org/wiki/A*_search_algorithm
// https://en.wikipedia.org/wiki/Admissible_heuristic
static int64_t solve_part1_astar(const uint8_t *is_shelter, const StateKey *start,
                                 uint16_t n, uint16_t m,
                                 const int32_t *next_cell,
                                 const uint32_t *all_dists,
                                 size_t *out_expanded)
{
    *out_expanded = 0;
    if (all_in_shelters(is_shelter, start, n)) return 0;

    SearchSpace space;
    space_init(&space, n);

    uint32_t sum0 = 0;
    for (uint16_t i = 0; i < n; i++) {
        uint32_t best = UINT32_MAX;
        for (uint16_t j = 0; j < m; j++) {
            uint32_t d = all_dists[(size_t)start->pos[i] * m + j];
            if (d < best) best = d;
        }
        sum0 += best;
    }
    space_push(&space, start, 0, sum0, sum0);

    int64_t answer = -1;
    while (space.heap_size > 0) {
        HeapNode top = heap_pop(&space);
        uint32_t idx = top.state_idx;
        if (space.closed[idx] || top.g != space.g_cost[idx]) continue;

        uint32_t g = space.g_cost[idx];
        StateKey cur = space.keys[idx];

        // The goal is checked when a state is popped, which keeps the answer optimal.
        if (all_in_shelters(is_shelter, &cur, n)) {
            answer = (int64_t)g;
            break;
        }

        space.closed[idx] = 1;
        (*out_expanded)++;

        StateKey nxt;
        for (uint16_t r = 0; r < n; r++) {
            for (int d = 0; d < 4; d++) {
                if (!step_single(next_cell, &cur, &nxt, n, r, d)) continue;
                uint32_t sum = 0;
                for (uint16_t i = 0; i < n; i++) {
                    uint32_t best = UINT32_MAX;
                    for (uint16_t j = 0; j < m; j++) {
                        uint32_t dist = all_dists[(size_t)nxt.pos[i] * m + j];
                        if (dist < best) best = dist;
                    }
                    sum += best;
                }
                space_push(&space, &nxt, g + 1, sum, sum);
            }
        }
    }

    space_free(&space);
    return answer;
}

// Part 2 search: A* where each step is a broadcast in one of four directions.
// The heuristic is the bottleneck matching bound (see eval_heuristic_broadcast).
// https://en.wikipedia.org/wiki/A*_search_algorithm
// https://en.wikipedia.org/wiki/Dijkstra%27s_algorithm
static int64_t solve_part2_astar(const uint8_t *is_shelter, const StateKey *start,
                                 uint16_t n, uint16_t m,
                                 const int32_t *next_cell,
                                 const uint32_t *all_dists,
                                 int16_t *occ,
                                 size_t *out_expanded)
{
    *out_expanded = 0;
    if (all_in_shelters(is_shelter, start, n)) return 0;

    SearchSpace space;
    space_init(&space, n);

    uint32_t h0 = 0, tie0 = 0;
    eval_heuristic_broadcast(start, n, m, all_dists, &h0, &tie0);
    space_push(&space, start, 0, h0, tie0);

    int64_t answer = -1;
    while (space.heap_size > 0) {
        HeapNode top = heap_pop(&space);
        uint32_t idx = top.state_idx;
        if (space.closed[idx] || top.g != space.g_cost[idx]) continue;

        uint32_t g = space.g_cost[idx];
        StateKey cur = space.keys[idx];

        if (all_in_shelters(is_shelter, &cur, n)) {
            answer = (int64_t)g;
            break;
        }

        space.closed[idx] = 1;
        (*out_expanded)++;

        StateKey nxt;
        for (int d = 0; d < 4; d++) {
            if (!step_broadcast(next_cell, occ, &cur, &nxt, n, d)) continue;
            uint32_t h = 0, tie = 0;
            eval_heuristic_broadcast(&nxt, n, m, all_dists, &h, &tie);
            space_push(&space, &nxt, g + 1, h, tie);
        }
    }

    space_free(&space);
    return answer;
}

// Result for one region.
typedef struct {
    bool ok;
    int64_t part1;
    int64_t part2;
} RegionResult;

// Parse one region, build the lookup tables, and run both searches.
static RegionResult solve_region(const Region *r, unsigned region_num)
{
    RegionResult res = { .ok = false, .part1 = -1, .part2 = -1 };
    if (r->count == 0) {
        res.ok = true;
        res.part1 = 0;
        res.part2 = 0;
        return res;
    }

    size_t width = 0;
    for (size_t y = 0; y < r->count; y++) {
        size_t len = strlen(r->rows[y]);
        if (len > width) width = len;
    }
    size_t height = r->count;
    size_t total = width * height;

    // Cell indices are stored as uint16_t, so the region must fit in 65535 cells.
    if (width == 0 || total > UINT16_MAX) {
        fprintf(stderr, "Region %u exceeds 16-bit cell index limit.\n", region_num);
        return res;
    }

    char *grid = xmalloc(total);
    memset(grid, '#', total);     // Short rows are padded with walls.
    uint8_t *is_shelter = xcalloc(total, sizeof(uint8_t));

    StateKey start = {0};
    uint16_t shelters[MAX_ROBOTS];
    uint16_t n = 0;
    uint16_t m = 0;

    for (size_t y = 0; y < height; y++) {
        for (size_t x = 0; r->rows[y][x] != '\0'; x++) {
            char c = r->rows[y][x];
            size_t cell = y * width + x;
            grid[cell] = c;
            if (c == '@') {
                if (n >= MAX_ROBOTS) {
                    fprintf(stderr, "Region %u has more than %d robots.\n", region_num, MAX_ROBOTS);
                    free(grid);
                    free(is_shelter);
                    return res;
                }
                start.pos[n++] = (uint16_t)cell;
            } else if (c == 'S') {
                if (m >= MAX_ROBOTS) {
                    fprintf(stderr, "Region %u has more than %d shelters.\n", region_num, MAX_ROBOTS);
                    free(grid);
                    free(is_shelter);
                    return res;
                }
                is_shelter[cell] = 1;
                shelters[m++] = (uint16_t)cell;
            }
        }
    }

    sort_positions(start.pos, n);

    printf("\nRegion %u (%zu x %zu): %u robots, %u shelters\n",
           region_num, width, height, n, m);
    fflush(stdout);

    // next_cell[cell * 4 + d] = where a move from cell in direction d lands, or -1.
    int32_t *next_cell = xmalloc(total * 4 * sizeof(int32_t));
    for (size_t cell = 0; cell < total; cell++) {
        int x = (int)(cell % width);
        int y = (int)(cell / width);
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d];
            int ny = y + DY[d];
            int32_t dest = -1;
            if (nx >= 0 && nx < (int)width && ny >= 0 && ny < (int)height) {
                size_t cand = (size_t)ny * width + (size_t)nx;
                if (grid[cand] != '#') dest = (int32_t)cand;
            }
            next_cell[cell * 4 + (size_t)d] = dest;
        }
    }

    uint32_t *all_dists = xmalloc(total * m * sizeof(uint32_t));
    compute_all_shelter_dists(total, width, height, grid, shelters, m, all_dists);

    // Scratch space for step_broadcast: cell -> robot index, or -1.
    int16_t *occ = xmalloc(total * sizeof(int16_t));
    for (size_t i = 0; i < total; i++) occ[i] = -1;

    size_t exp1 = 0, exp2 = 0;
    int64_t p1 = solve_part1_astar(is_shelter, &start, n, m, next_cell, all_dists, &exp1);
    int64_t p2 = solve_part2_astar(is_shelter, &start, n, m, next_cell, all_dists, occ, &exp2);

    printf("  Part 1: %" PRId64 " (expanded: %zu)\n", p1, exp1);
    printf("  Part 2: %" PRId64 " (expanded: %zu)\n", p2, exp2);
    fflush(stdout);

    free(grid);
    free(is_shelter);
    free(next_cell);
    free(all_dists);
    free(occ);

    if (p1 < 0 || p2 < 0) return res;

    res.ok = true;
    res.part1 = p1;
    res.part2 = p2;
    return res;
}

// Print a 128-bit unsigned integer. printf has no built-in support for it.
static void print_u128(__uint128_t v)
{
    if (v >= 10) print_u128(v / 10);
    putchar((char)('0' + (int)(v % 10)));
}

// Read input/input.txt, solve each region, and multiply the answers.
// The product uses __uint128_t because it can exceed 64 bits.
int main(void)
{
    const char *path = "input/input.txt";
    FILE *fp = fopen(path, "r");
    if (!fp) die(path);

    Region map_region = {0};
    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;
    unsigned reg_num = 0;
    __uint128_t prod1 = 1;
    __uint128_t prod2 = 1;
    bool ok = true;

    while ((nread = getline(&line, &cap, fp)) != -1) {
        // Strip the newline, including \r for CRLF files.
        while (nread > 0 && (line[nread - 1] == '\n' || line[nread - 1] == '\r')) {
            line[--nread] = '\0';
        }
        if (nread == 0) {
            if (map_region.count > 0) {
                RegionResult r = solve_region(&map_region, ++reg_num);
                if (!r.ok) { ok = false; break; }
                prod1 *= (__uint128_t)r.part1;
                prod2 *= (__uint128_t)r.part2;
                free_region(&map_region);
            }
        } else {
            add_row(&map_region, line);
        }
    }

    // The last region may not end with a blank line.
    if (ok && map_region.count > 0) {
        RegionResult r = solve_region(&map_region, ++reg_num);
        if (!r.ok) ok = false;
        else {
            prod1 *= (__uint128_t)r.part1;
            prod2 *= (__uint128_t)r.part2;
        }
    }

    free_region(&map_region);
    free(line);
    fclose(fp);

    if (!ok) return EXIT_FAILURE;

    printf("\n========================================\n");
    printf("Regions solved: %u\n", reg_num);
    printf("Part 1 Final Product: ");
    print_u128(prod1);
    putchar('\n');
    printf("Part 2 Final Product: ");
    print_u128(prod2);
    putchar('\n');

    return EXIT_SUCCESS;
}