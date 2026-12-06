#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>

#define INPUT_FILE "input/input.txt"

typedef struct {
    int *neighbors;
    size_t count;
    size_t capacity;
} Node;

typedef struct {
    Node *nodes;
    size_t count;
    size_t capacity;
} Graph;

static void die(const char *message)
{
    perror(message);
    exit(EXIT_FAILURE);
}

static void graph_init(Graph *graph)
{
    graph->nodes = NULL;
    graph->count = 0;
    graph->capacity = 0;
}

static void graph_resize(Graph *graph, size_t id)
{
    if (id >= graph->capacity) {
        size_t capacity = graph->capacity ? graph->capacity : 16;

        while (capacity <= id) {
            if (capacity > SIZE_MAX / 2) {
                fprintf(stderr, "Node ID too large.\n");
                exit(EXIT_FAILURE);
            }

            capacity *= 2;
        }

        Node *nodes = realloc(
            graph->nodes,
            capacity * sizeof(Node)
        );

        if (!nodes)
            die("realloc");

        memset(
            nodes + graph->capacity,
            0,
            (capacity - graph->capacity) * sizeof(Node)
        );

        graph->nodes = nodes;
        graph->capacity = capacity;
    }

    // Track the highest node ID encountered.
    if (id >= graph->count)
        graph->count = id + 1;
}

static void add_edge(Graph *graph, int a, int b)
{
    graph_resize(graph, (size_t)a);
    graph_resize(graph, (size_t)b);

    Node *node = &graph->nodes[a];

    if (node->count == node->capacity) {
        size_t capacity = node->capacity
                        ? node->capacity * 2
                        : 4;

        int *neighbors = realloc(node->neighbors,
                                 capacity * sizeof(int));

        if (!neighbors)
            die("realloc");

        node->neighbors = neighbors;
        node->capacity = capacity;
    }

    node->neighbors[node->count++] = b;
}

static bool parse_id(const char *text, int *result)
{
    if (!text || !*text)
        return false;

    errno = 0;

    char *end;
    long value = strtol(text, &end, 10);

    if (text == end || errno == ERANGE ||
        value < 0 || value > INT_MAX)
        return false;

    // Allow trailing whitespace.
    while (*end == ' ' || *end == '\t' ||
           *end == '\r' || *end == '\n')
        end++;

    if (*end != '\0')
        return false;

    *result = (int)value;
    return true;
}

static bool parse_line(Graph *graph, char *line)
{
    char *dash = strchr(line, '-');

    if (!dash)
        return false;

    *dash = '\0';

    int source;

    if (!parse_id(line, &source))
        return false;

    char *token = strtok(dash + 1, ",\r\n");

    if (!token)
        return false;

    while (token) {
        int destination;

        if (!parse_id(token, &destination))
            return false;

        if (source != destination) {
            add_edge(graph, source, destination);
            add_edge(graph, destination, source);
        }

        token = strtok(NULL, ",\r\n");
    }

    return true;
}

static void bfs(const Graph *graph, int start, int *distances)
{
    int *queue = malloc(graph->count * sizeof(int));

    if (!queue)
        die("malloc");

    for (size_t i = 0; i < graph->count; i++)
        distances[i] = -1;

    size_t front = 0;
    size_t rear = 0;

    queue[rear++] = start;
    distances[start] = 0;

    while (front < rear) {
        int current = queue[front++];
        const Node *node = &graph->nodes[current];

        for (size_t i = 0; i < node->count; i++) {
            int neighbor = node->neighbors[i];

            if (distances[neighbor] != -1)
                continue;

            distances[neighbor] = distances[current] + 1;
            queue[rear++] = neighbor;
        }
    }

    free(queue);
}

typedef struct {
    int x;
    int y;
} Point;

static int max_int(int a, int b)
{
    return a > b ? a : b;
}

/*
 * Reconstruct each light's grid coordinates using distances
 * from the four corners.
 *
 * Corner 0 is the origin.
 * The two nearest corners are its adjacent corners.
 * The farthest corner is diagonally opposite.
 */
