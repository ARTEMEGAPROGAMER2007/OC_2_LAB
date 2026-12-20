#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <limits.h>

#define MAX_THREADS 64

typedef struct {
    long long first, count, rounds, difference;
    long long wins1, wins2, draws;
} Task;

static uint64_t random64(uint64_t *state)
{
    uint64_t x = (*state += 0x9e3779b97f4a7c15ULL);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

static int die(uint64_t *state)
{
    uint64_t x;
    do {
        x = random64(state);
    } while (x < 4);
    return 1 + (int)(x % 6);
}

static DWORD WINAPI simulate(void *arg)
{
    Task *task = arg;
    long long wins1 = 0, wins2 = 0;
    for (long long i = 0; i < task->count; i++) {
        uint64_t seed = (uint64_t)(task->first + i);
        uint64_t state = random64(&seed);
        long long diff = task->difference;

        for (long long j = 0; j < task->rounds; j++) {
            diff += die(&state);
            diff += die(&state);
            diff -= die(&state);
            diff -= die(&state);
        }
        if (diff > 0)
            wins1++;
        else if (diff < 0)
            wins2++;
    }
    task->wins1 = wins1;
    task->wins2 = wins2;
    task->draws = task->count - wins1 - wins2;
    return 0;
}

static int parse(const char *text, long long *value)
{
    char *end;
    errno = 0;
    *value = strtoll(text, &end, 10);
    if (errno || end == text)
        return 0;
    while (isspace((unsigned char)*end))
        end++;
    return *end == 0;
}

static int read_number(long long *value)
{
    char text[64];
    if (scanf("%63s", text) != 1)
        return 0;
    return strlen(text) < 63 && parse(text, value);
}

static void show(const char *label, long long count, long long n)
{
    printf("%s: %lld (%.4f%%)\n", label, count, 100.0 * count / n);
}

int main(int argc, char **argv)
{
    long long limit, k, round, a, b, n;
    if (!(argc == 2 || (argc == 3 && !strcmp(argv[1], "-t"))) ||
        !parse(argv[argc - 1], &limit) || limit < 1 || limit > MAX_THREADS) {
        fprintf(stderr, "Usage: main.exe -t N (1 to 64)\n");
        return 1;
    }

    puts("Enter K, next round (1..K+1), score 1, score 2, experiments:");
    if (!read_number(&k) || !read_number(&round) || !read_number(&a) ||
        !read_number(&b) || !read_number(&n) || k < 1 || k > INT_MAX ||
        round < 1 || round > k + 1 || n < 1) {
        fprintf(stderr, "Invalid game parameters.\n");
        return 1;
    }
    long long played = round - 1;
    if (a < 2 * played || a > 12 * played ||
        b < 2 * played || b > 12 * played) {
        fprintf(stderr, "Impossible scores for this round.\n");
        return 1;
    }

    int p = (int)(limit < n ? limit : n);
    Task tasks[MAX_THREADS] = {0};
    HANDLE threads[MAX_THREADS];
    LARGE_INTEGER freq, start, stop;
    printf("PID: %lu, computing threads: %d\n", GetCurrentProcessId(), p);
    fflush(stdout);
    if (!QueryPerformanceFrequency(&freq) || !QueryPerformanceCounter(&start))
        return 1;

    long long first = 0;
    for (int i = 0; i < p; i++) {
        tasks[i].first = first;
        tasks[i].count = n / p + (i < n % p);
        tasks[i].rounds = k - played;
        tasks[i].difference = a - b;
        first += tasks[i].count;
    }

    int created = 0;
    for (int i = 1; i < p; i++) {
        HANDLE h = CreateThread(NULL, 0, simulate, &tasks[i], 0, NULL);
        if (!h) {
            fprintf(stderr, "CreateThread failed: %lu\n", GetLastError());
            break;
        }
        threads[created++] = h;
    }
    if (created == p - 1)
        simulate(&tasks[0]);

    for (int i = 0; i < created; i++) {
        if (WaitForSingleObject(threads[i], INFINITE) != WAIT_OBJECT_0) {
            fprintf(stderr, "Wait failed: %lu\n", GetLastError());
            ExitProcess(1);
        }
        CloseHandle(threads[i]);
    }
    if (created != p - 1)
        return 1;

    long long wins1 = 0, wins2 = 0, draws = 0;
    for (int i = 0; i < p; i++) {
        wins1 += tasks[i].wins1;
        wins2 += tasks[i].wins2;
        draws += tasks[i].draws;
    }
    if (!QueryPerformanceCounter(&stop))
        return 1;

    show("Player 1", wins1, n);
    show("Player 2", wins2, n);
    show("Draw", draws, n);
    double seconds = (double)(stop.QuadPart - start.QuadPart) / freq.QuadPart;
    printf("Time: %.6f s\n", seconds);
    return 0;
}
