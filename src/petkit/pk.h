/* petkit: the small layer Professor Cat and Study Bunny are built on.
 * Positions and sizes are in "logical" pixels (96 per inch); drawing is scaled for the screen. */
#ifndef PK_H
#define PK_H
#include <stdbool.h>
#include <stddef.h>
#include "plutovg.h"

typedef plutovg_canvas_t Cv;
typedef plutovg_surface_t Img;
typedef struct { double x, y; } Pt;
typedef struct { double x, y, w, h; } Rect;
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define TAU (2 * M_PI)

/* ---- small helpers ---- */
double pk_uni(double a, double b);            /* random number between a and b */
int pk_rand(int n);                           /* random 0..n-1 */
double pk_approach(double v, double target, double step);
double pk_clamp(double v, double lo, double hi);
bool pk_in(Rect r, double x, double y);

/* ---- files built into the program (see assets.c) ---- */
typedef struct { const char *name; const unsigned char *data, *end; } PkAsset;
extern const PkAsset pk_assets[];
const PkAsset *pk_asset(const char *name);
Img *pk_image(const char *name);              /* NULL when missing */
Img *pk_image_resized(Img *src, int w, int h);/* good quality when shrinking a lot */

/* ---- drawing ---- */
#define RGB(r, g, b) (0xff000000u | ((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
#define RGBA(r, g, b, a) (((unsigned)(a) << 24) | ((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
void pk_color(Cv *c, unsigned argb);
unsigned pk_mix(unsigned a, unsigned b, double t);
typedef struct { double at; unsigned argb; } PkStop;
void pk_linear(Cv *c, double x1, double y1, double x2, double y2, const PkStop *s, int n);
void pk_radial(Cv *c, double cx, double cy, double r, const PkStop *s, int n);
void pk_draw_image(Cv *c, Img *im, double x, double y, double w, double h, bool flip, double opacity);
enum { PK_LEFT = 0, PK_CENTER = 1 };
double pk_text_width(const char *s, bool bold, double px);
void pk_text(Cv *c, const char *s, bool bold, double px, double x, double baseline);
void pk_text_box(Cv *c, const char *s, bool bold, double px, Rect r, int align);     /* one line, centred vertically */
void pk_text_wrap(Cv *c, const char *s, bool bold, double px, Rect r);               /* centred lines from the top */

/* ---- windows and events (pk_win.c, pk_mac.m, pk_linux.c) ---- */
typedef struct PkWin PkWin;
typedef enum { PK_DOWN, PK_UP, PK_MOVE, PK_LEAVE, PK_DOUBLE, PK_MENU } PkEvType;
typedef struct { PkEvType type; double x, y, gx, gy; } PkEvent;     /* in the window / on the screen */
typedef void (*PkPaint)(Cv *c);
typedef void (*PkEventFn)(const PkEvent *e);
bool pk_init(const char *org, const char *app, const char *title);  /* settings are kept under org/app */
PkWin *pk_win_new(const char *title, int w, int h, bool click_through, PkPaint paint, PkEventFn ev);
void pk_win_move(PkWin *w, double x, double y);
void pk_win_show(PkWin *w, bool show);
bool pk_win_visible(PkWin *w);
void pk_win_raise(PkWin *w);
void pk_win_redraw(PkWin *w);
void pk_win_hand(PkWin *w, bool hand);
double pk_scale(void);
Rect pk_workarea(void);
Pt pk_cursor(void);
void pk_beep(void);
int pk_double_click_ms(void);
double pk_now(void);                          /* seconds, steady clock */
void pk_run(void (*step)(double real_dt));    /* ~60 times a second until pk_quit */
void pk_quit(void);
void pk_render_png(PkPaint paint, int w, int h, double scale, const char *file);

typedef struct PkMenu PkMenu;
PkMenu *pk_menu_new(void);
void pk_menu_add(PkMenu *m, const char *label, int id);             /* id 0 = greyed out */
void pk_menu_check(PkMenu *m, const char *label, int id, bool on);
void pk_menu_sep(PkMenu *m);
PkMenu *pk_menu_sub(PkMenu *m, const char *label);
int pk_menu_run(PkMenu *m, PkWin *w);         /* shows it at the pointer, frees it, returns the id or 0 */
struct PkMenu { struct { char label[160]; int id, kind; bool on; struct PkMenu *sub; } it[40]; int n; };
enum { PK_ITEM, PK_CHECK, PK_SEP, PK_SUB };
void pk_menu_free(PkMenu *m);

bool pk_ask(const char *title, const char *prompt, char *text, int size);
void pk_message(const char *title, const char *text);

void pk_get_str(const char *key, const char *def, char *out, int size);     /* key: "music/url" */
int pk_get_int(const char *key, int def);
void pk_set_str(const char *key, const char *v);
void pk_set_int(const char *key, int v);

/* ---- the web player window (the browser engine that comes with the system) ---- */
bool pk_web_open(const char *title, const char *script, void (*on_message)(const char *), const char **err);
void pk_web_go(const char *url);
void pk_web_page(const char *html);           /* a page of our own, with an https address */
void pk_web_js(const char *code);
void pk_web_show(bool show);
bool pk_web_visible(void);
void pk_web_silence(bool on);                 /* used by tests */
void pk_web_close(void);

/* ---- music ---- */
typedef struct {
    char url[2048], title[600], err[160];
    const char *default_url;
    int volume, idx, n;
    bool enabled, open, ready, playing, muted, want;
    double opened_at, heard_at;
} Music;
extern Music music;
void music_init(const char *default_url);
bool music_parse(const char *text, char *url, int size);   /* finds the link in pasted text; false if there is none */
const char *music_site(const char *url);                   /* "YouTube", "Bilibili", ... or "" */
bool music_has_source(void);
void music_start(void);
void music_play(void);
void music_pause(void);
void music_toggle(void);
void music_next(void);
void music_prev(void);
void music_volume(int delta);
void music_mute(void);
void music_set_url(const char *url);
void music_enable(bool on);
void music_toggle_window(void);
void music_step(void);
void music_ask(const char *title, const char *what);
void music_line(char *out, int size, const char *hint);    /* the text for the scrolling title line */
void music_menu(PkMenu *m, bool changeable_default);
bool music_command(int id);                                /* runs a menu id made by music_menu */
int music_test(int argc, char **argv);                     /* --test-link URL [seconds] */
enum { MC_ON = 900, MC_ADD, MC_TOGGLE, MC_NEXT, MC_PREV, MC_MUTE, MC_UP, MC_DOWN, MC_SHOW, MC_REMOVE, MC_DEFAULT };

/* music buttons drawn on a badge */
enum { B_NONE = -1, B_PREV, B_PLAY, B_NEXT, B_MUTE, B_DOWN, B_UP, B_COUNT };
void music_button(int which);
void music_icon(Cv *c, int which, Rect r, unsigned argb);
#endif
