/* Professor Cat - a desktop Pomodoro cat that moves like a real one and plays music from any website.
 *
 * Two editions come from this file: Life (ships with a playlist) and, with -DSTUDY, Study
 * (no built-in music). A C version of the original Python program: same drawings, same physics.
 *   * Walking is driven by the distance travelled, so the paws stay planted.
 *   * All four legs are drawn from a small skeleton; the body is a painted sprite.
 *   * After two hours of work the cat asks for a rest and a cat bed appears. */
#include "pk.h"
#include "assets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef STUDY
#define APP "Study"
#define TITLE "Professor Cat Study"
#define DEFAULT_URL ""
#define IS_STUDY true
#else
#define APP "Life"
#define TITLE "Professor Cat"
#define DEFAULT_URL "https://www.youtube.com/watch?v=2z0-jwR4dQM&list=PLC4hV48v--Io"
#define IS_STUDY false
#endif

#define S(n) "cat_sprites_life/" n ".png"
#define ASSETS(X) \
    X(player_js, "player.js", "src/petkit/player.js") X(youtube, "youtube.html", "src/petkit/youtube.html") \
    X(w1, "walk_01", S("walk_01")) X(w2, "walk_02", S("walk_02")) X(w3, "walk_03", S("walk_03")) X(w4, "walk_04", S("walk_04")) \
    X(w5, "walk_05", S("walk_05")) X(w6, "walk_06", S("walk_06")) X(w7, "walk_07", S("walk_07")) X(w8, "walk_08", S("walk_08")) \
    X(s1, "stand_01", S("stand_01")) X(s2, "stand_02", S("stand_02")) X(s3, "stand_03", S("stand_03")) \
    X(s4, "stand_04", S("stand_04")) X(s5, "stand_05", S("stand_05")) X(s6, "stand_06", S("stand_06")) \
    X(i1, "sit_01", S("sit_01")) X(i2, "sit_02", S("sit_02")) \
    X(g1, "groom_01", S("groom_01")) X(g2, "groom_02", S("groom_02")) X(g3, "groom_03", S("groom_03")) X(g4, "groom_04", S("groom_04")) \
    X(z1, "sleep_01", S("sleep_01")) X(z2, "sleep_02", S("sleep_02")) X(z3, "sleep_03", S("sleep_03")) X(z4, "sleep_04", S("sleep_04")) \
    X(l1, "lie_01", S("lie_01"))
ASSETS(ASSET_DATA)
const PkAsset pk_assets[] = {ASSETS(ASSET_ROW) {0, 0, 0}};

/* ------------------------------------------------------------------ sprites and rig */
enum { WALK, STAND, SIT, GROOM, SLEEP, LIE, KINDS };
static const char *const kind_name[KINDS] = {"walk", "stand", "sit", "groom", "sleep", "lie"};
static Img *frames[KINDS][8];
static int nframes[KINDS];
static Img *grain;
/* from cat_sprites_life/walk_rig.json (made by prepare_life_sprites.py) */
static const double rig_ground = 165;
static const Pt hips[8] = {{67, 118}, {68, 120}, {68, 120}, {72, 119}, {68, 118}, {68, 119}, {69, 123}, {68, 122}};
static const Pt shoulders[8] = {{156, 125}, {155, 124}, {156, 122}, {154, 123}, {155, 126}, {155, 124}, {156, 127}, {158, 127}};
static const unsigned BODY = RGB(185, 153, 125), CHEST = RGB(197, 171, 149), THIGH_C = RGB(116, 101, 92);
static const unsigned IDLE_TOP = RGB(117, 103, 95), IDLE_MID = RGB(117, 103, 92), IDLE_BOT = RGB(117, 106, 100), IDLE_DARK = RGB(88, 77, 72);

#define W 240
#define H 294
#define GROUND_Y 182.0          /* where the paws touch the floor inside the window */
#define SPRITE_SCALE 0.70
#define WALK_SPEED 46.0
#define RUN_SPEED 150.0
#define STRIDE_PX 62.0
#define GRAVITY 2200.0
#define MANUAL_BREAK 15
#define REST_AFTER (2 * 60 * 60)
#define REMINDER_SECONDS 30
#define SNOOZE (15 * 60)
#define BED_SINK 12.0
#define BED_WIDE 204.0
#define POSE_FADE 0.28
#define STAND_TALL (-5.0)

typedef enum { ST_WALK, ST_TURN, ST_STAND, ST_SIT, ST_GROOM, ST_LIE, ST_SLEEP, ST_STRETCH, ST_FALL } State;
static struct {
    State state;
    double t, len, x, y, vx, vy, min_x, max_x, floor_y, target_x, cruise, phase, pose_clock, squash, time;
    bool left, gallop, turn_then_walk, wander, dragging, on_bed;
    int pose;
    double drag_dx, drag_dy, swing, swing_v, last_drag_x, hist[6][3];
    int nhist;
    int work_min, break_min, remaining, work_seconds, next_reminder;
    bool work, running, controls;
    double second, reminder_left;
    int hover;
} cat;
static struct { double x, y, glow, t; bool invite; } bed;
static struct { char text[200]; double progress, tail_x; } bubble;
static PkWin *win, *bed_win, *bubble_win;
static struct { int kind; Img *im; double w, h; bool flip, set; } last_draw, fade;
static double fade_t;

static void load_sprites(void) {
    for (int k = 0; k < KINDS; k++)
        for (int i = 0; i < 8; i++) {
            char n[32];
            snprintf(n, sizeof n, "%s_%02d", kind_name[k], i + 1);
            Img *im = pk_image(n);
            if (!im) break;
            frames[k][nframes[k]++] = im;
        }
    /* a small noise tile gives the drawn legs the grainy watercolour feel of the sprites */
    grain = plutovg_surface_create(48, 48);
    unsigned char *d = plutovg_surface_get_data(grain);
    for (int i = 0; i < 48 * 48; i++) {
        double v = pk_uni(0, 1);
        int a = 0, r = 0, g = 0, b = 0;
        if (v < 0.35) { a = (int)(16 * pk_uni(0, 1)); r = 40; g = 30; b = 25; }
        else if (v > 0.8) { a = (int)(14 * pk_uni(0, 1)); r = 255; g = 240; b = 225; }
        ((unsigned *)(void *)d)[i] = RGBA(r * a / 255, g * a / 255, b * a / 255, a);
    }
}

/* ------------------------------------------------------------------ legs
 * Phase offsets follow a cat's walk (left hind, left fore, right hind, right fore, a quarter
 * cycle apart) or a rotary gallop; a leg with offset o touches down at phase 1 - o. */
enum { LH, LF, RH, RF };
typedef struct { double off[4], duty, lift_h, lift_f, curl; } Gait;
static const Gait walk_gait = {{0.00, 0.75, 0.50, 0.25}, 0.66, 6, 7, 40};
static const Gait gallop_gait = {{0.00, 0.50, 0.09, 0.60}, 0.34, 12, 13, 60};
#define THIGH 17.0
#define SHIN 18.0
#define META 11.0
#define UPPER_ARM 12.0
#define FOREARM 18.0
#define PASTERN 5.0

static double stride_now(void) {
    return cat.gallop ? fmax(STRIDE_PX, fmin(165, 50 + fabs(cat.vx) * 0.78)) : STRIDE_PX;
}
static bool airborne(void) { return cat.dragging || cat.state == ST_FALL; }

