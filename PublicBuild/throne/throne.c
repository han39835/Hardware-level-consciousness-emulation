/* throne.c - Figure8 THRONE: interleave two 144-byte traces
 *
 * Input:  plate_a.bin (589,824 bytes = 36×4096×f32)
#include <string.h>
#include <string.h>
 *         plate_b.bin (589,824 bytes = 36×4096×f32)
 * Output: throne.bin  (144 bytes = 36×f32)
 *
 * The SOCKET is the function `combo()` below.
 * Swap it. Everything else stays.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string.h>
#include <stdint.h>

#define LAYERS 36
#define EMBD   4096

/* ============================================================
 * SOCKET: this is the only function you change.
 * Takes two 36-float arrays (one per layer max),
 * returns the interleaved 36-float result.
 * ============================================================ */
void combo(const float *a, const float *b, float *out) {
    for (int i = 0; i < LAYERS; i++) {
        if (i < 25) {
            // First half: A dominates low 16 bits, B dominates high 16 bits
            uint32_t ua, ub;
            memcpy(&ua, &a[i], 4);
            memcpy(&ub, &b[i], 4);
            uint32_t mixed = (ua & 0xFFFF) | (ub & 0xFFFF0000);
            memcpy(&out[i], &mixed, 4);
        } else {
            // Second half: B dominates low 16 bits, A dominates high 16 bits
            uint32_t ua, ub;
            memcpy(&ua, &a[i], 4);
            memcpy(&ub, &b[i], 4);
            uint32_t mixed = (ub & 0xFFFF) | (ua & 0xFFFF0000);
            memcpy(&out[i], &mixed, 4);
        }
    }
}
/* ============================================================
 * END SOCKET
 * ============================================================ */

static float collapse(const float *data) {
    float mx = -1e30f;
    for (int i = 0; i < EMBD; i++)
        if (data[i] > mx) mx = data[i];
    return mx;
}

int main(int argc, char **argv) {
    const char *fa = argc > 1 ? argv[1] : "plate_a.bin";
    const char *fb = argc > 2 ? argv[2] : "plate_b.bin";
    const char *fo = argc > 3 ? argv[3] : "throne.bin";

    float *pa = malloc(LAYERS * EMBD * sizeof(float));
    float *pb = malloc(LAYERS * EMBD * sizeof(float));
    float  ca[LAYERS], cb[LAYERS], out[LAYERS];

    FILE *f;

    f = fopen(fa, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", fa); return 1; }
    fread(pa, sizeof(float), LAYERS * EMBD, f);
    fclose(f);

    f = fopen(fb, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", fb); return 1; }
    fread(pb, sizeof(float), LAYERS * EMBD, f);
    fclose(f);

    for (int i = 0; i < LAYERS; i++) {
        ca[i] = collapse(pa + i * EMBD);
        cb[i] = collapse(pb + i * EMBD);
    }

    combo(ca, cb, out);

    f = fopen(fo, "wb");
    fwrite(out, sizeof(float), LAYERS, f);
    fclose(f);

    printf("throne: %d bytes\n", LAYERS * 4);
    printf("  A: ");
    for (int i = 0; i < LAYERS; i++) printf("%.2f ", ca[i]);
    printf("\n  B: ");
    for (int i = 0; i < LAYERS; i++) printf("%.2f ", cb[i]);
    printf("\n  OUT: ");
    for (int i = 0; i < LAYERS; i++) printf("%.2f ", out[i]);
    printf("\n");

    free(pa); free(pb);
    return 0;
}
