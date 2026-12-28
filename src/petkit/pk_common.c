/* Drawing, text and other parts that are the same on every system. */
#include "pk.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "plutovg-stb-truetype.h"

static unsigned long long rng;
static unsigned rnd32(void) {
    if (!rng) rng = (unsigned long long)time(NULL) * 6364136223846793005ULL + 1442695040888963407ULL;
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return (unsigned)(rng >> 32);
}
double pk_uni(double a, double b) { return a + (b - a) * (rnd32() / 4294967296.0); }
int pk_rand(int n) { return n > 0 ? (int)(rnd32() % (unsigned)n) : 0; }
double pk_approach(double v, double t, double s) { return v < t ? fmin(v + s, t) : fmax(v - s, t); }
double pk_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
bool pk_in(Rect r, double x, double y) { return x >= r.x && y >= r.y && x <= r.x + r.w && y <= r.y + r.h; }

/* ------------------------------------------------------------------ assets */
const PkAsset *pk_asset(const char *name) {
    for (const PkAsset *a = pk_assets; a->name; a++) if (!strcmp(a->name, name)) return a;
    return NULL;
}
Img *pk_image(const char *name) {
    const PkAsset *a = pk_asset(name);
    return a ? plutovg_surface_load_from_image_data(a->data, (int)(a->end - a->data)) : NULL;
}
/* area averaging on premultiplied pixels */
Img *pk_image_resized(Img *src, int w, int h) {
    int sw = plutovg_surface_get_width(src), sh = plutovg_surface_get_height(src);
    int ss = plutovg_surface_get_stride(src);
    const unsigned char *sd = plutovg_surface_get_data(src);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    Img *out = plutovg_surface_create(w, h);
    unsigned char *dd = plutovg_surface_get_data(out);
    int ds = plutovg_surface_get_stride(out);
    double kx = (double)sw / w, ky = (double)sh / h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        double cx = (x + 0.5) * kx, cy = (y + 0.5) * ky, rx = fmax(kx, 1) / 2, ry = fmax(ky, 1) / 2;
        double x0 = cx - rx, x1 = cx + rx, y0 = cy - ry, y1 = cy + ry, sum[4] = {0}, tot = 0;
        for (int j = (int)floor(y0); j < y1; j++) for (int i = (int)floor(x0); i < x1; i++) {
            double wx = fmin(i + 1, x1) - fmax(i, x0), wy = fmin(j + 1, y1) - fmax(j, y0);
            if (wx <= 0 || wy <= 0) continue;
            tot += wx * wy;
            if (i < 0 || j < 0 || i >= sw || j >= sh) continue;
            const unsigned char *p = sd + j * ss + i * 4;
            for (int k = 0; k < 4; k++) sum[k] += p[k] * wx * wy;
        }
        for (int k = 0; k < 4; k++) dd[y * ds + x * 4 + k] = (unsigned char)(sum[k] / tot + 0.5);
    }
    return out;
}

