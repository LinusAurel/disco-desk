/* Renders every ambient scene with the firmware's own code, 1:1 as seen on the mounted board.
   cc -O2 -Wall -Wno-unused-function -Isrc tools/scenes.c -o scenes && ./scenes out_dir
   Writes <dir>/NN-name-T.ppm for a few moments per scene, mini thumbnails, and prints the mean
   paint time per scene on this machine. */
#include "deck.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define W 480
#define H 272
static uint32_t frame[W * H];
static uint32_t *surface = frame;
static Deck D;
#include "graphics.inc"
#include "ambient.inc"

static void save(const char *dir, const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    /* undo the 180 degree mount rotation so the image reads as the user sees it */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t c = frame[(H - 1 - y) * W + W - 1 - x];
            unsigned char px[3] = {(unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c};
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    if (argc > 3 && !strcmp(argv[1], "bench")) { /* bench <scene|-1> <frames>: for `/usr/bin/time -l` */
        int s = atoi(argv[2]), n = atoi(argv[3]);
        for (int i = 0; i < n; i++)
            if (s >= 100) { /* 100: bare flush, 101: flush with the whole row touched */
                amb_begin(0, 0);
                for (int y = 0; y < H; y++) {
                    amb_set_base(0x101020u);
                    if (s == 101)
                        amb_touch(0, W);
                    amb_flush(y);
                }
            } else if (s >= 0)
                ambient_scene(s, 100000u + (uint32_t)i * 30u);
        return 0;
    }
    static const uint32_t times[] = {0u, 20000u, 60000u};
    memset(&D, 0, sizeof D);
    for (int s = 0; s < AMB_SCENES; s++) {
        for (unsigned t = 0; t < sizeof times / sizeof *times; t++) {
            char name[64];
            ambient_scene(s, times[t] + 100000u);
            snprintf(name, sizeof name, "%02d-t%u", s, (unsigned)(times[t] / 1000u));
            save(dir, name);
        }
        clock_t c0 = clock();
        for (int i = 0; i < 60; i++)
            ambient_scene(s, 100000u + (uint32_t)i * 30u);
        double ms = (double)(clock() - c0) * 1000.0 / CLOCKS_PER_SEC / 60.0;
        printf("%d %-12s %.3f ms/frame (mac)\n", s, amb_name(s), ms);
    }
    /* thumbnails: all ten on one frame */
    box(0, 0, W, H, 0x101018u);
    for (int s = 0; s < AMB_SCENES; s++)
        ambient_scene_mini(s, 12 + (s % 5) * 92, 40 + (s / 5) * 110, 84, 84, 100000u);
    save(dir, "minis");
    return 0;
}