static bool reconstruct_coordinates(
    const Graph *graph,
    const int corners[4],
    int *distances[4],
    Point *coordinates
)
{
    int opposite = -1;
    int adjacent[2];
    int adjacent_count = 0;

    int longest = -1;

    for (int i = 1; i < 4; i++) {
        int distance = distances[0][corners[i]];

        if (distance > longest) {
            longest = distance;
            opposite = i;
        }
    }

    for (int i = 1; i < 4; i++) {
        if (i != opposite)
            adjacent[adjacent_count++] = i;
    }

    int width = distances[0][corners[adjacent[0]]];
    int height = distances[0][corners[adjacent[1]]];

    if (width <= 0 || height <= 0) {
        fprintf(stderr, "Invalid grid dimensions.\n");
        return false;
    }

    if (distances[0][corners[opposite]] != width + height) {
        fprintf(stderr, "Corner distances are inconsistent.\n");
        return false;
    }

    int *dist_a = distances[0];
    int *dist_b = distances[adjacent[0]];
    int *dist_c = distances[adjacent[1]];
    int *dist_d = distances[opposite];

    for (size_t i = 0; i < graph->count; i++) {
        coordinates[i] = (Point){-1, -1};

        if (graph->nodes[i].count == 0)
            continue;

        if (dist_a[i] < 0 || dist_b[i] < 0 ||
            dist_c[i] < 0 || dist_d[i] < 0) {
            fprintf(stderr, "Node %zu is unreachable.\n", i);
            return false;
        }

        /*
         * For a rectangular grid:
         *
         * dA = x + y
         * dB = width - x + y
         * dC = x + height - y
         *
         * Therefore:
         *
         * x = (dA - dB + width) / 2
         * y = (dA - dC + height) / 2
         */

        int x_numerator = dist_a[i] - dist_b[i] + width;
        int y_numerator = dist_a[i] - dist_c[i] + height;

        if (x_numerator % 2 != 0 || y_numerator % 2 != 0) {
            fprintf(stderr, "Invalid coordinate parity at node %zu.\n", i);
            return false;
        }

        int x = x_numerator / 2;
        int y = y_numerator / 2;

        if (x < 0 || x > width || y < 0 || y > height) {
            fprintf(stderr, "Node %zu has invalid coordinates.\n", i);
            return false;
        }

        if (dist_d[i] != (width - x) + (height - y)) {
            fprintf(stderr, "Coordinate validation failed at node %zu.\n", i);
            return false;
        }

        coordinates[i] = (Point){x, y};
    }

    /*
     * Ensure every grid position is occupied exactly once.
     */
    size_t cell_count = (size_t)(width + 1) * (size_t)(height + 1);

    bool *occupied = calloc(cell_count, sizeof(bool));

    if (!occupied)
        die("calloc");

    for (size_t i = 0; i < graph->count; i++) {
        if (graph->nodes[i].count == 0)
            continue;

        int x = coordinates[i].x;
        int y = coordinates[i].y;

        size_t index = (size_t)y * (size_t)(width + 1) + (size_t)x;

        if (occupied[index]) {
            fprintf(stderr,
                    "Multiple lights occupy coordinate (%d,%d).\n",
                    x, y);

            free(occupied);
            return false;
        }

        occupied[index] = true;
    }

    for (size_t i = 0; i < cell_count; i++) {
        if (!occupied[i]) {
            fprintf(stderr, "Grid contains an unoccupied position.\n");
            free(occupied);
            return false;
        }
    }

    free(occupied);

    /*
     * Verify that every connection joins orthogonally adjacent lights.
     */
    for (size_t i = 0; i < graph->count; i++) {
        if (graph->nodes[i].count == 0)
            continue;

        for (size_t j = 0; j < graph->nodes[i].count; j++) {
            int neighbor = graph->nodes[i].neighbors[j];

            int dx = abs(coordinates[i].x - coordinates[neighbor].x);
            int dy = abs(coordinates[i].y - coordinates[neighbor].y);

            if (dx + dy != 1) {
                fprintf(stderr,
                        "Invalid connection: %zu -> %d\n",
                        i, neighbor);
                return false;
            }
        }
    }

    return true;
}


static Point transform_point(Point p, int orientation)
{
    switch (orientation) {
        case 0: return (Point){ p.x,  p.y};
        case 1: return (Point){ p.x, -p.y};
        case 2: return (Point){-p.x,  p.y};
        case 3: return (Point){-p.x, -p.y};

        case 4: return (Point){ p.y,  p.x};
        case 5: return (Point){ p.y, -p.x};
        case 6: return (Point){-p.y,  p.x};
        case 7: return (Point){-p.y, -p.x};

        default: return (Point){0, 0};
    }
}

