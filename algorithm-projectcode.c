/* 플레이리스트 셔플 3가지 방식 비교 (단일 파일)
 *
 * 빌드:  cc -std=c17 -O2 -o algorithm-projectcode.out algorithm-projectcode.c
 * 실행:  ./algorithm-projectcode.out            demo + perm 실행
 *        ./algorithm-projectcode.out demo       곡 8개로 세 방식의 출력 확인
 *        ./algorithm-projectcode.out perm       Fisher-Yates 순열 균등성 검정 (n=4, 카이제곱)
 *        ./algorithm-projectcode.out quality    균등성 / 재등장 간격 (CSV, 몇 초)
 *        ./algorithm-projectcode.out time       실행 시간 (CSV, 약 1분)
 *
 * 입력 데이터: 곡 번호 0..n-1 (프로그램이 직접 생성, 외부 데이터 없음)
 */
#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* sqrt() 는 -lm 이 있어야 링크되므로, 표준편차 계산용으로 직접 구현 (뉴턴법) */
static double my_sqrt(double x)
{
    if (x <= 0.0) return 0.0;
    double g = x > 1.0 ? x : 1.0;
    for (int i = 0; i < 60; i++)
        g = 0.5 * (g + x / g);
    return g;
}

/* ---------- 시간 측정: 마이크로초 단위 단조 시계 ---------- */
#ifdef _WIN32
#include <windows.h>
static double now_us(void)
{
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1e6 / (double)f.QuadPart;
}
#else
#include <time.h>
static double now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
}
#endif

/* ---------- 난수 생성기: xorshift64* (세 알고리즘이 공통으로 사용) ----------
 * libc rand()는 Windows에서 RAND_MAX = 32767 이라 n이 크면 rand() % n 이
 * 뒤쪽 곡에 닿지 못한다. 그래서 재현 가능한 64비트 생성기를 직접 쓴다. */
typedef struct { uint64_t state; } rng_t;

static void rng_seed(rng_t *r, uint64_t seed)
{
    /* splitmix64 한 번으로 시드를 섞는다 */
    uint64_t z = seed + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    r->state = z ? z : 1;
}

