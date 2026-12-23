#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <pthread.h>
#include <time.h>

#define ITERS 100000
#define FMA_OPS 5000

static double *times;
static int tidx;

void *worker(void *arg) {
    int id = *(int *)arg;
    double a = 1.0000001 + id * 1e-7, b = 0.9999999;
    double r0=1.0, r1=2.0, r2=3.0, r3=4.0;
    times = malloc(ITERS * sizeof(double));
    for (int i = 0; i < ITERS; i++) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int j = 0; j < FMA_OPS; j++) {
            r0 = fma(r0, b, a);
            r1 = fma(r1, b, a);
            r2 = fma(r2, b, a);
            r3 = fma(r3, b, a);
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        times[i] = (t1.tv_sec - t0.tv_sec) * 1e9 + (t1.tv_nsec - t0.tv_nsec);
    }
    double sum = 0, sq = 0;
    for (int i = 0; i < ITERS; i++) { sum += times[i]; sq += times[i]*times[i]; }
    double mean = sum / ITERS;
    double var = sq / ITERS - mean * mean;
    printf("T%d: mean=%.1f ns  stddev=%.1f ns  ns/op=%.2f  GFMA/s=%.2f\n",
           id, mean, sqrt(var), mean / (FMA_OPS*4), (double)(FMA_OPS*4) / mean);
    if (r0+r1+r2+r3 == 12345.678) puts("dead");
    return NULL;
}

int main() {
    pthread_t t1, t2; int a = 0, b = 1;
    pthread_create(&t1, NULL, worker, &a);
    pthread_create(&t2, NULL, worker, &b);
    pthread_join(t1, NULL); pthread_join(t2, NULL);
    return 0;
}
