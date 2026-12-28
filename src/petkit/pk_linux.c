/* Linux: GTK 3 windows (X11, or XWayland on Wayland desktops), and the system's WebKitGTK for music.
 * WebKitGTK is opened when music starts, so the pet runs without it too. */
#include <dlfcn.h>
#include <fontconfig/fontconfig.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pk.h"

struct PkWin {
    GtkWidget *g;
    int w, h, x, y, frame;
    PkPaint paint;
    PkEventFn ev;
    cairo_surface_t *cs;
    bool dirty, hand, through;
    struct PkWin *next;
};
static struct PkWin *wins;
static char conf_path[600], data_dir[600], app_title[100];
static GKeyFile *conf;

static GdkMonitor *monitor(void) {
    GdkDisplay *d = gdk_display_get_default();
    GdkMonitor *m = gdk_display_get_primary_monitor(d);
    return m ? m : gdk_display_get_monitor(d, 0);
}
double pk_scale(void) { return gdk_monitor_get_scale_factor(monitor()); }
double pk_now(void) { return (double)g_get_monotonic_time() / 1e6; }
Rect pk_workarea(void) { GdkRectangle r; gdk_monitor_get_workarea(monitor(), &r); return (Rect){r.x, r.y, r.width, r.height}; }
Pt pk_cursor(void) {
    int x = 0, y = 0;
    gdk_device_get_position(gdk_seat_get_pointer(gdk_display_get_default_seat(gdk_display_get_default())), NULL, &x, &y);
    return (Pt){x, y};
}
void pk_beep(void) { gdk_display_beep(gdk_display_get_default()); }
int pk_double_click_ms(void) { int v = 400; g_object_get(gtk_settings_get_default(), "gtk-double-click-time", &v, NULL); return v; }

char *pk_font_file(bool bold) {
    FcPattern *p = FcNameParse((const FcChar8 *)(bold ? "sans:bold" : "sans")), *m;
    FcResult r;
    FcChar8 *f = NULL;
    FcConfigSubstitute(NULL, p, FcMatchPattern);
    FcDefaultSubstitute(p);
    m = FcFontMatch(NULL, p, &r);
    char *out = m && FcPatternGetString(m, FC_FILE, 0, &f) == FcResultMatch ? strdup((char *)f) : NULL;
    if (m) FcPatternDestroy(m);
    FcPatternDestroy(p);
    return out;
}

