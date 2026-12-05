/* The engine's paint entry for a Zeus program. A core-only program (zeuscore)
   links zeus_host.c without this file, so the platform seam has no engine calls. */
#include "zeus_host.h"

void zeus_paint(void *ctx, ZeusDraw draw) {
    zeus_paint_begin(ctx, draw);
    loam_zeus_engine_paint();
    zeus_paint_end();
}