static bool find_orientation(
    const Point *coordinates,
    Point *result,
    size_t graph_count
)
{
    const Point targets[3] = {
        {47, 30},
        {29, 59},
        {56, 35}
    };

    const int anchors[3] = {1, 2, 3};

    for (int orientation = 0; orientation < 8; orientation++) {
        Point transformed[3];

        for (int i = 0; i < 3; i++) {
            transformed[i] =
                transform_point(coordinates[anchors[i]], orientation);
        }

        /*
         * Translation required to place light 1 correctly.
         */
        int offset_x = targets[0].x - transformed[0].x;
        int offset_y = targets[0].y - transformed[0].y;

        bool matches = true;

        for (int i = 1; i < 3; i++) {
            if (transformed[i].x + offset_x != targets[i].x ||
                transformed[i].y + offset_y != targets[i].y) {
                matches = false;
                break;
            }
        }

        if (!matches)
            continue;

        /*
         * Apply the successful transformation to every light.
         */
        for (size_t i = 0; i < graph_count; i++) {
            if (coordinates[i].x < 0)
                continue;

            Point p = transform_point(coordinates[i], orientation);

            result[i].x = p.x + offset_x;
            result[i].y = p.y + offset_y;
        }

        printf("Orientation: %d\n", orientation);
        printf("Translation: (%d, %d)\n", offset_x, offset_y);

        return true;
    }

    fprintf(stderr, "Could not determine grid orientation.\n");
    return false;
}

static void graph_free(Graph *graph)
{
    for (size_t i = 0; i < graph->capacity; i++)
        free(graph->nodes[i].neighbors);

    free(graph->nodes);
}