/* ------------------------------------------------------------------ pet windows */
static void render(struct PkWin *w) {
    w->dirty = false;
    int s = (int)pk_scale();
    Img *im = plutovg_surface_create(w->w * s, w->h * s);
    Cv *c = plutovg_canvas_create(im);
    plutovg_canvas_scale(c, (float)s, (float)s);
    w->paint(c);
    plutovg_canvas_destroy(c);
    if (w->cs) cairo_surface_destroy(w->cs);
    w->cs = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w->w * s, w->h * s);
    for (int y = 0; y < w->h * s; y++)
        memcpy(cairo_image_surface_get_data(w->cs) + y * cairo_image_surface_get_stride(w->cs),
               plutovg_surface_get_data(im) + y * plutovg_surface_get_stride(im), (size_t)(w->w * s) * 4);
    cairo_surface_mark_dirty(w->cs);
    cairo_surface_set_device_scale(w->cs, s, s);
    plutovg_surface_destroy(im);
    if (!w->through && w->frame++ % 12 == 0) {      /* clicks beside the pet go to whatever is behind it */
        cairo_region_t *r = gdk_cairo_region_create_from_surface(w->cs);
        gtk_widget_input_shape_combine_region(w->g, r);
        cairo_region_destroy(r);
    }
    gtk_widget_queue_draw(w->g);
}
static gboolean on_draw(GtkWidget *g, cairo_t *c, gpointer u) {
    struct PkWin *w = u;
    (void)g;
    cairo_set_operator(c, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(c, 0, 0, 0, 0);
    cairo_paint(c);
    if (w->cs) { cairo_set_source_surface(c, w->cs, 0, 0); cairo_paint(c); }
    return TRUE;
}
static gboolean on_input(GtkWidget *g, GdkEvent *e, gpointer u) {
    struct PkWin *w = u;
    (void)g;
    if (!w->ev) return FALSE;
    PkEvent k = {PK_MOVE, 0, 0, 0, 0};
    double x = 0, y = 0;
    gdk_event_get_coords(e, &x, &y);
    gdk_event_get_root_coords(e, &k.gx, &k.gy);
    k.x = x; k.y = y;
    switch (e->type) {
    case GDK_BUTTON_PRESS: {
        if (e->button.button == 3) { k.type = PK_MENU; break; }
        if (e->button.button != 1) return FALSE;
        GdkEvent *n = gdk_event_peek();             /* the second press of a double-click is reported as that */
        bool twice = n && n->type == GDK_2BUTTON_PRESS;
        if (n) gdk_event_free(n);
        if (twice) return TRUE;
        k.type = PK_DOWN;
        break;
    }
    case GDK_2BUTTON_PRESS: if (e->button.button != 1) return FALSE; k.type = PK_DOUBLE; break;
    case GDK_BUTTON_RELEASE: if (e->button.button != 1) return FALSE; k.type = PK_UP; break;
    case GDK_MOTION_NOTIFY: k.type = PK_MOVE; break;
    case GDK_LEAVE_NOTIFY: if (e->crossing.mode != GDK_CROSSING_NORMAL) return FALSE; k.type = PK_LEAVE; break;
    default: return FALSE;
    }
    w->ev(&k);
    return TRUE;
}
PkWin *pk_win_new(const char *title, int w, int h, bool through, PkPaint paint, PkEventFn ev) {
    struct PkWin *p = calloc(1, sizeof *p);
    p->w = w; p->h = h; p->paint = paint; p->ev = ev; p->through = through;
    p->g = gtk_window_new(GTK_WINDOW_POPUP);
    GdkVisual *v = gdk_screen_get_rgba_visual(gdk_screen_get_default());
    if (v) gtk_widget_set_visual(p->g, v);
    gtk_window_set_title(GTK_WINDOW(p->g), title);
    gtk_window_set_type_hint(GTK_WINDOW(p->g), GDK_WINDOW_TYPE_HINT_UTILITY);
    gtk_widget_set_app_paintable(p->g, TRUE);
    gtk_widget_set_size_request(p->g, w, h);
    gtk_widget_add_events(p->g, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(p->g, "draw", G_CALLBACK(on_draw), p);
    static const char *const names[] = {"button-press-event", "button-release-event", "motion-notify-event", "leave-notify-event"};
    for (int i = 0; i < 4; i++) g_signal_connect(p->g, names[i], G_CALLBACK(on_input), p);
    gtk_widget_realize(p->g);
    if (through) {
        cairo_region_t *r = cairo_region_create();
        gtk_widget_input_shape_combine_region(p->g, r);
        cairo_region_destroy(r);
    }
    p->next = wins;
    wins = p;
    return p;
}
void pk_win_move(PkWin *w, double x, double y) {
    int a = (int)lround(x), b = (int)lround(y);
    if (a != w->x || b != w->y) gtk_window_move(GTK_WINDOW(w->g), w->x = a, w->y = b);
}
void pk_win_show(PkWin *w, bool show) {
    if (!show) { gtk_widget_hide(w->g); return; }
    render(w);
    gtk_widget_show(w->g);
    gtk_window_move(GTK_WINDOW(w->g), w->x, w->y);
}
bool pk_win_visible(PkWin *w) { return gtk_widget_get_visible(w->g); }
void pk_win_raise(PkWin *w) { if (gtk_widget_get_window(w->g)) gdk_window_raise(gtk_widget_get_window(w->g)); }
void pk_win_redraw(PkWin *w) { w->dirty = true; }
void pk_win_hand(PkWin *w, bool hand) {
    if (hand == w->hand) return;
    w->hand = hand;
    GdkCursor *c = gdk_cursor_new_from_name(gdk_display_get_default(), hand ? "pointer" : "default");
    gdk_window_set_cursor(gtk_widget_get_window(w->g), c);
    if (c) g_object_unref(c);
}

/* ------------------------------------------------------------------ main loop, menu, questions */
static void (*step_fn)(double);
static double last_step, last_raise;
static gboolean on_tick(gpointer u) {
    (void)u;
    double t = pk_now();
    step_fn(t - last_step);
    last_step = t;
    bool up = t - last_raise > 1;                   /* stay above windows opened later */
    if (up) last_raise = t;
    for (struct PkWin *w = wins; w; w = w->next)
        if (pk_win_visible(w)) { if (up && !gtk_grab_get_current()) pk_win_raise(w); if (w->dirty) render(w); }
    return TRUE;
}
void pk_run(void (*step)(double)) {
    step_fn = step;
    last_step = pk_now();
    guint id = g_timeout_add(16, on_tick, NULL);
    gtk_main();
    g_source_remove(id);
    pk_web_close();
}
void pk_quit(void) { gtk_main_quit(); }
static int picked;
static void on_pick(GtkWidget *i, gpointer id) { (void)i; picked = GPOINTER_TO_INT(id); }
static GtkWidget *build_menu(PkMenu *m) {
    GtkWidget *g = gtk_menu_new();
    for (int i = 0; i < m->n; i++) {
        GtkWidget *it = m->it[i].kind == PK_SEP ? gtk_separator_menu_item_new()
                      : m->it[i].kind == PK_CHECK ? gtk_check_menu_item_new_with_label(m->it[i].label) : gtk_menu_item_new_with_label(m->it[i].label);
        if (m->it[i].kind == PK_CHECK) gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(it), m->it[i].on);
        if (m->it[i].kind == PK_SUB) gtk_menu_item_set_submenu(GTK_MENU_ITEM(it), build_menu(m->it[i].sub));
        else if (m->it[i].id) g_signal_connect(it, "activate", G_CALLBACK(on_pick), GINT_TO_POINTER(m->it[i].id));
        else gtk_widget_set_sensitive(it, FALSE);
        gtk_menu_shell_append(GTK_MENU_SHELL(g), it);
    }
    return g;
}
static void on_menu_done(GtkMenuShell *m, gpointer loop) { (void)m; g_main_loop_quit(loop); }
int pk_menu_run(PkMenu *m, PkWin *w) {
    (void)w;
    GtkWidget *g = build_menu(m);
    pk_menu_free(m);
    picked = 0;
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    g_object_ref_sink(g);
    g_signal_connect(g, "deactivate", G_CALLBACK(on_menu_done), loop);
    gtk_widget_show_all(g);
    gtk_menu_popup_at_pointer(GTK_MENU(g), NULL);
    if (gtk_widget_get_visible(g)) g_main_loop_run(loop);
    while (gtk_events_pending()) gtk_main_iteration();      /* "activate" comes after "deactivate" */
    g_main_loop_unref(loop);
    gtk_widget_destroy(g);
    g_object_unref(g);
    return picked;
}
void pk_message(const char *title, const char *text) {
    GtkWidget *d = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "%s", text);
    gtk_window_set_title(GTK_WINDOW(d), title);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}
