/* zeus_apple.h — what the macOS and iOS hosts share.
 *
 * Both platforms paint with CoreGraphics, measure and draw text through
 * NSString, decode images with ImageIO and play media with AVFoundation, so
 * that code lives once, in this directory:
 *
 *   apple_draw.m   the ZeusDraw table, text measure, fonts, the image cache
 *   apple_media.m  the AVFoundation player behind `plat_media_*`
 *
 * A platform file (desktop/mac.m, ios/ios.m) keeps only what differs: the
 * window or view, input, the display path and the file pickers. It provides
 * the two hooks below and calls `za_register` once at load time.
 *
 * Coordinates are layout points in a y-down context, as the engine draws.
 */
#ifndef ZEUS_APPLE_H
#define ZEUS_APPLE_H

#import <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
typedef UIFont ZAFont;
typedef UIColor ZAColor;
#else
#import <Cocoa/Cocoa.h>
typedef NSFont ZAFont;
typedef NSColor ZAColor;
#endif
#include "zeus_host.h"
#include <string.h>

/* A C string as the `loam_str` the engine's entry points borrow (NULL is "").
   The engine copies what it keeps, so `s` need only live for the call. */
static inline loam_str za_view(const char *s) {
    return (loam_str){ s ? s : "", s ? (int64_t)strlen(s) : 0, 0 };
}
#define za_str(s) ((const loam_str[]){ za_view(s) })

/* --- provided by the platform file -------------------------------------- */

/* The context the engine is painting into right now (the view's, an owned
   buffer's, or a snapshot's). */
CGContextRef za_cg(void);
/* Ask for another frame (an image finished loading, a seek landed). */
void za_redraw(void);

/* --- shared: apple_draw.m ------------------------------------------------ */

/* The platform's colour for 0xRRGGBB at `a` (0..1). macOS keeps calibrated
   RGB, as AppKit always drew it; iOS uses UIKit's default. */
ZAColor *za_color(int64_t rgb, CGFloat a);
ZAFont *za_font(int64_t px);
void za_set_family(const char *fam);
void za_measure(const char *s, int64_t px, int64_t *w, int64_t *h);
/* Every paint callback, ready for `zeus_paint` / `zeus_bind_draw`. */
ZeusDraw za_draw_table(void);
void za_image_size(const char *src, int64_t *w, int64_t *h);
int za_load_font(const char *family, const char *src);
/* Draw `img` (intrinsic `iw` x `ih`) inside `(x, y, w, h)` under `fit`,
   clipped with `radius`, at `alpha` 0..255. */
void za_draw_cgimage(CGImageRef img, int64_t x, int64_t y, int64_t w, int64_t h,
                     int64_t iw, int64_t ih, int64_t radius, int64_t alpha,
                     int64_t fit, int smooth);

/* --- shared: apple_media.m ----------------------------------------------- */

/* Fills the player half of a ZeusMedia table (open, cmd, get, text). The
   platform adds its pickers, voice tools and full screen, then binds it. */
void za_media_table(ZeusMedia *m);
/* 1 while any player wants frames (playing, buffering, seeking). */
int za_media_live(void);
void za_media_draw(int64_t x, int64_t y, int64_t w, int64_t h, int64_t slot, int64_t radius,
                   int64_t alpha, int64_t fit);

#endif
