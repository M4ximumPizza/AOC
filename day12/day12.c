#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_FILE "input/input.txt"

#define ROOM_SIZE 19        // Every room is ROOM_SIZE x ROOM_SIZE.
#define EXPANSIONS 8        // Recursive expansions before the final deploy.
#define MAX_TYPES 128       // Room names are single ASCII characters.

#define TOP 0
#define BOTTOM 1
#define LEFT 2
#define RIGHT 3
#define SIDES 4

#define NODES (ROOM_SIZE * ROOM_SIZE * SIDES)
#define NODE(r, c, s) (((r) * ROOM_SIZE + (c)) * SIDES + (s))

typedef __int128 i128;

#define INF ((i128)1 << 100)

typedef struct {
    char recursive[ROOM_SIZE][ROOM_SIZE];
    char mundane[ROOM_SIZE][ROOM_SIZE];
    int defined;
} Room;

typedef struct {
    // dist[a][b] = fewest steps from the door on side a
    // to the door on side b, staying inside the room.
    i128 dist[SIDES][SIDES];
} Ports;

Room rooms[MAX_TYPES];

// Read every room definition from the input file.
void read_input(void)
{
    FILE *file = fopen(INPUT_FILE, "r");

    if (file == NULL) {
        perror("Failed to open input file");
        exit(1);
    }

    char line[256];
    int current = 0;
    int mode = 0;   // 0 = header, 1 = recursive rows, 2 = mundane rows
    int row = 0;

    while (fgets(line, sizeof(line), file)) {
        if (line[0] == '\n' || line[0] == '\r' || line[0] == '\0')
            continue;

        if (strncmp(line, "Room \"", 6) == 0) {
            current = (unsigned char)line[6];
            rooms[current].defined = 1;
            mode = 1;
            row = 0;
            continue;
        }

        if (mode == 1) {
            memcpy(rooms[current].recursive[row], line, ROOM_SIZE);
            row++;

            if (row == ROOM_SIZE) {
                mode = 2;
                row = 0;
            }
        }
        else if (mode == 2) {
            memcpy(rooms[current].mundane[row], line, ROOM_SIZE);
            row++;

            if (row == ROOM_SIZE)
                mode = 0;
        }
    }

    fclose(file);
}

// Add a candidate distance to a node if it is shorter.
void relax(i128 *dist, int node, i128 value)
{
    if (value < dist[node])
        dist[node] = value;
}

// Distances between the doors of one mundane room.
void mundane_ports(const Room *room, Ports *out)
{
    int mid = ROOM_SIZE / 2;

    int door_y[SIDES] = {0, ROOM_SIZE - 1, mid, mid};
    int door_x[SIDES] = {mid, mid, 0, ROOM_SIZE - 1};

    int dy[4] = {1, -1, 0, 0};
    int dx[4] = {0, 0, 1, -1};

    int dist[ROOM_SIZE][ROOM_SIZE];
    int queue[ROOM_SIZE * ROOM_SIZE];

    for (int s = 0; s < SIDES; s++) {
        for (int y = 0; y < ROOM_SIZE; y++)
            for (int x = 0; x < ROOM_SIZE; x++)
                dist[y][x] = -1;

        int head = 0;
        int tail = 0;

        dist[door_y[s]][door_x[s]] = 0;
        queue[tail++] = door_y[s] * ROOM_SIZE + door_x[s];

        // Breadth-first search through the empty space.
        while (head < tail) {
            int cur = queue[head++];
            int y = cur / ROOM_SIZE;
            int x = cur % ROOM_SIZE;

            for (int k = 0; k < 4; k++) {
                int ny = y + dy[k];
                int nx = x + dx[k];

                if (ny < 0 || nx < 0 || ny >= ROOM_SIZE || nx >= ROOM_SIZE)
                    continue;

                if (room->mundane[ny][nx] != '.' || dist[ny][nx] >= 0)
                    continue;

                dist[ny][nx] = dist[y][x] + 1;
                queue[tail++] = ny * ROOM_SIZE + nx;
            }
        }

        for (int t = 0; t < SIDES; t++) {
            if (dist[door_y[t]][door_x[t]] >= 0)
                out->dist[s][t] = dist[door_y[t]][door_x[t]];
            else
                out->dist[s][t] = INF;
        }
    }
}