/* Two-bone reach: the middle joint goes in front (a knee) or behind (an elbow). */
static void two_bone(Pt root, Pt target, double l1, double l2, bool forward, Pt *joint, Pt *end) {
    double dx = target.x - root.x, dy = target.y - root.y;
    double d = fmax(1e-3, fmin(hypot(dx, dy), l1 + l2 - 0.3)), base = atan2(dy, dx);
    double a = acos(pk_clamp((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1));
    Pt p = {root.x + l1 * cos(base + a), root.y + l1 * sin(base + a)}, q = {root.x + l1 * cos(base - a), root.y + l1 * sin(base - a)};
    *joint = (p.x > q.x) == forward ? p : q;
    double g = atan2(target.y - joint->y, target.x - joint->x);
    *end = (Pt){joint->x + l2 * cos(g), joint->y + l2 * sin(g)};
}
static void leg_pose(bool hind, Pt pivot, double phase, double ground, Pt j[4]) {
    const Gait *g = cat.gallop ? &gallop_gait : &walk_gait;
    double total = hind ? THIGH + SHIN + META : UPPER_ARM + FOREARM + PASTERN, flex;
    Pt paw;
    if (airborne()) {               /* the legs hang loosely and paddle a little */
        double paddle = sin((phase + (hind ? 0.3 : 0)) * TAU);
        paw = (Pt){pivot.x + 3 * paddle + (hind ? -4 : 2), pivot.y + total * 0.9};
        flex = hind ? 10 : 20;
    } else {
        double reach = g->duty * stride_now() / 2, base = hind ? pivot.x - 8 : pivot.x;
        if (phase < g->duty) {      /* planted: slides back exactly as fast as the body moves on */
            double t = phase / g->duty;
            paw = (Pt){base + reach * (1 - 2 * t), ground};
            flex = hind ? -24 + 30 * t : -4 + 18 * t;
        } else {
            double t = (phase - g->duty) / (1 - g->duty), up = sin(M_PI * t);
            paw = (Pt){base - reach + reach * (1 - cos(M_PI * t)), ground - (hind ? g->lift_h : g->lift_f) * up};
            flex = hind ? 6 - 30 * t + 38 * up : 14 - 24 * t + g->curl * pow(fmax(0, up), 1.4);
        }
    }
    double f = flex * M_PI / 180, tip = hind ? META : PASTERN;
    Pt aim = {paw.x + tip * sin(f), paw.y - tip * cos(f)};
    j[0] = pivot;
    two_bone(pivot, aim, hind ? THIGH : UPPER_ARM, hind ? SHIN : FOREARM, hind, &j[1], &j[2]);
    j[3] = (Pt){j[2].x - tip * sin(f), j[2].y + tip * cos(f)};
}

#define MV(x, y) plutovg_path_move_to(p, (float)(x), (float)(y))
#define LN(...) LN_(__VA_ARGS__)     /* the extra step lets AT() below stand for two numbers */
#define LN_(x, y) plutovg_path_line_to(p, (float)(x), (float)(y))
#define QD(...) QD_(__VA_ARGS__)
#define QD_(a, b, c, d) plutovg_path_quad_to(p, (float)(a), (float)(b), (float)(c), (float)(d))
#define CB(a, b, c, d, e, f) plutovg_path_cubic_to(p, (float)(a), (float)(b), (float)(c), (float)(d), (float)(e), (float)(f))

static double width_at(const double (*key)[2], int n, double t) {
    for (int i = 0; i + 1 < n; i++)
        if (t <= key[i + 1][0]) {
            double e = (1 - cos(M_PI * (t - key[i][0]) / (key[i + 1][0] - key[i][0]))) / 2;
            return key[i][1] + (key[i + 1][1] - key[i][1]) * e;
        }
    return key[n - 1][1];
}
/* Fore leg: a furry upper arm growing out of the chest, tapering to the wrist, then one thin
 * pointed toe lying flat. */
static plutovg_path_t *fore_path(const Pt *j, double k) {
    static const double back[5][2] = {{-0.3, 10}, {0.2, 11}, {0.5, 11.5}, {0.76, 6.4}, {1, 4.2}};
    static const double front[5][2] = {{-0.3, 9.5}, {0.3, 9.5}, {0.56, 7.6}, {0.82, 5}, {1, 4.2}};
    static const double tuft[27] = {[16] = 1.0, [17] = 2.4, [18] = 0.6, [19] = 0.8, [20] = 2.0, [21] = 0.4, [22] = 1.0};
    Pt s = j[0], w = j[2], e = j[3];
    double dx = w.x - s.x, dy = w.y - s.y, L = fmax(1e-3, hypot(dx, dy)), ux = dx / L, uy = dy / L, nx = -uy, ny = ux;
    plutovg_path_t *p = plutovg_path_create();
    for (int i = 0; i < 27; i++) {
        double t = -0.3 + 1.3 * i / 26, wd = (width_at(back, 5, t) + tuft[i]) * k, drop = 0.9 * tuft[i] * k;
        double x = s.x + dx * t + nx * wd + ux * drop, y = s.y + dy * t + ny * wd + uy * drop;
        if (i) LN(x, y); else MV(x, y);
    }
    double lx = e.x - w.x, ly = e.y - w.y, l = fmax(1e-3, hypot(lx, ly));
    double vx = lx / l, vy = ly / l, bx = -vy, by = vx, hw = 4.2 * k;       /* v: down the leg, b: to its back */
#define AT(b, d) e.x + bx * (b) + vx * (d), e.y + by * (b) + vy * (d)
    LN(w.x + bx * hw, w.y + by * hw);
    QD(AT(2.8 * k, -3), AT(2.2 * k, 2.6));
    LN(AT(-8.5 * k, 2.6));
    QD(AT(-3 * k, 1), AT(-2.4 * k, -2.5));
    LN(w.x - bx * hw, w.y - by * hw);
    for (int i = 26; i >= 0; i--) {
        double t = -0.3 + 1.3 * i / 26, wd = width_at(front, 5, t) * k;
        LN(s.x + dx * t - nx * wd, s.y + dy * t - ny * wd);
    }
    plutovg_path_close(p);
    return p;
}
/* Hind leg: the knee and shin are hidden in the furry thigh, whose long fur hangs past the heel;
 * below the hock only the slim foot and the pointed toe show. */
static plutovg_path_t *haunch_path(const Pt *j, double k) {
    Pt h = j[0], n = j[1], o = j[2], e = j[3];
    double r = 15 * k;
    Pt a = {h.x - r, h.y - 8}, b = {h.x + r * 0.8, h.y - 8}, kf = {n.x + 5 * k, n.y + 2}, hf = {o.x + 4 * k, o.y - 1};
    double mx = e.x - o.x, my = e.y - o.y, l = fmax(1e-3, hypot(mx, my)), vx = mx / l, vy = my / l, bx = -vy, by = vx;
    plutovg_path_t *p = plutovg_path_create();
    MV(a.x, a.y);
    CB(a.x + 6, h.y - 15, b.x - 6, h.y - 15, b.x, b.y);
    CB(b.x + 4 * k, b.y + 10, kf.x + 2, kf.y - 6, kf.x, kf.y);
    CB(kf.x, kf.y + 7, hf.x + 2.5, hf.y - 7, hf.x, hf.y);
    LN(AT(-2.6 * k, -2.5));
    QD(AT(-3.2 * k, 1), AT(-8.5 * k, 2.6));
    LN(AT(2.2 * k, 2.6));
    QD(AT(2.8 * k, -1), AT(2.8 * k, -3));
#undef AT
    Pt m = {o.x + vx * 6 - 4.2 * k, o.y + vy * 6}, d = {o.x - 7.5 * k, fmin(o.y + 3.5, e.y - 9)};
    LN(m.x, m.y);
    QD(m.x - 3 * k, m.y + 0.5, d.x, d.y);
    CB(d.x - 3.5 * k, d.y - 15, a.x - 4 * k, a.y + 22, a.x, a.y);
    plutovg_path_close(p);
    return p;
}

static void draw_leg(Cv *dst, const Pt *j, bool hind, bool far, double ground, int iw, int ih, Img *mask) {
    double k = far ? 0.92 : 1, py = j[0].y, y0 = py - 14, span = fmax(1, ground - y0);
    unsigned body = hind ? BODY : CHEST, top = IDLE_TOP, mid = IDLE_MID, bot = IDLE_BOT;
    if (far) { top = pk_mix(IDLE_DARK, top, 0.25); mid = IDLE_DARK; bot = pk_mix(IDLE_DARK, bot, 0.15); }
#define P(y) pk_clamp(((y) - y0) / span, 0, 1)
    PkStop g[6];
    int n = 0;
    if (hind) {
        unsigned coat = far ? pk_mix(body, RGB(0, 0, 0), 0.30) : pk_mix(body, THIGH_C, 0.12);
        g[n++] = (PkStop){0, coat};
        g[n++] = (PkStop){P(py + 14), coat};
        g[n++] = (PkStop){P(py + 27), pk_mix(top, coat, 0.10)};
        g[n++] = (PkStop){fmax(P(j[2].y), P(py + 27)), mid};
    } else {
        g[n++] = (PkStop){0, far ? top : body};
        g[n++] = (PkStop){P(py + (far ? 6 : 10)), far ? top : body};
        if (!far) g[n++] = (PkStop){fmin(0.7, P(py + 21)), pk_mix(top, body, 0.12)};
        g[n++] = (PkStop){0.70, mid};
    }
#undef P
    g[n++] = (PkStop){1, bot};
    Img *layer = plutovg_surface_create(iw, ih);
    Cv *c = plutovg_canvas_create(layer);
    plutovg_path_t *p = hind ? haunch_path(j, k) : fore_path(j, k);
    pk_linear(c, 0, y0, 0, ground, g, n);
    if (!hind && !far) {            /* soft fur fringe */
        plutovg_canvas_set_opacity(c, 0.35f);
        plutovg_canvas_set_line_width(c, 2.6f);
        plutovg_canvas_set_line_join(c, PLUTOVG_LINE_JOIN_ROUND);
        plutovg_canvas_stroke_path(c, p);
        plutovg_canvas_set_opacity(c, 1);
    }
    plutovg_canvas_fill_path(c, p);
    double rim = py + (hind ? 10 : 6);
    pk_linear(c, 0, rim, 0, rim + 14, (PkStop[]){{0, RGBA(45, 35, 30, 0)}, {1, RGBA(45, 35, 30, far ? 80 : 140)}}, 2);
    plutovg_canvas_set_line_width(c, hind ? 1.5f : 1.3f);
    plutovg_canvas_set_line_join(c, PLUTOVG_LINE_JOIN_BEVEL);
    plutovg_canvas_stroke_path(c, p);
    /* the rest only touches the leg's own part of the picture */
    plutovg_rect_t box;
    plutovg_path_extents(p, &box, false);
    float bx = fmaxf(0, floorf(box.x) - 4), by = fmaxf(0, floorf(box.y) - 4);
    float bw = fminf((float)iw, ceilf(box.x + box.w) + 4) - bx, bh = fminf((float)ih, ceilf(box.y + box.h) + 4) - by;
    plutovg_path_destroy(p);
    plutovg_canvas_set_operator(c, PLUTOVG_OPERATOR_SRC_ATOP);
    plutovg_canvas_set_texture(c, grain, PLUTOVG_TEXTURE_TYPE_TILED, 1, NULL);
    plutovg_canvas_fill_rect(c, bx, by, bw, bh);
    if (mask) {
        /* near legs fade out just inside the body's real outline, so they never look detached */
        static const float shift[3] = {3, 6, 9}, op[3] = {0.35f, 0.6f, 1};
        plutovg_canvas_set_operator(c, PLUTOVG_OPERATOR_DST_OUT);
        for (int i = 0; i < 3; i++) {
            plutovg_matrix_t m;
            plutovg_matrix_init_translate(&m, 0, -shift[i]);
            plutovg_canvas_set_texture(c, mask, PLUTOVG_TEXTURE_TYPE_PLAIN, op[i], &m);
            plutovg_canvas_fill_rect(c, bx, by, bw, fminf(bh, (float)ih - shift[i] - by));
        }
    }
    plutovg_canvas_destroy(c);
    plutovg_canvas_set_texture(dst, layer, PLUTOVG_TEXTURE_TYPE_PLAIN, 1, NULL);
    plutovg_canvas_fill_rect(dst, bx, by, bw, bh);
    plutovg_surface_destroy(layer);
}

/* A walking picture: far legs, then the body, then the near legs. */
static Img *compose_walk(int idx) {
    Img *body = frames[WALK][idx];
    int extra = 8, iw = plutovg_surface_get_width(body), ih = plutovg_surface_get_height(body) + extra;
    double ground = rig_ground - 1 + extra, bob = 0, pitch = 0, stretch = 1, ph = cat.phase;
    if (cat.state == ST_WALK && !cat.dragging) {
        double k = fmin(1, fabs(cat.vx) / fmax(1, cat.cruise));
        if (cat.gallop) {
            bob = (2 + 4 * (0.5 + 0.5 * cos(TAU * (ph - 0.45)))) * k;
            pitch = -5 * sin(TAU * (ph - 0.20)) * k;
            stretch = 1 + 0.05 * cos(TAU * (ph - 0.45)) * k;
        } else bob = 0.8 * (0.5 + 0.5 * cos(TAU * 2 * ph)) * k;
    }
    Pt hip = hips[idx], sho = shoulders[idx], mid = {(hip.x + sho.x) / 2, (hip.y + sho.y) / 2};
    plutovg_matrix_t m;
    plutovg_matrix_init_identity(&m);
    plutovg_matrix_translate(&m, (float)mid.x, (float)(mid.y + extra - STAND_TALL - bob));
    plutovg_matrix_rotate(&m, (float)(pitch * M_PI / 180));
    plutovg_matrix_scale(&m, (float)stretch, 1);
    plutovg_matrix_translate(&m, (float)-mid.x, (float)-mid.y);

    const Gait *g = cat.gallop ? &gallop_gait : &walk_gait;
    Pt pose[4][4];
    for (int l = 0; l < 4; l++) {
        bool hind = l == LH || l == RH, far = l == LH || l == LF;
        Pt b = hind ? hip : sho;
        if (far) { b.x += 6; b.y -= 3; }
        float x, y;
        plutovg_matrix_map(&m, (float)b.x, (float)b.y, &x, &y);
        leg_pose(hind, (Pt){x, y}, fmod(ph + g->off[l], 1), ground, pose[l]);
    }
    Img *bi = plutovg_surface_create(iw, ih);
    Cv *c = plutovg_canvas_create(bi);
    plutovg_canvas_set_matrix(c, &m);
    pk_draw_image(c, body, 0, 0, iw, ih - extra, false, 1);
    plutovg_canvas_destroy(c);
    Img *out = plutovg_surface_create(iw, ih);
    c = plutovg_canvas_create(out);
    draw_leg(c, pose[LH], true, true, ground, iw, ih, NULL);
    draw_leg(c, pose[LF], false, true, ground, iw, ih, NULL);
    plutovg_canvas_set_texture(c, bi, PLUTOVG_TEXTURE_TYPE_PLAIN, 1, NULL);
    plutovg_canvas_fill_rect(c, 0, 0, (float)iw, (float)ih);
    draw_leg(c, pose[RH], true, false, ground, iw, ih, bi);
    draw_leg(c, pose[RF], false, false, ground, iw, ih, bi);
    plutovg_canvas_destroy(c);
    plutovg_surface_destroy(bi);
    return out;
}

/* ------------------------------------------------------------------ the bed and the speech bubble */
static void half_ellipse(plutovg_path_t *p, double cx, double cy, double rx, double ry, bool lower) {
    double k = 0.5522847498, s = lower ? 1 : -1, a = lower ? 1 : -1;       /* upper: left to right; lower: right to left */
    CB(cx + a * rx, cy + s * ry * k, cx + a * rx * k, cy + s * ry, cx, cy + s * ry);
    CB(cx - a * rx * k, cy + s * ry, cx - a * rx, cy + s * ry * k, cx - a * rx, cy);
}
static void soft_disc(Cv *c, double cx, double cy, double r, double flat, unsigned rgb, int alpha) {
    plutovg_canvas_save(c);
    plutovg_canvas_translate(c, (float)cx, (float)cy);
    plutovg_canvas_scale(c, 1, (float)flat);
    pk_radial(c, 0, 0, r, (PkStop[]){{0, (rgb & 0xffffff) | ((unsigned)alpha << 24)}, {1, rgb & 0xffffff}}, 2);
    plutovg_canvas_circle(c, 0, 0, (float)r);
    plutovg_canvas_fill(c);
    plutovg_canvas_restore(c);
}
static void ell(Cv *c, double x, double y, double rx, double ry) { plutovg_canvas_ellipse(c, (float)x, (float)y, (float)rx, (float)ry); }
static void seam(Cv *c, double cx, double cy, double rx, double ry, bool lower) {
    plutovg_path_t *p = plutovg_path_create();
    MV(lower ? cx + rx : cx - rx, cy);
    half_ellipse(p, cx, cy, rx, ry, lower);
    const float dash[2] = {4.4f, 2.2f};
    pk_color(c, RGBA(255, 236, 214, 120));
    plutovg_canvas_set_line_width(c, 1.1f);
    plutovg_canvas_set_dash(c, 0, dash, 2);
    plutovg_canvas_stroke_path(c, p);
    plutovg_canvas_set_dash(c, 0, NULL, 0);
    plutovg_path_destroy(p);
}
/* A plush round bed seen slightly from above. The front half is drawn over the cat. */
static void draw_bed(Cv *c, double cx, double ground, bool front, double glow) {
    double rx = BED_WIDE / 2, ry = 24, ty = ground - 24, by = ground - 6;
    plutovg_path_t *p = plutovg_path_create();
    MV(cx - rx, ty);
    half_ellipse(p, cx, ty, rx, ry, false);
    LN(cx + rx, by);
    half_ellipse(p, cx, by, rx, ry, true);
    plutovg_path_close(p);
    PkStop wall[] = {{0, RGB(143, 85, 59)}, {1, RGB(95, 53, 36)}};
    PkStop rim[] = {{0, RGB(226, 165, 125)}, {0.7, RGB(191, 125, 88)}, {1, RGB(157, 95, 66)}};
    plutovg_canvas_save(c);
    if (front) {
        plutovg_path_t *q = plutovg_path_clone(p);
        plutovg_path_add_ellipse(q, (float)cx, (float)(ty - 1), (float)(rx - 28), (float)(ry - 10));
        plutovg_canvas_set_fill_rule(c, PLUTOVG_FILL_RULE_EVEN_ODD);
        plutovg_canvas_clip_path(c, q);
        plutovg_canvas_set_fill_rule(c, PLUTOVG_FILL_RULE_NON_ZERO);
        plutovg_canvas_clip_rect(c, (float)(cx - rx - 4), (float)(ty - 1), (float)(2 * rx + 8), (float)(ry * 3));
        plutovg_path_destroy(q);
    } else {
        if (glow > 0) {
            pk_radial(c, cx, ty + 4, rx + 30, (PkStop[]){{0.55, RGBA(255, 214, 120, (int)(130 * glow))}, {1, RGBA(255, 214, 120, 0)}}, 2);
            ell(c, cx, ty + 4, rx + 30, ry + 34);
            plutovg_canvas_fill(c);
        }
        soft_disc(c, cx, ground + 4, rx + 10, 0.2, 0, 80);
    }
    plutovg_canvas_set_line_width(c, 1.2f);
    pk_linear(c, 0, ty, 0, by + ry, wall, 2);
    plutovg_canvas_fill_path(c, p);
    pk_color(c, RGB(90, 51, 34));
    plutovg_canvas_stroke_path(c, p);
    plutovg_path_destroy(p);
    pk_radial(c, cx, ty - ry * 0.6, rx * 1.1, rim, 3);
    ell(c, cx, ty, rx, ry);
    plutovg_canvas_fill_preserve(c);
    pk_color(c, RGB(90, 51, 34));
    plutovg_canvas_stroke(c);
    if (!front) {
        pk_color(c, RGB(122, 69, 47));
        ell(c, cx, ty - 1, rx - 28, ry - 10);
        plutovg_canvas_fill_preserve(c);
        plutovg_canvas_save(c);
        plutovg_canvas_clip(c);
        pk_radial(c, cx, ty + 6, rx - 30, (PkStop[]){{0, RGB(251, 241, 228)}, {0.75, RGB(234, 216, 193)}, {1, RGB(203, 176, 147)}}, 3);
        ell(c, cx, ty + 5, rx - 30, ry - 11);
        plutovg_canvas_fill(c);
        plutovg_canvas_restore(c);
    } else {
        plutovg_canvas_restore(c);      /* the seam isn't cut by the hole */
        plutovg_canvas_save(c);
    }
    seam(c, cx, ty, rx - 13, ry - 6, front);
    plutovg_canvas_restore(c);
}

#define BED_W 260
#define BED_H 120
#define BED_GROUND 80
static void bed_paint(Cv *c) {
    draw_bed(c, BED_W / 2.0, BED_GROUND, false, bed.glow);
    if (bed.invite) {
        pk_color(c, RGBA(90, 60, 40, (int)(150 + 80 * bed.glow)));
        pk_text_box(c, "drop the cat here", true, 10.67, (Rect){0, BED_H - 19, BED_W, 18}, PK_CENTER);
    }
}
#define BUB_W 250
#define BUB_H 104
static void bubble_paint(Cv *c) {
    double x = 4, y = 4, w = BUB_W - 8, h = BUB_H - 22, r = 14, b = y + h, tx = pk_clamp(bubble.tail_x, x + 24, x + w - 24), k = r * 0.4477;
    plutovg_path_t *p = plutovg_path_create();
    MV(x + r, y); LN(x + w - r, y); CB(x + w - k, y, x + w, y + k, x + w, y + r);
    LN(x + w, b - r); CB(x + w, b - k, x + w - k, b, x + w - r, b);
    LN(tx + 11, b); LN(tx + 3, BUB_H - 3); LN(tx - 10, b); LN(x + r, b);
    CB(x + k, b, x, b - k, x, b - r); LN(x, y + r); CB(x, y + k, x + k, y, x + r, y);
    plutovg_path_close(p);
    pk_color(c, RGB(255, 250, 242));
    plutovg_canvas_fill_path(c, p);
    pk_color(c, RGB(107, 74, 54));
    plutovg_canvas_set_line_width(c, 1.6f);
    plutovg_canvas_stroke_path(c, p);
    plutovg_path_destroy(p);
    pk_color(c, RGB(64, 53, 47));
    pk_text_wrap(c, bubble.text, false, 12, (Rect){x + 12, y + 8, w - 24, h - 22});
    pk_color(c, RGBA(107, 74, 54, 40));
    plutovg_canvas_round_rect(c, (float)(x + 16), (float)(b - 10), (float)(w - 32), 4, 2, 2);
    plutovg_canvas_fill(c);
    pk_color(c, RGB(201, 143, 107));
    plutovg_canvas_round_rect(c, (float)(x + 16), (float)(b - 10), (float)((w - 32) * bubble.progress), 4, 2, 2);
    plutovg_canvas_fill(c);
}

/* ------------------------------------------------------------------ behaviour */
static void enter(State s, double len) {
    cat.state = s;
    cat.t = cat.pose_clock = 0;
    cat.len = len;
    cat.pose = s == ST_STAND ? pk_rand(nframes[STAND]) : 0;
}
static Pt cursor_from_paws(void) {
    Pt c = pk_cursor();
    return (Pt){c.x - (cat.x + W / 2.0), c.y - (cat.y + GROUND_Y)};
}
static void start_walk(double target, double speed) {
    target = pk_clamp(target, cat.min_x, cat.max_x);
    if (fabs(target - cat.x) < 25) { enter(ST_STAND, pk_uni(1.5, 3)); return; }
    cat.target_x = target;
    cat.cruise = speed > 0 ? speed : WALK_SPEED * pk_uni(0.75, 1.25);
    cat.gallop = cat.cruise > 80;
    if (cat.state != ST_WALK) cat.phase = 0;
    if ((target < cat.x) != cat.left) {     /* real cats stop and hesitate before turning around */
        cat.turn_then_walk = true;
        enter(ST_TURN, pk_uni(0.25, 0.55));
    } else enter(ST_WALK, 0);
}
static void choose_next(void) {
    if (!cat.work) { enter(ST_LIE, 1.2); return; }
    if (!cat.wander) { enter(ST_SIT, pk_uni(4, 8)); return; }
    Pt d = cursor_from_paws();
    bool near = fabs(d.x) < 420 && d.y > -260 && d.y < 80;
    double r = pk_uni(0, near ? 12.6 : 9.6);
    if (r < 4) {                            /* mostly short strolls, sometimes a long walk */
        double dist = pk_rand(4) ? pk_uni(80, 260) : pk_uni(300, 700), dir = pk_rand(2) ? 1 : -1;
        if (cat.x + dir * dist < cat.min_x || cat.x + dir * dist > cat.max_x) dir = -dir;
        start_walk(cat.x + dir * dist, 0);
    } else if (r < 6) enter(ST_STAND, pk_uni(2, 5));
    else if (r < 8) enter(ST_SIT, pk_uni(5, 12));
    else if (r < 9) enter(ST_GROOM, pk_uni(3, 6));
    else if (r < 9.6) {                     /* zoomies */
        double dist = pk_uni(400, 900);
        double dir = cat.x - dist > cat.min_x && (pk_rand(2) || cat.x + dist > cat.max_x) ? -1 : 1;
        start_walk(cat.x + dir * dist, RUN_SPEED * pk_uni(0.9, 1.1));
    } else start_walk(cat.x + d.x - (d.x > 0 ? 70 : -70), WALK_SPEED * 1.1);
}
static void update_walk(double dt) {
    double dist = cat.target_x - cat.x, dir = dist < 0 ? -1 : 1, speed = fabs(cat.vx);
    double accel = cat.gallop ? 240 : 70, decel = cat.gallop ? 200 : 90;
    if (fabs(dist) <= speed * speed / (2 * decel) + 1) speed = pk_approach(speed, 0, decel * dt);
    else speed = pk_approach(speed, cat.cruise, accel * dt);
    double surge = cat.gallop ? 0.10 * cos(TAU * (cat.phase - 0.5)) : 0.06 * sin(cat.phase * TAU * 2);
    double move = dir * speed * (1 + surge) * dt;
    cat.vx = dir * speed;
    if (fabs(move) >= fabs(dist) || (speed < 2 && fabs(dist) < 4)) {
        cat.x = cat.target_x;
        cat.vx = 0;
        if (pk_uni(0, 1) < 0.15) enter(ST_SIT, pk_uni(4, 9)); else enter(ST_STAND, pk_uni(1.5, 4.5));
        return;
    }
    cat.x += move;
    cat.phase = fmod(cat.phase + fabs(move) / (stride_now() * SPRITE_SCALE), 1);
}
static void update_look(void) {
    static const int by[4] = {1, 1, 2, -1};
    if (cat.pose_clock > pk_uni(0.9, 2.2)) {
        cat.pose_clock = 0;
        cat.pose = (cat.pose + by[pk_rand(4)] + nframes[STAND]) % nframes[STAND];
    }
    Pt d = cursor_from_paws();
    if (fabs(d.x) < 260 && d.y > -220 && d.y < 60 && (d.x < 0) != cat.left && cat.t > 0.6 && pk_uni(0, 1) < 0.03) {
        cat.turn_then_walk = false;
        enter(ST_TURN, 0.3);
    }
}

/* ------------------------------------------------------------------ timer and rest reminder */
static void end_rest(void) {
    cat.on_bed = false;
    if (cat.reminder_left <= 0) { bed.invite = false; pk_win_show(bed_win, false); }
}
static void set_running(bool on) { cat.running = on; cat.second = 0; }
static void switch_mode(bool work) {
    set_running(false);
    cat.work = work;
    cat.remaining = (work ? cat.work_min : MANUAL_BREAK) * 60;
    if (work) { music_play(); end_rest(); } else music_pause();
}
static void duration(int sec, char *out, size_t n) {
    int h = sec / 3600, m = sec / 60 % 60;
    if (h && m) snprintf(out, n, "%d h %d min", h, m);
    else if (h) snprintf(out, n, "%d hour%s", h, h > 1 ? "s" : "");
    else snprintf(out, n, "%d min", m);
}
static void place_bubble(void) {
    Rect a = pk_workarea();
    double head = cat.x + W / 2.0 + (cat.left ? -38 : 38), x = pk_clamp(head - BUB_W / 2.0, a.x, a.x + a.w - BUB_W);
    pk_win_move(bubble_win, x, fmax(a.y, cat.y + 48 - BUB_H));
    bubble.tail_x = head - x;
    pk_win_redraw(bubble_win);
}
static void show_reminder(void) {
    char d[40];
    duration(cat.work_seconds, d, sizeof d);
    snprintf(bubble.text, sizeof bubble.text, "Meow! You've been working for %s.\nYou need a rest. Drag me into my bed!", d);
    Rect a = pk_workarea();
    double cx = cat.x + W / 2.0;
    bed.x = pk_clamp(cx > a.x + a.w / 2 ? cx - 330 : cx + 330, a.x + BED_W / 2.0, a.x + a.w - BED_W / 2.0);
    bed.y = cat.floor_y + GROUND_Y;
    bed.invite = true;
    pk_win_move(bed_win, bed.x - BED_W / 2.0, bed.y - BED_GROUND);
    pk_win_show(bed_win, true);
    cat.reminder_left = REMINDER_SECONDS;
    bubble.progress = 1;
    place_bubble();
    pk_win_show(bubble_win, true);
    pk_win_raise(win);
    pk_win_raise(bubble_win);
}
static void dismiss_reminder(void) {
    cat.reminder_left = 0;
    pk_win_show(bubble_win, false);
    bed.invite = false;
    if (!cat.on_bed) pk_win_show(bed_win, false);
    cat.next_reminder = cat.work_seconds + SNOOZE;
}
static bool over_bed(void) {
    double dy = cat.y + GROUND_Y - bed.y;
    return pk_win_visible(bed_win) && fabs(cat.x + W / 2.0 - bed.x) < BED_WIDE / 2 + 20 && dy > -170 && dy < 40;
}
static void settle_in_bed(void) {
    cat.x = bed.x - W / 2.0;
    cat.y = cat.floor_y;
    cat.vx = cat.vy = 0;
    cat.on_bed = true;
    enter(ST_LIE, 1.2);
}
static void start_rest(void) {
    cat.reminder_left = 0;
    pk_win_show(bubble_win, false);
    bed.invite = false;
    cat.work_seconds = 0;
    cat.next_reminder = REST_AFTER;
    switch_mode(false);
    set_running(true);
    settle_in_bed();
}
static void tick(void) {
    if (cat.work) {
        cat.work_seconds++;
        if (cat.work_seconds >= cat.next_reminder && cat.reminder_left <= 0 && !cat.on_bed) show_reminder();
    }
    if (cat.remaining > 0) cat.remaining--;
    if (cat.remaining > 0) return;
    pk_beep();
    cat.work = !cat.work;
    cat.remaining = (cat.work ? cat.work_min : cat.break_min) * 60;
    if (cat.work) { music_play(); end_rest(); } else music_pause();
}

/* ------------------------------------------------------------------ one step, about 60 times a second */
static void behave(double dt) {
    if (cat.dragging) {
        double v = (cat.x - cat.last_drag_x) / fmax(dt, 1e-3);
        cat.last_drag_x = cat.x;
        cat.swing_v = (cat.swing_v + (-v * 0.004 - cat.swing * 30) * dt) * 0.90;
        cat.swing = pk_clamp(cat.swing + cat.swing_v, -0.6, 0.6);
        cat.phase = fmod(cat.phase + dt * 1.8, 1);
        return;
    }
    if (cat.state == ST_FALL) {
        cat.vy += GRAVITY * dt;
        cat.y += cat.vy * dt;
        cat.x = pk_clamp(cat.x + cat.vx * dt, cat.min_x, cat.max_x);
        cat.vx *= 0.98;
        if (cat.y >= cat.floor_y) {
            cat.y = cat.floor_y;
            cat.squash = fmin(1, cat.vy / 1400);
            cat.vx = cat.vy = 0;
            enter(ST_STAND, pk_uni(0.8, 1.6));
        }
        return;
    }
    cat.squash = pk_approach(cat.squash, 0, dt * 4);
    if (!cat.work && cat.state != ST_LIE && cat.state != ST_SLEEP) { cat.vx = 0; enter(ST_LIE, 1.2); }
    bool done = cat.t >= cat.len;
    switch (cat.state) {
    case ST_WALK: update_walk(dt); break;
    case ST_TURN:
        if (done) {
            cat.left = !cat.left;
            if (cat.turn_then_walk) enter(ST_WALK, 0); else enter(ST_STAND, pk_uni(1, 2));
        }
        break;
    case ST_STAND: update_look(); if (cat.state == ST_STAND && done) choose_next(); break;
    case ST_SIT: {
        double dx = cursor_from_paws().x;
        if (fabs(dx) < 300 && cat.pose_clock > 1.5 && pk_uni(0, 1) < 0.01) { cat.left = dx < 0; cat.pose_clock = 0; }
    } /* fall through */
    case ST_GROOM: if (done) enter(ST_STAND, pk_uni(0.6, 1.4)); break;
    case ST_LIE: if (done) enter(ST_SLEEP, INFINITY); break;
    case ST_SLEEP: if (cat.work) enter(ST_STRETCH, 1); break;       /* never asleep while working */
    case ST_STRETCH: if (done) enter(ST_SIT, pk_uni(2, 4)); break;
    default: break;
    }
}
static void step(double real) {
    double dt = fmin(real, 0.05);
    static double geo_clock;
    if ((geo_clock += real) > 2) {          /* the taskbar or the screen may have changed */
        geo_clock = 0;
        Rect a = pk_workarea();
        double fl = a.y + a.h - H + 8;
        if (fabs(fl - cat.floor_y) > 0.5 || fabs(a.x - 20 - cat.min_x) > 0.5 || fabs(a.x + a.w - W + 20 - cat.max_x) > 1.5) {
            bool on_floor = cat.y >= cat.floor_y - 1;
            cat.min_x = a.x - 20; cat.max_x = a.x + a.w - W + 20; cat.floor_y = fl;
            if (on_floor && !cat.dragging) cat.y = fl;
            cat.x = pk_clamp(cat.x, cat.min_x, cat.max_x);
        }
    }
    if (cat.reminder_left > 0) {
        cat.reminder_left -= dt;
        bubble.progress = fmax(0, cat.reminder_left / REMINDER_SECONDS);
        place_bubble();
        if (cat.reminder_left <= 0) dismiss_reminder();
    }
    if (pk_win_visible(bed_win)) {
        bed.t += dt;
        double want = cat.dragging && over_bed() ? 1 : bed.invite ? 0.35 + 0.25 * sin(bed.t * 3) : 0;
        double was = bed.glow;
        bed.glow = pk_approach(bed.glow, want, dt * 4);
        if (was != bed.glow || bed.invite) pk_win_redraw(bed_win);
    }
    if (cat.running && (cat.second += fmin(real, 1)) >= 1) { cat.second -= 1; tick(); }
    cat.time += dt; cat.t += dt; cat.pose_clock += dt;
    music_step();
    behave(dt);
    pk_win_move(win, cat.x, cat.y);
    static unsigned frame;          /* the cat moves 60 times a second; its picture changes 30 times,
                                       or 20 when it stays in one place */
    if (cat.dragging || airborne() || ++frame % (cat.state == ST_WALK ? 2 : 3) == 0) pk_win_redraw(win);
}

/* ------------------------------------------------------------------ the badge */
#define BADGE_X 30.0
#define BADGE_Y 196.0
#define BADGE_WIDE 180.0
enum { UI_NONE, UI_HINT, UI_FULL };
static int music_ui(void) { return !cat.controls ? UI_NONE : music.enabled && music_has_source() ? UI_FULL : UI_HINT; }
static Rect button_rect(int i) { return (Rect){BADGE_X + BADGE_WIDE / 2 - 84.5 + i * 29, BADGE_Y + 47, 24, 22}; }
static int button_at(double x, double y) {
    for (int i = 0; music_ui() == UI_FULL && i < B_COUNT; i++) if (pk_in(button_rect(i), x, y)) return i;
    return B_NONE;
}
static void paint_badge(Cv *c) {
    static const char *const doing[] = {"Strolling...", "Hmm?", "Looking around", "Sitting", "Grooming", "Lying down", "Zzz...", "Stretching", "Wheee!"};
    int ui = music_ui();
    double x = BADGE_X, y = BADGE_Y, w = BADGE_WIDE, h = ui == UI_FULL ? 94 : ui == UI_HINT ? 64 : 44;
    char t[900];
    pk_color(c, RGBA(64, 53, 47, 225));
    plutovg_canvas_round_rect(c, (float)x, (float)y, (float)w, (float)h, 12, 12);
    plutovg_canvas_fill(c);
    pk_color(c, RGB(255, 255, 255));
    snprintf(t, sizeof t, "%s  %02d:%02d", cat.work ? "Work" : "Break", cat.remaining / 60, cat.remaining % 60);
    pk_text_box(c, t, true, 13.33, (Rect){x, y + 3, w, 20}, PK_CENTER);
    const char *s = cat.dragging ? "Mrrp! Put me down" : !cat.running && cat.state != ST_SLEEP ? "Double-click to start"
                  : cat.state == ST_WALK && cat.gallop ? "Zoomies!" : doing[cat.state];
    pk_text_box(c, s, false, 10.67, (Rect){x, y + 23, w, 18}, PK_CENTER);
    if (ui == UI_NONE) return;
    pk_color(c, RGBA(255, 255, 255, 40));
    plutovg_canvas_fill_rect(c, (float)(x + 12), (float)(y + 42.5), (float)(w - 24), 1);
    for (int i = 0; ui == UI_FULL && i < B_COUNT; i++) {
        Rect r = button_rect(i);
        if (i == cat.hover) {
            pk_color(c, RGBA(255, 255, 255, 45));
            plutovg_canvas_round_rect(c, (float)r.x, (float)r.y, (float)r.w, (float)r.h, 6, 6);
            plutovg_canvas_fill(c);
        }
        music_icon(c, i, r, RGBA(255, 255, 255, music.ready ? 235 : 90));
    }
    music_line(t, sizeof t, IS_STUDY ? "Right-click: add study music" : "Right-click to add music");
    Rect r = {x + 10, y + (ui == UI_FULL ? 72 : 45), w - 20, 16};
    static char measured[900];
    static double tw;
    if (strcmp(measured, t)) { strcpy(measured, t); tw = pk_text_width(t, false, 10.67); }
    plutovg_canvas_save(c);
    plutovg_canvas_clip_rect(c, (float)r.x, (float)r.y, (float)r.w, (float)r.h);
    pk_color(c, RGBA(255, 236, 210, 220));
    if (tw <= r.w) pk_text_box(c, t, false, 10.67, r, PK_CENTER);
    else {                                  /* too long: it scrolls */
        double off = fmod(cat.time * 28, tw + 40);
        for (int k = 0; k < 2; k++)
            pk_text_box(c, t, false, 10.67, (Rect){r.x - off + k * (tw + 40), r.y, tw, r.h}, PK_LEFT);
    }
    plutovg_canvas_restore(c);
}

/* ------------------------------------------------------------------ painting the cat */
static int pose_now(int *idx) {
    if (airborne() || cat.state == ST_WALK) { *idx = (int)(cat.phase * 8) % 8; return WALK; }
    *idx = 0;
    switch (cat.state) {
    case ST_SIT: *idx = (fmod(cat.time * 0.15, 1) < 0.7 ? 0 : 1) % nframes[SIT]; return SIT;
    case ST_GROOM: *idx = (int)(cat.pose_clock * 3) % nframes[GROOM]; return GROOM;
    case ST_LIE: case ST_STRETCH: return LIE;
    case ST_SLEEP: *idx = (int)(cat.time / 1.6) % nframes[SLEEP]; return SLEEP;
    default: *idx = cat.pose; return STAND;
    }
}
static void drop_image(Img **im) { if (*im) plutovg_surface_destroy(*im); *im = NULL; }
static void cat_paint(Cv *c) {
    int idx, kind = pose_now(&idx);
    Img *im = kind == WALK ? compose_walk(idx) : plutovg_surface_reference(frames[kind][idx]);
    double w = plutovg_surface_get_width(im) * SPRITE_SCALE, h = plutovg_surface_get_height(im) * SPRITE_SCALE, k = 0;
    /* crossfade between different drawings, so it feels like one cat moving */
    if (last_draw.set && last_draw.kind != kind && !cat.dragging) {
        drop_image(&fade.im);
        fade = last_draw;
        fade.im = plutovg_surface_reference(last_draw.im);
        fade_t = cat.time;
    }
    drop_image(&last_draw.im);
    last_draw.kind = kind; last_draw.im = im; last_draw.w = w; last_draw.h = h; last_draw.flip = cat.left; last_draw.set = true;
    if (fade.im) {
        k = 1 - (cat.time - fade_t) / POSE_FADE;
        if (k <= 0 || cat.dragging) { drop_image(&fade.im); k = 0; }
    }
    double cx = W / 2.0, gy = GROUND_Y - (cat.on_bed && !cat.dragging ? BED_SINK : 0);
    bool resting = kind != WALK && !cat.dragging;
    double sy = 1 + (resting ? (kind == SLEEP ? 0.018 * sin(cat.time * TAU * 0.25) : 0.008 * sin(cat.time * TAU * 0.45)) : 0) - 0.18 * cat.squash;
    double sx = 1 + 0.12 * cat.squash;
    if (!airborne() && !cat.on_bed) soft_disc(c, cx, gy, w * (kind == SLEEP ? 0.85 : 0.70) / 2, 0.16, 0, 70);
    plutovg_canvas_save(c);
    if (cat.dragging) {                     /* hangs from the scruff and swings */
        plutovg_canvas_translate(c, (float)cx, (float)(gy - h * 0.95));
        plutovg_canvas_rotate(c, (float)cat.swing);
        plutovg_canvas_translate(c, (float)-cx, (float)-(gy - h * 0.95));
    }
    plutovg_canvas_translate(c, (float)cx, (float)gy);
    plutovg_canvas_scale(c, (float)sx, (float)sy);
    if (k > 0) pk_draw_image(c, fade.im, -fade.w / 2, -fade.h, fade.w, fade.h, fade.flip, k);
    pk_draw_image(c, im, -w / 2, -h, w, h, cat.left, k > 0 ? 1 - k * 0.75 : 1);
    plutovg_canvas_restore(c);
    if (cat.on_bed && !cat.dragging) draw_bed(c, cx, gy + BED_SINK, true, 0);
    paint_badge(c);
}

/* ------------------------------------------------------------------ mouse and menu */
enum { M_START = 1, M_RESET, M_WANDER, M_25, M_50, M_WORK, M_BREAK, M_REMIND, M_CONTROLS, M_EXIT };
static void menu(void) {
    char t[120], a[40], b[40];
    PkMenu *m = pk_menu_new(), *s;
    pk_menu_add(m, cat.running ? "Pause timer" : "Start timer", M_START);
    pk_menu_add(m, "Reset timer", M_RESET);
    pk_menu_check(m, "Wandering cat", M_WANDER, cat.wander);
    s = pk_menu_sub(m, "Pomodoro preset");
    pk_menu_check(s, "25 / 5 minutes", M_25, cat.work_min == 25);
    pk_menu_check(s, "50 / 10 minutes", M_50, cat.work_min == 50);
    s = pk_menu_sub(m, "Timer mode");
    pk_menu_add(s, "Work", M_WORK);
    pk_menu_add(s, "Break / sleep (15 min)", M_BREAK);
    s = pk_menu_sub(m, "Rest reminder");
    duration(cat.work_seconds, a, sizeof a);
    duration(cat.next_reminder, b, sizeof b);
    snprintf(t, sizeof t, "Worked so far: %s (reminds at %s)", a, b);
    pk_menu_add(s, t, 0);
    pk_menu_add(s, "Show the reminder now", M_REMIND);
    if (IS_STUDY) {
        pk_menu_sep(m);
        pk_menu_add(m, music_has_source() ? "Change your study music..." : "Add your study music...", MC_ADD);
    }
    s = pk_menu_sub(m, "Music");
    pk_menu_check(s, "Show music controls", M_CONTROLS, cat.controls);
    music_menu(s, IS_STUDY);
    pk_menu_sep(m);
    pk_menu_add(m, "Exit", M_EXIT);
    int id = pk_menu_run(m, win);
    switch (id) {
    case M_START: set_running(!cat.running); break;
    case M_RESET: set_running(false); cat.remaining = (cat.work ? cat.work_min : MANUAL_BREAK) * 60; break;
    case M_WANDER:
        cat.wander = !cat.wander;
        if (!cat.wander && cat.state == ST_WALK) { cat.vx = 0; enter(ST_STAND, 1); }
        break;
    case M_25: cat.work_min = 25; cat.break_min = 5; switch_mode(true); break;
    case M_50: cat.work_min = 50; cat.break_min = 10; switch_mode(true); break;
    case M_WORK: switch_mode(true); break;
    case M_BREAK: switch_mode(false); break;
    case M_REMIND: show_reminder(); break;
    case M_CONTROLS:
        cat.controls = !cat.controls;
        pk_set_str("ui/music_controls", cat.controls ? "true" : "false");
        cat.hover = B_NONE;
        break;
    case M_EXIT: pk_quit(); break;
    default:
        if (id == MC_ADD && IS_STUDY) music_ask("Your study music", "Paste a link to a video, song or playlist for studying:");
        else if (id) music_command(id);
    }
}
static void release(void) {
    if (!cat.dragging) return;
    cat.dragging = false;
    if (over_bed()) {
        if (cat.reminder_left > 0 || cat.work) start_rest(); else settle_in_bed();
        return;
    }
    cat.vx = cat.vy = 0;
    if (cat.nhist >= 2) {                   /* thrown */
        const double *a = cat.hist[0], *b = cat.hist[cat.nhist - 1];
        if (b[0] - a[0] > 1e-3) {
            cat.vx = pk_clamp((b[1] - a[1]) / (b[0] - a[0]), -900, 900);
            cat.vy = pk_clamp((b[2] - a[2]) / (b[0] - a[0]), -900, 600);
        }
    }
    if (cat.vx != 0) cat.left = cat.vx < 0;
    if (cat.y < cat.floor_y - 2) enter(ST_FALL, 0);
    else { cat.vx = 0; enter(ST_STAND, 1.2); }
}
static void on_event(const PkEvent *e) {
    int b = button_at(e->x, e->y);
    switch (e->type) {
    case PK_DOWN:
        if (b != B_NONE) { music_button(b); return; }
        cat.dragging = true;
        cat.on_bed = false;
        cat.drag_dx = e->gx - cat.x;
        cat.drag_dy = e->gy - cat.y;
        cat.last_drag_x = cat.x;
        cat.swing = cat.swing_v = 0;
        cat.nhist = 0;
        break;
    case PK_MOVE:
        if (!cat.dragging) { cat.hover = b; pk_win_hand(win, b != B_NONE); return; }
        cat.x = e->gx - cat.drag_dx;
        cat.y = fmin(e->gy - cat.drag_dy, cat.floor_y);
        if (cat.nhist == 6) memmove(cat.hist[0], cat.hist[1], sizeof cat.hist[0] * 5), cat.nhist = 5;
        cat.hist[cat.nhist][0] = cat.time; cat.hist[cat.nhist][1] = cat.x; cat.hist[cat.nhist++][2] = cat.y;
        break;
    case PK_LEAVE: cat.hover = B_NONE; break;
    case PK_UP: release(); break;
    case PK_DOUBLE: if (b != B_NONE) music_button(b); else set_running(!cat.running); break;
    case PK_MENU: menu(); break;
    }
}
static void bubble_event(const PkEvent *e) { if (e->type == PK_DOWN) dismiss_reminder(); }

/* --shots DIR: pictures of every pose, for checking a build without looking over its shoulder */
static int shots(const char *dir) {
    struct { const char *name; State s; double phase; bool gallop, left, drag, bed; int pose; } v[] = {
        {"walk0", ST_WALK, 0.02, 0, 0, 0, 0, 0}, {"walk3", ST_WALK, 0.40, 0, 1, 0, 0, 0}, {"walk6", ST_WALK, 0.77, 0, 0, 0, 0, 0},
        {"run1", ST_WALK, 0.15, 1, 0, 0, 0, 0}, {"run5", ST_WALK, 0.65, 1, 1, 0, 0, 0}, {"stand", ST_STAND, 0, 0, 1, 0, 0, 0},
        {"sit", ST_SIT, 0, 0, 1, 0, 0, 0}, {"groom", ST_GROOM, 0, 0, 0, 0, 0, 0}, {"drag", ST_STAND, 0.3, 0, 0, 1, 0, 0}, {"bed", ST_SLEEP, 0, 0, 1, 0, 1, 0}};
    char f[600];
    snprintf(music.title, sizeof music.title, "%s", "\xE6\x99\xB4\xE5\xA4\xA9 lo-fi \xE9\x9F\xB3\xE4\xB9\x90");
    for (size_t i = 0; i < sizeof v / sizeof *v; i++) {
        last_draw.set = false;
        cat.state = v[i].s; cat.phase = v[i].phase; cat.gallop = v[i].gallop; cat.left = v[i].left; cat.dragging = v[i].drag;
        cat.on_bed = v[i].bed; cat.pose = v[i].pose; cat.cruise = v[i].gallop ? 150 : 46; cat.vx = cat.cruise; cat.swing = v[i].drag ? 0.2 : 0;
        cat.running = i % 2; music.ready = music.playing = i % 3 != 0; cat.work = !v[i].bed;
        snprintf(f, sizeof f, "%s/%s.png", dir, v[i].name);
        pk_render_png(cat_paint, W, H, 2, f);
    }
    bed.invite = true; bed.glow = 0.5;
    snprintf(f, sizeof f, "%s/bedwin.png", dir);
    pk_render_png(bed_paint, BED_W, BED_H, 2, f);
    snprintf(bubble.text, sizeof bubble.text, "Meow! You've been working for 2 hours.\nYou need a rest. Drag me into my bed!");
    bubble.progress = 0.6; bubble.tail_x = 90;
    snprintf(f, sizeof f, "%s/bubble.png", dir);
    pk_render_png(bubble_paint, BUB_W, BUB_H, 2, f);
    return 0;
}

int main(int argc, char **argv) {
    bool testing = argc > 2 && !strcmp(argv[1], "--test-link");
    pk_init("ProfessorCat", testing || (argc > 1 && !strcmp(argv[1], "--demo")) ? "Test" : APP, TITLE);     /* --demo: leaves your settings alone */
    if (testing) return music_test(argc, argv);
    load_sprites();
    if (!nframes[WALK] || !nframes[STAND]) return 1;
    music_init(DEFAULT_URL);
    char v[16];
    pk_get_str("ui/music_controls", "true", v, sizeof v);
    cat.controls = !strcmp(v, "true");
    cat.work = cat.wander = cat.left = true;
    cat.work_min = 25;
    cat.break_min = 5;
    cat.remaining = 25 * 60;
    cat.next_reminder = REST_AFTER;
    cat.hover = B_NONE;
    if (argc > 2 && !strcmp(argv[1], "--shots")) return shots(argv[2]);
    Rect a = pk_workarea();
    cat.min_x = a.x - 20;
    cat.max_x = a.x + a.w - W + 20;
    cat.floor_y = a.y + a.h - H + 8;
    cat.x = cat.target_x = cat.max_x - 120;
    cat.y = cat.floor_y;
    bed_win = pk_win_new(TITLE, BED_W, BED_H, true, bed_paint, NULL);
    win = pk_win_new(TITLE, W, H, false, cat_paint, on_event);
    bubble_win = pk_win_new(TITLE, BUB_W, BUB_H, false, bubble_paint, bubble_event);
    enter(ST_STAND, pk_uni(1, 2.5));
    pk_win_move(win, cat.x, cat.y);
    pk_win_show(win, true);
    music_start();
    pk_run(step);
    return 0;
}