bool pk_ask(const char *title, const char *prompt, char *text, int size) {
    GtkWidget *d = gtk_dialog_new_with_buttons(title, NULL, 0, "_Cancel", GTK_RESPONSE_CANCEL, "_OK", GTK_RESPONSE_OK, NULL);
    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(d)), *l = gtk_label_new(prompt), *e = gtk_entry_new();
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 60);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_entry_set_text(GTK_ENTRY(e), text);
    gtk_entry_set_width_chars(GTK_ENTRY(e), 56);
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_set_spacing(GTK_BOX(box), 10);
    gtk_container_add(GTK_CONTAINER(box), l);
    gtk_container_add(GTK_CONTAINER(box), e);
    gtk_window_set_keep_above(GTK_WINDOW(d), TRUE);
    gtk_window_set_position(GTK_WINDOW(d), GTK_WIN_POS_CENTER);
    gtk_widget_show_all(d);
    gtk_widget_grab_focus(e);
    bool ok = gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK;
    if (ok) snprintf(text, (size_t)size, "%s", gtk_entry_get_text(GTK_ENTRY(e)));
    gtk_widget_destroy(d);
    return ok;
}

/* ------------------------------------------------------------------ settings (the file the Python versions used) */
static const char *split_key(const char *key, char *group, size_t n) {
    const char *cut = strchr(key, '/');
    snprintf(group, n, "%.*s", cut ? (int)(cut - key) : 7, cut ? key : "General");
    return cut ? cut + 1 : key;
}
void pk_get_str(const char *key, const char *def, char *out, int size) {
    char g[60];
    const char *k = split_key(key, g, sizeof g);
    char *v = g_key_file_get_value(conf, g, k, NULL);
    const char *s = v ? v : def;
    size_t n = strlen(s);
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') { s++; n -= 2; }
    snprintf(out, (size_t)size, "%.*s", (int)n, s);
    g_free(v);
}
int pk_get_int(const char *key, int def) {
    char d[20], v[40];
    snprintf(d, sizeof d, "%d", def);
    pk_get_str(key, d, v, sizeof v);
    return atoi(v);
}
void pk_set_str(const char *key, const char *v) {
    char g[60];
    const char *k = split_key(key, g, sizeof g);
    char *q = g_strdup_printf(strpbrk(v, ";,=") ? "\"%s\"" : "%s", v);
    g_key_file_set_value(conf, g, k, q);
    g_free(q);
    g_key_file_save_to_file(conf, conf_path, NULL);
}
void pk_set_int(const char *key, int v) { char t[20]; snprintf(t, sizeof t, "%d", v); pk_set_str(key, t); }