// Shortest distances from one door of a block to every node
// on the sub-room boundaries inside that block.
void shortest_inside(const Room *room, const Ports *below,
                     int source, i128 *dist)
{
    int done[NODES];

    for (int n = 0; n < NODES; n++) {
        dist[n] = INF;
        done[n] = 0;
    }

    dist[source] = 0;

    while (1) {
        int u = -1;

        for (int n = 0; n < NODES; n++) {
            if (!done[n] && dist[n] < INF &&
                (u < 0 || dist[n] < dist[u]))
                u = n;
        }

        if (u < 0)
            break;

        done[u] = 1;

        int s = u % SIDES;
        int cell = u / SIDES;
        int r = cell / ROOM_SIZE;
        int c = cell % ROOM_SIZE;

        // Walk through the sub-room this node belongs to.
        const Ports *sub = &below[(unsigned char)room->recursive[r][c]];

        for (int s2 = 0; s2 < SIDES; s2++) {
            if (s2 == s || sub->dist[s][s2] >= INF)
                continue;

            relax(dist, NODE(r, c, s2), dist[u] + sub->dist[s][s2]);
        }

        // Step through a doorway into the neighboring sub-room.
        if (s == RIGHT && c + 1 < ROOM_SIZE)
            relax(dist, NODE(r, c + 1, LEFT), dist[u] + 1);

        if (s == LEFT && c > 0)
            relax(dist, NODE(r, c - 1, RIGHT), dist[u] + 1);

        if (s == BOTTOM && r + 1 < ROOM_SIZE)
            relax(dist, NODE(r + 1, c, TOP), dist[u] + 1);

        if (s == TOP && r > 0)
            relax(dist, NODE(r - 1, c, BOTTOM), dist[u] + 1);
    }
}

// Build the door-to-door distances for every recursive room
// one level up, using the level below as its building blocks.
void build_level(const Ports *below, Ports *above)
{
    int mid = ROOM_SIZE / 2;

    int outer[SIDES] = {
        NODE(0, mid, TOP),
        NODE(ROOM_SIZE - 1, mid, BOTTOM),
        NODE(mid, 0, LEFT),
        NODE(mid, ROOM_SIZE - 1, RIGHT)
    };

    i128 dist[NODES];

    for (int t = 0; t < MAX_TYPES; t++) {
        if (!rooms[t].defined)
            continue;

        for (int i = 0; i < SIDES; i++) {
            shortest_inside(&rooms[t], below, outer[i], dist);

            for (int j = 0; j < SIDES; j++)
                above[t].dist[i][j] = dist[outer[j]];
        }
    }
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
    read_input();

    Ports *below = malloc(sizeof(Ports) * MAX_TYPES);
    Ports *above = malloc(sizeof(Ports) * MAX_TYPES);

    if (below == NULL || above == NULL) {
        perror("malloc");
        return 1;
    }

    // Level 0 is a single mundane room.
    for (int t = 0; t < MAX_TYPES; t++) {
        if (rooms[t].defined)
            mundane_ports(&rooms[t], &below[t]);
    }

    // Level k is room T deployed with k - 1 recursive expansions.
    // The answer is the map after all eight recursive expansions.
    i128 answer = 0;

    for (int level = 1; level <= EXPANSIONS + 1; level++) {
        build_level(below, above);

        if (level == EXPANSIONS + 1)
            answer = above['T'].dist[LEFT][RIGHT];

        Ports *tmp = below;
        below = above;
        above = tmp;
    }

    printf("Part 1: ");
    print_i128(answer);
    printf("\n");

    free(below);
    free(above);

    return 0;
}