/* ------------------------------------------------------------------ drawing */
void pk_color(Cv *c, unsigned v) {
    plutovg_canvas_set_rgba(c, ((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f, (v >> 24) / 255.f);
}
unsigned pk_mix(unsigned a, unsigned b, double t) {
    unsigned out = 0;
    for (int s = 0; s < 32; s += 8) {
        int x = (a >> s) & 255, y = (b >> s) & 255;
        out |= (unsigned)(x + (int)((y - x) * t)) << s;
    }
    return out;
}
static int stops(plutovg_gradient_stop_t *g, const PkStop *s, int n) {
    if (n > 8) n = 8;
    for (int i = 0; i < n; i++) {
        g[i].offset = (float)s[i].at;
        plutovg_color_init_argb32(&g[i].color, s[i].argb);
    }
    return n;
}
void pk_linear(Cv *c, double x1, double y1, double x2, double y2, const PkStop *s, int n) {
    plutovg_gradient_stop_t g[8];
    n = stops(g, s, n);
    plutovg_canvas_set_linear_gradient(c, (float)x1, (float)y1, (float)x2, (float)y2, PLUTOVG_SPREAD_METHOD_PAD, g, n, NULL);
}
void pk_radial(Cv *c, double cx, double cy, double r, const PkStop *s, int n) {
    plutovg_gradient_stop_t g[8];
    n = stops(g, s, n);
    plutovg_canvas_set_radial_gradient(c, (float)cx, (float)cy, (float)r, (float)cx, (float)cy, 0, PLUTOVG_SPREAD_METHOD_PAD, g, n, NULL);
}
/* plutovg only smooths scaled images when they tile, so draw a tiled copy with a clear border:
 * nothing from the opposite edge can then bleed in. */
void pk_draw_image(Cv *c, Img *im, double x, double y, double w, double h, bool flip, double opacity) {
    int iw = plutovg_surface_get_width(im), ih = plutovg_surface_get_height(im);
    int ss = plutovg_surface_get_stride(im);
    static unsigned char *buf;          /* kept between calls: this runs for every picture in every frame */
    static size_t room;
    int ps = (iw + 2) * 4;
    size_t need = (size_t)ps * (size_t)(ih + 2);
    if (need > room) { free(buf); buf = malloc(room = need); }
    memset(buf, 0, (size_t)ps);
    memset(buf + ps * (ih + 1), 0, (size_t)ps);
    for (int j = 1; j <= ih; j++) { memset(buf + j * ps, 0, 4); memset(buf + j * ps + ps - 4, 0, 4); }
    Img *pad = plutovg_surface_create_for_data(buf, iw + 2, ih + 2, ps);
    for (int j = 0; j < ih; j++)
        memcpy(plutovg_surface_get_data(pad) + (j + 1) * plutovg_surface_get_stride(pad) + 4,
               plutovg_surface_get_data(im) + j * ss, (size_t)iw * 4);
    plutovg_canvas_save(c);
    plutovg_canvas_translate(c, (float)(flip ? x + w : x), (float)y);
    plutovg_canvas_scale(c, (float)(flip ? -w / iw : w / iw), (float)(h / ih));
    plutovg_canvas_translate(c, -1, -1);
    plutovg_canvas_set_texture(c, pad, PLUTOVG_TEXTURE_TYPE_TILED, (float)opacity, NULL);
    plutovg_canvas_fill_rect(c, 0, 0, (float)(iw + 2), (float)(ih + 2));
    plutovg_canvas_restore(c);
    plutovg_surface_destroy(pad);
}

/* ------------------------------------------------------------------ text
 * The system's own fonts. Song titles can be in any language, so characters missing from the
 * first font are looked up in the next ones, each opened only when it is needed. */
typedef struct { const char *file[4]; int state; stbtt_fontinfo info; plutovg_font_face_t *face; } Font;
#if defined(_WIN32)
static Font regular[] = {{{"segoeui.ttf"}}, {{"msyh.ttc", "simsun.ttc"}}, {{"YuGothM.ttc", "msgothic.ttc"}},
                         {{"malgun.ttf"}}, {{"seguisym.ttf"}}, {{"Nirmala.ttc", "Nirmala.ttf"}}, {{"LeelawUI.ttf"}}, {{NULL}}};
static Font bolds[] = {{{"segoeuib.ttf"}}, {{"msyhbd.ttc"}}, {{NULL}}};
#elif defined(__APPLE__)
static Font regular[] = {{{"/System/Library/Fonts/Helvetica.ttc", "/System/Library/Fonts/HelveticaNeue.ttc"}},
                         {{"/System/Library/Fonts/Supplemental/Arial Unicode.ttf", "/Library/Fonts/Arial Unicode.ttf"}},
                         {{"/System/Library/Fonts/STHeiti Light.ttc", "/System/Library/Fonts/STHeiti Medium.ttc"}}, {{NULL}}};
static Font bolds[] = {{{"/System/Library/Fonts/Supplemental/Arial Bold.ttf"}}, {{NULL}}};
#else
static Font regular[] = {{{"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                           "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"}},
                         {{"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"}},
                         {{"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
                           "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc"}}, {{NULL}}};
static Font bolds[] = {{{"/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                         "/usr/share/fonts/google-noto/NotoSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"}}, {{NULL}}};
#endif
#ifdef __linux__
char *pk_font_file(bool bold);                /* asks fontconfig (pk_linux.c) */
#endif
static bool font_open(Font *f, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    rewind(fp);
    unsigned char *d = n > 0 ? malloc((size_t)n) : NULL;
    bool ok = d && fread(d, 1, (size_t)n, fp) == (size_t)n;
    fclose(fp);
    if (ok) ok = stbtt_InitFont(&f->info, d, stbtt_GetFontOffsetForIndex(d, 0)) != 0;
    if (ok) f->face = plutovg_font_face_load_from_data(d, (unsigned)n, 0, NULL, NULL);
    if (!ok || !f->face) { free(d); return false; }
    return true;
}
static bool font_ready(Font *f, bool bold) {
    if (f->state) return f->state == 1;
    f->state = 2;
    for (int i = 0; i < 4 && f->file[i]; i++) {
        char path[600];
#ifdef _WIN32
        const char *root = getenv("SystemRoot");
        snprintf(path, sizeof path, "%s\\Fonts\\%s", root ? root : "C:\\Windows", f->file[i]);
#else
        snprintf(path, sizeof path, "%s", f->file[i]);
#endif
        if (font_open(f, path)) { f->state = 1; return true; }
    }
#ifdef __linux__
    if (f == regular || f == bolds) {
        char *p = pk_font_file(bold);
        if (p && font_open(f, p)) f->state = 1;
        free(p);
    }
#endif
    (void)bold;
    return f->state == 1;
}
static Font *font_for(unsigned cp, bool bold) {
    Font *first = NULL;
    for (int pass = bold ? 0 : 1; pass < 2; pass++)
        for (Font *f = pass ? regular : bolds; f->file[0]; f++) {
            if (!font_ready(f, !pass)) continue;
            if (!first) first = f;
            if (stbtt_FindGlyphIndex(&f->info, (int)cp)) return f;
        }
    return (cp >= 0x1F000 || (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0x200D) ? NULL : first;   /* leave out emoji */
}
static double text_go(Cv *c, const char *s, int len, bool bold, double px, double x, double y) {
    plutovg_text_iterator_t it;
    plutovg_text_iterator_init(&it, s, len, PLUTOVG_TEXT_ENCODING_UTF8);
    double x0 = x;
    while (plutovg_text_iterator_has_next(&it)) {
        unsigned cp = plutovg_text_iterator_next(&it);
        Font *f = font_for(cp, bold);
        if (!f) continue;
        if (c) {
            plutovg_canvas_set_font(c, f->face, (float)px);
            x += plutovg_canvas_add_glyph(c, cp, (float)x, (float)y);
        } else {
            float adv = 0;
            plutovg_font_face_get_glyph_metrics(f->face, (float)px, cp, &adv, NULL, NULL);
            x += adv;
        }
    }
    if (c) plutovg_canvas_fill(c);
    return x - x0;
}
double pk_text_width(const char *s, bool bold, double px) { return text_go(NULL, s, -1, bold, px, 0, 0); }
void pk_text(Cv *c, const char *s, bool bold, double px, double x, double y) {
    plutovg_canvas_new_path(c);
    text_go(c, s, -1, bold, px, x, y);
}
static double middle_to_baseline(bool bold, double px) {
    Font *f = font_for('x', bold);
    float a = (float)px, d = 0;
    if (f) plutovg_font_face_get_metrics(f->face, (float)px, &a, &d, NULL, NULL);
    return (a - fabsf(d)) / 2;
}
void pk_text_box(Cv *c, const char *s, bool bold, double px, Rect r, int align) {
    double x = align == PK_CENTER ? r.x + (r.w - pk_text_width(s, bold, px)) / 2 : r.x;
    pk_text(c, s, bold, px, x, r.y + r.h / 2 + middle_to_baseline(bold, px));
}
void pk_text_wrap(Cv *c, const char *s, bool bold, double px, Rect r) {
    double y = r.y + px * 0.66, line = px * 1.34;
    while (*s) {
        int best = 0, i = 0;
        for (;; i++) {
            if (s[i] == ' ' || s[i] == '\n' || !s[i]) {
                if (best && text_go(NULL, s, i, bold, px, 0, 0) > r.w) break;
                best = i;
                if (s[i] != ' ') break;
            }
        }
        double w = text_go(NULL, s, best, bold, px, 0, 0);
        plutovg_canvas_new_path(c);
        text_go(c, s, best, bold, px, r.x + (r.w - w) / 2, y + middle_to_baseline(bold, px));
        y += line;
        s += best;
        if (*s) s++;
    }
}

/* ------------------------------------------------------------------ menus, pictures of a window */
PkMenu *pk_menu_new(void) { return calloc(1, sizeof(PkMenu)); }
static PkMenu *menu_put(PkMenu *m, const char *label, int id, int kind, bool on) {
    if (m->n >= 40) return NULL;
    snprintf(m->it[m->n].label, sizeof m->it[0].label, "%s", label);
    m->it[m->n].id = id; m->it[m->n].kind = kind; m->it[m->n].on = on;
    if (kind == PK_SUB) m->it[m->n].sub = pk_menu_new();
    return m->it[m->n++].sub;
}
void pk_menu_add(PkMenu *m, const char *l, int id) { menu_put(m, l, id, PK_ITEM, false); }
void pk_menu_check(PkMenu *m, const char *l, int id, bool on) { menu_put(m, l, id, PK_CHECK, on); }
void pk_menu_sep(PkMenu *m) { menu_put(m, "", 0, PK_SEP, false); }
PkMenu *pk_menu_sub(PkMenu *m, const char *l) { return menu_put(m, l, 0, PK_SUB, false); }
void pk_menu_free(PkMenu *m) {
    for (int i = 0; i < m->n; i++) if (m->it[i].sub) pk_menu_free(m->it[i].sub);
    free(m);
}
void pk_render_png(PkPaint paint, int w, int h, double scale, const char *file) {
    Img *s = plutovg_surface_create((int)ceil(w * scale), (int)ceil(h * scale));
    Cv *c = plutovg_canvas_create(s);
    plutovg_canvas_scale(c, (float)scale, (float)scale);
    paint(c);
    plutovg_canvas_destroy(c);
    plutovg_surface_write_to_png(s, file);
    plutovg_surface_destroy(s);
}