bool pk_init(const char *org, const char *app, const char *title) {
    if (!getenv("GDK_BACKEND")) setenv("GDK_BACKEND", "x11", 1);        /* Wayland doesn't let apps place their windows */
    if (!gtk_init_check(NULL, NULL)) { fprintf(stderr, "%s needs a graphical desktop (X11 or XWayland).\n", title); exit(1); }
    snprintf(app_title, sizeof app_title, "%s", title);
    char dir[500];
    snprintf(dir, sizeof dir, "%s/%s", g_get_user_config_dir(), org);
    g_mkdir_with_parents(dir, 0700);
    snprintf(conf_path, sizeof conf_path, "%s/%s.conf", dir, app);
    snprintf(data_dir, sizeof data_dir, "%s/%s/%s/web", g_get_user_data_dir(), org, app);
    conf = g_key_file_new();
    g_key_file_load_from_file(conf, conf_path, G_KEY_FILE_NONE, NULL);
    return true;
}

/* ------------------------------------------------------------------ WebKitGTK, by name */
static GtkWidget *web_wnd, *web;
static void *kit;
static void (*web_msg)(const char *);
static void (*load_uri)(void *, const char *), (*load_html)(void *, const char *, const char *), (*run_js)(void *, const char *, void *, void *, void *);
static void *(*js_result_value)(void *);
static char *(*js_to_string)(void *);
static void *fn(const char *n) {
    void *p = dlsym(kit, n);
    if (!p) fprintf(stderr, "WebKitGTK has no %s\n", n);
    return p;
}
static void on_message(void *m, void *res, gpointer u) {
    (void)m; (void)u;
    char *s = js_to_string(js_result_value(res));
    if (s && web_msg) web_msg(s);
    g_free(s);
}
static GtkWidget *on_create(void *v, void *action, gpointer u) {
    (void)u;
    void *(*request)(void *) = fn("webkit_navigation_action_get_request");
    const char *(*uri)(void *) = fn("webkit_uri_request_get_uri");
    gboolean (*user)(void *) = fn("webkit_navigation_action_is_user_gesture");
    if (user(action)) load_uri(v, uri(request(action)));
    return NULL;
}
bool pk_web_open(const char *title, const char *script, void (*msg)(const char *), const char **err) {
    if (!kit) kit = dlopen("libwebkit2gtk-4.1.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (!kit) kit = dlopen("libwebkit2gtk-4.0.so.37", RTLD_NOW | RTLD_GLOBAL);
    if (!kit) { *err = "install the package libwebkit2gtk-4.1-0 (webkit2gtk4.1 on Fedora)"; return false; }
    web_msg = msg;
    load_uri = fn("webkit_web_view_load_uri");
    load_html = fn("webkit_web_view_load_html");
    run_js = fn("webkit_web_view_run_javascript");
    js_result_value = fn("webkit_javascript_result_get_js_value");
    js_to_string = fn("jsc_value_to_string");
    void *(*manager_new)(void) = fn("webkit_user_content_manager_new");
    gboolean (*handler)(void *, const char *) = fn("webkit_user_content_manager_register_script_message_handler");
    void *(*script_new)(const char *, int, int, void *, void *) = fn("webkit_user_script_new");
    void (*script_add)(void *, void *) = fn("webkit_user_content_manager_add_script");
    void *(*policies)(const char *, ...) = fn("webkit_website_policies_new_with_policies");
    void *(*data_new)(const char *, ...) = fn("webkit_website_data_manager_new");
    void *(*context_new)(void *) = fn("webkit_web_context_new_with_website_data_manager");
    void *(*cookies)(void *) = fn("webkit_website_data_manager_get_cookie_manager");
    void (*cookies_keep)(void *, const char *, int) = fn("webkit_cookie_manager_set_persistent_storage");
    GType (*view_type)(void) = fn("webkit_web_view_get_type");
    if (!load_uri || !load_html || !run_js || !js_result_value || !js_to_string || !manager_new || !handler || !script_new || !script_add ||
        !policies || !data_new || !context_new || !cookies || !cookies_keep || !view_type) { *err = "this WebKitGTK version is not supported"; return false; }
    static void *ctx;
    if (!ctx) {
        char file[700];
        g_mkdir_with_parents(data_dir, 0700);
        void *data = data_new("base-data-directory", data_dir, "base-cache-directory", data_dir, NULL);
        snprintf(file, sizeof file, "%s/cookies.sqlite", data_dir);
        cookies_keep(cookies(data), file, 1);
        ctx = context_new(data);
    }
    void *m = manager_new();
    g_signal_connect(m, "script-message-received::pet", G_CALLBACK(on_message), NULL);
    handler(m, "pet");
    script_add(m, script_new(script, 0 /* all frames */, 0 /* at document start */, NULL, NULL));
    void *auto_ok = policies("autoplay", 0 /* allow */, NULL);
    web = g_object_new(view_type(), "web-context", ctx, "user-content-manager", m, "website-policies", auto_ok, NULL);
    g_signal_connect(web, "create", G_CALLBACK(on_create), NULL);
    web_wnd = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    char t[220];
    snprintf(t, sizeof t, "%s - %s", app_title, title);
    gtk_window_set_title(GTK_WINDOW(web_wnd), t);
    gtk_window_set_default_size(GTK_WINDOW(web_wnd), 960, 620);
    gtk_container_add(GTK_CONTAINER(web_wnd), web);
    g_signal_connect(web_wnd, "delete-event", G_CALLBACK(gtk_widget_hide_on_delete), NULL);
    gtk_widget_show(web);
    gtk_widget_realize(web_wnd);
    return true;
}
void pk_web_go(const char *url) { if (web) load_uri(web, url); }
void pk_web_page(const char *html) { if (web) load_html(web, html, "https://petplayer.example/"); }
void pk_web_js(const char *code) { if (web) run_js(web, code, NULL, NULL, NULL); }
void pk_web_show(bool show) {
    if (!web_wnd) return;
    if (show) gtk_window_present(GTK_WINDOW(web_wnd)); else gtk_widget_hide(web_wnd);
}
bool pk_web_visible(void) { return web_wnd && gtk_widget_get_visible(web_wnd); }
void pk_web_silence(bool on) { (void)on; }
void pk_web_close(void) {
    if (web_wnd) gtk_widget_destroy(web_wnd);
    web_wnd = web = NULL;
}
