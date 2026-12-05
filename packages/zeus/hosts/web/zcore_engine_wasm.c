/* The engine's side of the web host ABI for a core-only program (zeuscore). The
   browser calls `zeus_paint` each animation frame, which lands in
   `engine_wasm_paint` (zcore.loam): layout and paint into the frame buffer the
   seam hands the loader. Input, accessibility, state snapshots, text input and
   fonts answer "nothing" until a core-only program needs them. A Zeus program
   links wasm.c with the engine instead. */
#include "zeus_host.h"

int32_t loam_zcore_engine_wasm_paint(void);
int32_t loam_zcore_engine_press(int32_t x, int32_t y);
int32_t loam_zcore_engine_move(int32_t x, int32_t y);
int32_t loam_zcore_engine_wheel(int32_t x, int32_t y, int32_t dy);
void loam_zcore_engine_release(void);

/* The shared buffers wasm.c reads through; empty, so each reads as no bytes. */
loam_vec loam_zeus_a11y_sync_buf = {0, 0, 0};
loam_vec loam_zeus_cursor_sync_buf = {0, 0, 0};
loam_vec loam_zeus_state_snap_buf = {0, 0, 0};
loam_vec loam_zeus_host_text_buf = {0, 0, 0};

void loam_zeus_engine_boot_begin(void) {}
void loam_zeus_engine_boot_end(void) {}
int32_t loam_zeus_engine_recover(void) { return 0; }
int32_t loam_zeus_engine_trap_seq(void) { return 0; }
int32_t loam_zeus_engine_wasm_paint(void) { return loam_zcore_engine_wasm_paint(); }
void loam_zeus_engine_set_reduced_motion(int32_t on) { (void)on; }
void loam_zeus_engine_fonts_changed(void) {}
int32_t loam_zeus_engine_a11y_sync(int32_t force) { (void)force; return 0; }
int32_t loam_zeus_engine_a11y_activate(int32_t id) { (void)id; return 0; }
void loam_zeus_engine_a11y_focus(int32_t id) { (void)id; }
int32_t loam_zeus_engine_focus_id(void) { return 0; }
int32_t loam_zeus_engine_cursor_sync(void) { return 0; }
int32_t loam_zeus_engine_focus_captures_text(void) { return 0; }
int32_t loam_zeus_engine_click(int32_t x, int32_t y) { return loam_zcore_engine_press(x, y); }
int32_t loam_zeus_engine_context_click(int32_t x, int32_t y) { (void)x; (void)y; return 0; }
int32_t loam_zeus_engine_grab(int32_t x, int32_t y) { (void)x; (void)y; return 0; }
int32_t loam_zeus_engine_key_ev(int32_t key, int32_t mods) { (void)key; (void)mods; return 0; }
int32_t loam_zeus_engine_key_up(int32_t key, int32_t mods) { (void)key; (void)mods; return 0; }
void loam_zeus_engine_marked_commit(int32_t n) { (void)n; }
void loam_zeus_engine_mouseup(void) { loam_zcore_engine_release(); }
void loam_zeus_engine_picked_commit(int32_t n, int32_t w, int32_t h) { (void)n; (void)w; (void)h; }
int32_t loam_zeus_engine_pointer_move(int32_t x, int32_t y, int32_t dx, int32_t dy) {
    (void)dx; (void)dy;
    return loam_zcore_engine_move(x, y);
}
int32_t loam_zeus_engine_scroll(int32_t x, int32_t y, int32_t dx, int32_t dy) {
    (void)x; (void)y; (void)dx; (void)dy;
    return 0;
}
void loam_zeus_engine_scroll_latch(int32_t x, int32_t y) { (void)x; (void)y; }
int32_t loam_zeus_engine_scroll_smooth(int32_t x, int32_t y, int32_t dx, int32_t dy) {
    (void)x; (void)y; (void)dx; (void)dy;
    return 0;
}
int32_t loam_zeus_engine_scroll_step(int32_t x, int32_t y, int32_t dx, int32_t dy) {
    (void)dx;
    return loam_zcore_engine_wheel(x, y, dy);
}
int32_t loam_zeus_engine_state_load(const loam_str *snapshot) { (void)snapshot; return 0; }
int32_t loam_zeus_engine_state_snapshot(void) { return 0; }
int32_t loam_zeus_engine_text_buf(void) { return 0; }
int32_t loam_zeus_engine_text_buf_cap(void) { return 0; }
void loam_zeus_engine_text_commit(int32_t n) { (void)n; }
