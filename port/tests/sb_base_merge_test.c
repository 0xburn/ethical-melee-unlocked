/* Host test for the base stage join (sourceport/game/mexstages/stagebuilder_fork/sb_base_merge.c):
 *   sb_base_merge_test <retail .dat> <overlay .dat> <out .dat>
 *   sb_base_merge_test --fuzz <retail .dat> <overlay .dat> <iterations>   (mutated inputs must never crash; ASan)
 * .github/workflows/stagebuilder.yml runs it on hsdtool's stand-in host and checks the result with hsdtool verify
 * against the base plan, as for a direct bake; with no output path it only expects the join to refuse. */
#include <stdio.h>
#include <stdlib.h>

#include "../../sourceport/game/mexstages/stagebuilder_fork/sb_base_merge.h"

static unsigned char* slurp(const char* path, unsigned int* n)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* b = malloc(len > 0 ? (size_t) len : 1);
    if (fread(b, 1, (size_t) len, f) != (size_t) len) {
        exit(2);
    }
    fclose(f);
    *n = (unsigned int) len;
    return b;
}

static unsigned int s_rng = 12345u;
static unsigned int rnd(void)
{
    s_rng = s_rng * 1103515245u + 12345u;
    return s_rng >> 8;
}

/* Mutate a copy of one input (bytes, big-endian words near pointers, truncation) and join; count the joins. */
static int fuzz(const unsigned char* r, unsigned int rn, const unsigned char* o, unsigned int on, long iters)
{
    long ok = 0;
    for (long i = 0; i < iters; i++) {
        const int which = (int) (rnd() % 2);
        unsigned int n = which ? on : rn;
        unsigned char* b = malloc(n);
        const unsigned int cap = n;
        for (unsigned int k = 0; k < n; k++) {
            b[k] = (which ? o : r)[k];
        }
        const int edits = 1 + (int) (rnd() % 8);
        for (int e = 0; e < edits; e++) {
            const unsigned int at = rnd() % (n < cap ? n : cap);
            switch (rnd() % 4) {
            case 0: b[at] = (unsigned char) rnd(); break;
            case 1: b[at & ~3u] = 0xFF; break;
            case 2: if (at < 0x20) b[at] ^= (unsigned char) (1u << (rnd() % 8)); break;
            default: if (rnd() % 16 == 0 && at > 0) n = at; break;
            }
        }
        unsigned char* out = 0;
        unsigned int outn = 0;
        const char* why = 0;
        if (which ? sb_base_merge(r, rn, b, n, &out, &outn, &why) : sb_base_merge(b, n, o, on, &out, &outn, &why)) {
            ok++;
            sb_base_merge_free(out);
        }
        free(b);
    }
    printf("fuzz: %ld iterations, %ld joined\n", iters, ok);
    return 0;
}

int main(int argc, char** argv)
{
    if (argc == 5 && argv[1][0] == '-') {
        unsigned int rn, on;
        unsigned char *r = slurp(argv[2], &rn), *o = slurp(argv[3], &on);
        const int rc = fuzz(r, rn, o, on, atol(argv[4]));
        free(r);
        free(o);
        return rc;
    }
    if (argc < 3) {
        fprintf(stderr, "usage: %s retail overlay [out]\n", argv[0]);
        return 2;
    }
    unsigned int rn, on, outn;
    unsigned char *r = slurp(argv[1], &rn), *o = slurp(argv[2], &on), *out;
    const char* why = 0;
    if (!sb_base_merge(r, rn, o, on, &out, &outn, &why)) {
        printf("refused: %s\n", why);
        free(r);
        free(o);
        return argc > 3 ? 1 : 0;
    }
    if (argc < 4) {
        fprintf(stderr, "expected a refusal\n");
        sb_base_merge_free(out);
        return 1;
    }
    FILE* f = fopen(argv[3], "wb");
    fwrite(out, 1, outn, f);
    fclose(f);
    printf("joined: %u bytes\n", outn);
    sb_base_merge_free(out);
    free(r);
    free(o);
    return 0;
}
