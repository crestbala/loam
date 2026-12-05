/* The engine's side of the host ABI for a core-only GUI program (zeuscore). It
   maps each host call onto the zcore entries in `zeuscore/zcore.loam`. Frames,
   the snapshot and the paint are wired; input, accessibility, timers and media
   answer "nothing" until a core-only program needs them. A Zeus program links
   zeus_engine.c instead. */
#include "zeus_host.h"

/* zcore's entries, as the compiler names them (module `zcore`). */
int32_t loam_zcore_engine_mac_frame(int32_t vw, int32_t vh);
void loam_zcore_engine_paint(void);
int32_t loam_zcore_engine_window_w(void);
int32_t loam_zcore_engine_window_h(void);
int32_t loam_zcore_engine_press(int32_t x, int32_t y);
int32_t loam_zcore_engine_move(int32_t x, int32_t y);
int32_t loam_zcore_engine_wheel(int32_t x, int32_t y, int32_t dy);
int32_t loam_zcore_engine_a11y_count(void);
loam_str loam_zcore_engine_a11y_item(int32_t idx, int32_t *x, int32_t *y, int32_t *w, int32_t *h,
                                     int32_t *role_id);
void loam_zcore_engine_release(void);

void zeus_paint(void *ctx, ZeusDraw draw) {
    zeus_paint_begin(ctx, draw);
    loam_zcore_engine_paint();
    zeus_paint_end();
}

int32_t loam_zeus_engine_mac_frame(int32_t vw, int32_t vh, int32_t reduce_motion, int32_t media_live) {
    (void)reduce_motion;
    (void)media_live;
    return loam_zcore_engine_mac_frame(vw, vh);
}

void loam_zeus_engine_snapshot_prepare(int32_t *w, int32_t *h) {
    *w = loam_zcore_engine_window_w();
    *h = loam_zcore_engine_window_h();
}

void loam_zeus_engine_snapshot_paint(int32_t w, int32_t h) {
    (void)w;
    (void)h;
    loam_zcore_engine_paint();
}

int32_t loam_zeus_engine_next_ms(void) { return 0; }

int32_t loam_zeus_engine_a11y_count(void) { return loam_zcore_engine_a11y_count(); }

loam_str loam_zeus_engine_a11y_item(int32_t idx, int32_t *x, int32_t *y, int32_t *w, int32_t *h,
                                    int32_t *role_id) {
    return loam_zcore_engine_a11y_item(idx, x, y, w, h, role_id);
}

int32_t loam_zeus_engine_context_click(int32_t x, int32_t y) { (void)x; (void)y; return 0; }
int32_t loam_zeus_engine_cursor_id(void) { return 0; }
int32_t loam_zeus_engine_hover(int32_t x, int32_t y) { (void)x; (void)y; return 0; }
int32_t loam_zeus_engine_insert(const loam_str *text) { (void)text; return 0; }
int32_t loam_zeus_engine_key_ev(int32_t key, int32_t mods) { (void)key; (void)mods; return 0; }
int32_t loam_zeus_engine_mac_key_down(int32_t code, int32_t ch, int32_t raw_ch, int32_t mods) {
    (void)code; (void)ch; (void)raw_ch; (void)mods;
    return 0;
}
int32_t loam_zeus_engine_mac_key_up(int32_t code, int32_t raw_ch, int32_t mods) {
    (void)code; (void)raw_ch; (void)mods;
    return 0;
}
int32_t loam_zeus_engine_mac_mouse_down(int32_t x, int32_t y, int32_t ctrl) {
    (void)ctrl;
    return loam_zcore_engine_press(x, y);
}
int32_t loam_zeus_engine_marked(const loam_str *text) { (void)text; return 0; }
void loam_zeus_engine_media_picked(const loam_str *name, const loam_str *src) {
    (void)name; (void)src;
}
void loam_zeus_engine_mouseup(void) { loam_zcore_engine_release(); }
int32_t loam_zeus_engine_pointer_move(int32_t x, int32_t y, int32_t dx, int32_t dy) {
    (void)dx; (void)dy;
    return loam_zcore_engine_move(x, y);
}
int32_t loam_zeus_engine_wheel(int32_t x, int32_t y, int32_t dx256, int32_t dy256, int32_t precise,
                               int32_t shift, int32_t reset) {
    (void)dx256; (void)precise; (void)shift; (void)reset;
    return loam_zcore_engine_wheel(x, y, dy256 / 256);
}
