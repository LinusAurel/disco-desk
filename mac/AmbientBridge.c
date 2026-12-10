#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 480
#define H 272
static uint32_t *surface;
#include "../firmware/src/graphics.inc"
#include "../firmware/src/ambient.inc"

void deck_scene(int scene, unsigned tick, uint32_t *output) {
    surface = output;
    ambient_scene(scene, tick);
    for (int i = 0; i < W * H / 2; i++) {
        uint32_t tmp = output[i];
        output[i] = output[W * H - 1 - i];
        output[W * H - 1 - i] = tmp;
    }
}