static uint64_t rng_next(rng_t *r)
{
    uint64_t x = r->state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    r->state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

/* 64비트 값을 % n 하므로 modulo 편향은 n/2^64 수준으로 무시할 수 있다 */
static uint32_t rng_below(rng_t *r, uint32_t n)
{
    return (uint32_t)(rng_next(r) % n);
}

static double rng_unit(rng_t *r)
{
    return (double)(rng_next(r) >> 11) * (1.0 / 9007199254740992.0);  /* 2^53 */
}

/* ---------- 세 가지 셔플 방식 ----------
 * 공통 규칙: out[0..len-1] 에 재생할 곡 번호(0..n-1)를 순서대로 채운다.
 * len == n 이면 "곡 n개짜리 플레이리스트를 한 번 재생하는 순서"이다. */

/* ① 단순 랜덤: 매번 곡 하나를 독립적으로 뽑는다 (중복 허용). O(len) */
static void shuffle_naive(int *out, int len, int n, rng_t *r)
{
    for (int i = 0; i < len; i++)
        out[i] = (int)rng_below(r, (uint32_t)n);
}

/* ② Fisher-Yates: 0..n-1 순열을 만든다. len은 n의 배수, n개 단위로 새 순열을 이어 붙인다. O(len) */
static void shuffle_fisher_yates(int *out, int len, int n, rng_t *r)
{
    for (int base = 0; base + n <= len; base += n) {
        int *p = out + base;
        for (int i = 0; i < n; i++)
            p[i] = i;
        for (int i = n - 1; i > 0; i--) {
            int j = (int)rng_below(r, (uint32_t)(i + 1));
            int t = p[i];
            p[i] = p[j];
            p[j] = t;
        }
    }
}

/* ③ 가중치 랜덤: 가중치에 비례해 뽑고, 뽑힌 곡은 W_PENALTY 로 낮춘 뒤 곡마다 W_RECOVER배 회복(최대 1).
 *    w 는 호출자가 준비한 double[n] 작업 배열. O(len * n) */
#define W_PENALTY 0.05
#define W_RECOVER 1.2

static void shuffle_weighted(int *out, int len, int n, rng_t *r, double *w)
{
    for (int i = 0; i < n; i++)
        w[i] = 1.0;

    for (int t = 0; t < len; t++) {
        /* 1) 가중치 회복(최대 1) + 합계 */
        double total = 0.0;
        for (int i = 0; i < n; i++) {
            double v = w[i] * W_RECOVER;
            if (v > 1.0) v = 1.0;
            w[i] = v;
            total += v;
        }
        /* 2) 누적합을 선형 스캔하며 뽑힌 곡 찾기 */
        double x = rng_unit(r) * total, acc = 0.0;
        int k = n - 1;
        for (int i = 0; i < n; i++) {
            acc += w[i];
            if (x < acc) { k = i; break; }
        }
        /* 3) 기록하고 가중치를 낮춘다 */
        out[t] = k;
        w[k] = W_PENALTY;
    }
}

/* ======================= 실험 코드 ======================= */
#define SEED 42ULL

typedef void (*alg_fn)(int *out, int len, int n, rng_t *r, double *w);

static void run_naive(int *o, int l, int n, rng_t *r, double *w)    { (void)w; shuffle_naive(o, l, n, r); }
static void run_fy(int *o, int l, int n, rng_t *r, double *w)       { (void)w; shuffle_fisher_yates(o, l, n, r); }
static void run_weighted(int *o, int l, int n, rng_t *r, double *w) { shuffle_weighted(o, l, n, r, w); }

static const char *NAMES[3] = { "naive", "fisher_yates", "weighted" };
static const alg_fn FN[3]   = { run_naive, run_fy, run_weighted };

/* 출력 배열 out(n개)을 제외하고 알고리즘이 따로 쓰는 메모리(바이트) */
static size_t extra_bytes(int a, int n) { return a == 2 ? (size_t)n * sizeof(double) : 0; }

static volatile int sink;  /* 컴파일러가 호출을 지우지 못하게 */

static int cmp_d(const void *x, const void *y)
{
    double a = *(const double *)x, b = *(const double *)y;
    return (a > b) - (a < b);
}

/* ---------------- demo ---------------- */
static void mode_demo(void)
{
    static const char *songs[8] = {
        "Song A", "Song B", "Song C", "Song D", "Song E", "Song F", "Song G", "Song H"
    };
    const int n = 8;
    int out[8];
    double w[8];
    rng_t r;

    printf("플레이리스트: 곡 %d개 (A~H)\n\n", n);
    for (int a = 0; a < 3; a++) {
        rng_seed(&r, SEED);
        FN[a](out, n, n, &r, w);
        printf("[%d] %-13s:", a + 1, NAMES[a]);
        for (int i = 0; i < n; i++) printf(" %c", songs[out[i]][5]);
        int seen[8] = {0}, missing = 0;
        for (int i = 0; i < n; i++) seen[out[i]]++;
        for (int i = 0; i < n; i++) if (!seen[i]) missing++;
        printf("   (한 번도 안 나온 곡: %d개)\n", missing);
    }
}

/* ---------------- time ---------------- */
static void mode_time(void)
{
    /* ③은 O(n^2)이라 n이 커질수록 반복 횟수를 줄인다 */
    const int ns[]    = { 10, 100, 1000, 10000, 100000 };
    const int inner[] = { 10000, 1000, 10, 1, 1 };   /* 한 번 재는 동안 호출 횟수 */
    const int reps[]  = { 200, 200, 50, 10, 3 };     /* 측정 반복 */

    printf("n,algorithm,reps,inner,median_us,min_us,extra_bytes\n");
    for (int s = 0; s < 5; s++) {
        int n = ns[s];
        int *out = malloc((size_t)n * sizeof(int));
        double *w = malloc((size_t)n * sizeof(double));
        double *t = malloc((size_t)reps[s] * sizeof(double));
        if (!out || !w || !t) { fprintf(stderr, "메모리 부족\n"); exit(1); }

        for (int a = 0; a < 3; a++) {
            rng_t r;
            rng_seed(&r, SEED);
            FN[a](out, n, n, &r, w);                       /* 워밍업 (측정 제외) */
            for (int k = 0; k < reps[s]; k++) {
                double t0 = now_us();
                for (int c = 0; c < inner[s]; c++) {
                    FN[a](out, n, n, &r, w);
                    sink ^= out[n - 1];
                }
                t[k] = (now_us() - t0) / inner[s];
            }
            qsort(t, (size_t)reps[s], sizeof(double), cmp_d);
            printf("%d,%s,%d,%d,%.3f,%.3f,%zu\n", n, NAMES[a], reps[s], inner[s],
                   t[reps[s] / 2], t[0], extra_bytes(a, n));
            fflush(stdout);
            fprintf(stderr, "time n=%d %s done\n", n, NAMES[a]);
        }
        free(out); free(w); free(t);
    }
}

/* ---------------- quality ---------------- */
/* 길이 5n 스트림(= 플레이리스트를 5바퀴 재생)을 trials번 만들어 평균을 낸다.
 *  - 누락률            : 첫 n곡 재생 동안 한 번도 안 나온 곡의 비율(%)
 *  - 등장횟수 표준편차 : 첫 n곡 재생에서 곡별 등장 횟수의 표준편차 (이상값 0)
 *  - 직후반복률        : 바로 앞 곡과 같은 곡이 나온 비율(%)
 *  - 짧은간격률        : 같은 곡이 직전 max(1, n/10)곡 안에 다시 나온 비율(%) */
static void mode_quality(void)
{
    const int ns[] = { 10, 100, 1000 };
    printf("n,algorithm,trials,missing_pct,count_std,immediate_repeat_pct,short_gap_pct\n");
    for (int s = 0; s < 3; s++) {
        int n = ns[s];
        int trials = 200000 / n;
        int len = 5 * n;
        int thr = n / 10 > 1 ? n / 10 : 1;
        int *out = malloc((size_t)len * sizeof(int));
        int *cnt = malloc((size_t)n * sizeof(int));
        int *last = malloc((size_t)n * sizeof(int));
        double *w = malloc((size_t)n * sizeof(double));
        if (!out || !cnt || !last || !w) { fprintf(stderr, "메모리 부족\n"); exit(1); }

        for (int a = 0; a < 3; a++) {
            rng_t r;
            rng_seed(&r, SEED);
            double miss = 0, stdsum = 0, imm = 0, shrt = 0;
            for (int tr = 0; tr < trials; tr++) {
                FN[a](out, len, n, &r, w);
                memset(cnt, 0, (size_t)n * sizeof(int));
                for (int i = 0; i < n; i++) cnt[out[i]]++;
                double sq = 0;
                for (int i = 0; i < n; i++) {
                    if (cnt[i] == 0) miss++;
                    sq += (double)(cnt[i] - 1) * (cnt[i] - 1);
                }
                stdsum += my_sqrt(sq / n);
                for (int i = 0; i < n; i++) last[i] = -1000000;
                for (int i = 0; i < len; i++) {
                    if (i > 0 && out[i] == out[i - 1]) imm++;
                    if (i - last[out[i]] <= thr) shrt++;
                    last[out[i]] = i;
                }
            }
            printf("%d,%s,%d,%.4f,%.4f,%.4f,%.4f\n", n, NAMES[a], trials,
                   100.0 * miss / ((double)trials * n), stdsum / trials,
                   100.0 * imm / ((double)trials * (len - 1)),
                   100.0 * shrt / ((double)trials * len));
            fflush(stdout);
            fprintf(stderr, "quality n=%d %s done\n", n, NAMES[a]);
        }
        free(out); free(cnt); free(last); free(w);
    }
}

/* ---------------- perm ---------------- */
/* n=4: 순열 24개가 모두 같은 확률(1/24)로 나오는지 카이제곱 검정 */
static void mode_perm(void)
{
    const int n = 4, trials = 240000;
    long cnt[256] = {0};
    int out[4];
    rng_t r;
    rng_seed(&r, SEED);
    for (int t = 0; t < trials; t++) {
        shuffle_fisher_yates(out, n, n, &r);
        cnt[out[0] * 64 + out[1] * 16 + out[2] * 4 + out[3]]++;
    }
    double expect = trials / 24.0, chi2 = 0;
    long mn = trials, mx = 0;
    int kinds = 0;
    for (int i = 0; i < 256; i++) {
        if (!cnt[i]) continue;
        kinds++;
        chi2 += (cnt[i] - expect) * (cnt[i] - expect) / expect;
        if (cnt[i] < mn) mn = cnt[i];
        if (cnt[i] > mx) mx = cnt[i];
    }
    printf("Fisher-Yates n=%d, %d회 실행\n", n, trials);
    printf("나온 순열 종류: %d (기대 24)\n", kinds);
    printf("순열별 횟수: 최소 %ld, 최대 %ld, 기대값 %.0f\n", mn, mx, expect);
    printf("카이제곱 = %.2f (자유도 23, 유의수준 5%% 기준값 35.17)\n", chi2);
    printf("판정: %s\n", chi2 < 35.17 ? "균등 분포를 기각하지 못함 (통과)" : "균등하지 않음 (기각)");
}

int main(int argc, char **argv)
{
    if (argc < 2) {                 /* 인자 없이 실행하면 빠른 확인용으로 demo + perm */
        mode_demo();
        printf("\n");
        mode_perm();
        return 0;
    }
    if (!strcmp(argv[1], "demo")) mode_demo();
    else if (!strcmp(argv[1], "time")) mode_time();
    else if (!strcmp(argv[1], "quality")) mode_quality();
    else if (!strcmp(argv[1], "perm")) mode_perm();
    else { fprintf(stderr, "사용법: %s [demo|time|quality|perm]\n", argv[0]); return 1; }
    return 0;
}