int main(void)
{
    FILE *file = fopen(INPUT_FILE, "r");

    if (!file) {
        perror(INPUT_FILE);
        return EXIT_FAILURE;
    }

    Graph graph;
    graph_init(&graph);

    char *line = NULL;
    size_t line_capacity = 0;

    size_t lines_read = 0;
    size_t invalid_lines = 0;

    while (getline(&line, &line_capacity, file) != -1) {
        if (line[0] == '\n' || line[0] == '\r')
            continue;

        lines_read++;

        if (!parse_line(&graph, line)) {
            fprintf(stderr, "Invalid input on line %zu\n",
                    lines_read);
            invalid_lines++;
        }
    }

    free(line);
    fclose(file);

    printf("=== INPUT STATISTICS ===\n");
    printf("Lines read: %zu\n", lines_read);
    printf("Invalid lines: %zu\n", invalid_lines);
    printf("Maximum node ID: %zu\n",
           graph.count ? graph.count - 1 : 0);

    size_t active_nodes = 0;
    size_t directed_edges = 0;
    size_t degree_2 = 0;
    size_t degree_3 = 0;
    size_t degree_4 = 0;

    int corners[4];
    size_t corner_count = 0;

    for (size_t i = 0; i < graph.count; i++) {
        size_t degree = graph.nodes[i].count;

        if (degree == 0)
            continue;

        active_nodes++;
        directed_edges += degree;

        if (degree == 2) {
            degree_2++;

            if (corner_count < 4)
                corners[corner_count] = (int)i;

            corner_count++;
        }

        if (degree == 3)
            degree_3++;

        if (degree == 4)
            degree_4++;
    }

    printf("Active nodes: %zu\n", active_nodes);
    printf("Total connections: %zu\n", directed_edges / 2);
    printf("Degree 2: %zu\n", degree_2);
    printf("Degree 3: %zu\n", degree_3);
    printf("Degree 4: %zu\n", degree_4);

    /*
     * Validate input and identify the four corners.
     */
    printf("\n=== GRID VALIDATION ===\n");

    if (invalid_lines > 0) {
        fprintf(stderr, "Cannot continue: invalid input lines.\n");
        graph_free(&graph);
        return EXIT_FAILURE;
    }

    if (corner_count != 4) {
        fprintf(stderr,
                "Expected 4 degree-2 nodes, found %zu.\n",
                corner_count);

        graph_free(&graph);
        return EXIT_FAILURE;
    }

    printf("Corners: %d, %d, %d, %d\n",
           corners[0], corners[1],
           corners[2], corners[3]);

    /*
     * Calculate distances from each corner to every node.
     */
    int *distances[4] = {NULL, NULL, NULL, NULL};

    for (int i = 0; i < 4; i++) {
        distances[i] = malloc(graph.count * sizeof(int));

        if (!distances[i])
            die("malloc");

        bfs(&graph, corners[i], distances[i]);
    }

    /*
     * PART 1: Find the center.
     *
     * The center is the node equidistant from all four corners.
     */
    printf("\n=== PART 1: CENTER DETECTION ===\n");

    int center = -1;
    size_t candidates = 0;

    for (size_t i = 0; i < graph.count; i++) {
        int distance = distances[0][i];

        if (distance < 0)
            continue;

        bool is_center = true;

        for (int j = 1; j < 4; j++) {
            if (distances[j][i] != distance) {
                is_center = false;
                break;
            }
        }

        if (is_center) {
            center = (int)i;
            candidates++;
        }
    }

    if (candidates == 1) {
        printf("Part 1: %d\n", center);
    } else {
        printf("Center candidates: %zu\n", candidates);
        printf("A unique center could not be established.\n");
    }

    /*
     * PART 2: Reconstruct the grid coordinates.
     *
     * The four corner distances allow us to determine each
     * node's original (x, y) position.
     */
    printf("\n=== PART 2: COORDINATE RECONSTRUCTION ===\n");

    Point *coordinates = malloc(graph.count * sizeof(Point));

    if (!coordinates)
        die("malloc");

    if (!reconstruct_coordinates(
            &graph,
            corners,
            distances,
            coordinates)) {

        fprintf(stderr, "Failed to reconstruct grid coordinates.\n");

        free(coordinates);

        for (int i = 0; i < 4; i++)
            free(distances[i]);

        graph_free(&graph);
        return EXIT_FAILURE;
    }

    printf("Successfully reconstructed %zu grid positions.\n",
           active_nodes);

    /*
     * Verify that the three reference lights and target light exist.
     */
    const int required_ids[] = {1, 2, 3, 2026};

    bool missing_id = false;

    for (size_t i = 0;
         i < sizeof(required_ids) / sizeof(required_ids[0]);
         i++) {

        int id = required_ids[i];

        if ((size_t)id >= graph.count ||
            graph.nodes[id].count == 0) {

            fprintf(stderr, "Required light %d does not exist.\n", id);
            missing_id = true;
        }
    }

    if (missing_id) {
        free(coordinates);

        for (int i = 0; i < 4; i++)
            free(distances[i]);

        graph_free(&graph);
        return EXIT_FAILURE;
    }

    /*
     * Display the original coordinates of the reference lights.
     */
    printf("\n=== REFERENCE LIGHTS ===\n");

    for (int id = 1; id <= 3; id++) {
        printf("Light %d: (%d, %d)\n",
               id,
               coordinates[id].x,
               coordinates[id].y);
    }

    printf("Light 2026: (%d, %d)\n",
           coordinates[2026].x,
           coordinates[2026].y);

    /*
     * The puzzle provides the transformed coordinates of lights
     * 1, 2, and 3. Test all eight rotations/reflections and find
     * the translation that matches those reference coordinates.
     */
    printf("\n=== GRID ORIENTATION ===\n");

    Point *transformed = malloc(graph.count * sizeof(Point));

    if (!transformed)
        die("malloc");

    if (!find_orientation(
            coordinates,
            transformed,
            graph.count)) {

        fprintf(stderr, "Failed to orient the grid.\n");

        free(transformed);
        free(coordinates);

        for (int i = 0; i < 4; i++)
            free(distances[i]);

        graph_free(&graph);
        return EXIT_FAILURE;
    }

    /*
     * Verify the transformed reference coordinates.
     */
    printf("\n=== ORIENTATION VERIFICATION ===\n");

    for (int id = 1; id <= 3; id++) {
        printf("Light %d: (%d, %d)\n",
               id,
               transformed[id].x,
               transformed[id].y);
    }

    /*
     * Print the final answer for Part 2.
     */
    printf("\n=== RESULTS ===\n");

    printf("Part 1: %d\n", center);

    printf("Part 2: %d,%d\n",
           transformed[2026].x,
           transformed[2026].y);

    /*
     * Cleanup.
     */
    free(transformed);
    free(coordinates);

    for (int i = 0; i < 4; i++)
        free(distances[i]);

    graph_free(&graph);

    return candidates == 1 ? EXIT_SUCCESS : EXIT_FAILURE;
}