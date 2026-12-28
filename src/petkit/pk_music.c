/* Background music from any website, played by the system's own browser engine.
 * YouTube links use YouTube's official embedded player; every other site opens as itself,
 * and player.js works its video or audio. */
#include "pk.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Music music;
static bool verbose;

static void host_of(const char *url, char *out, int size) {
    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    int n = (int)strcspn(p, "/?#");
    for (int i = 0; i < n; i++) if (p[i] == '@') { p += i + 1; n -= i + 1; i = -1; }
    n = (int)fmin(n, strcspn(p, ":"));
    if (n >= size) n = size - 1;
    for (int i = 0; i < n; i++) out[i] = (char)tolower((unsigned char)p[i]);
    out[n > 0 ? n : 0] = 0;
}
static bool host_is(const char *host, const char *domain) {
    size_t a = strlen(host), b = strlen(domain);
    return a >= b && !strcmp(host + a - b, domain) && (a == b || host[a - b - 1] == '.');
}

/* Accepts a link, a link inside shared text ("[title] https://b23.tv/..."), a link without
 * https://, or a bare Bilibili number (BV..., av...). */
bool music_parse(const char *text, char *url, int size) {
    const char *p = NULL;
    for (const char *q = text; *q && !p; q++)
        if (!strncmp(q, "https://", 8) || !strncmp(q, "http://", 7)) p = q;
    char word[2048];
    if (!p) {
        while (isspace((unsigned char)*text)) text++;
        int n = (int)strcspn(text, " \t\r\n");
        if (n < 4 || n >= (int)sizeof word || text[n + strspn(text + n, " \t\r\n")]) return false;
        memcpy(word, text, (size_t)n);
        word[n] = 0;
        bool bv = !strncmp(word, "BV", 2) && n == 12, av = !strncmp(word, "av", 2) && strspn(word + 2, "0123456789") == (size_t)n - 2;
        for (int i = 0; bv && i < n; i++) bv = isalnum((unsigned char)word[i]);
        if (bv || av) { snprintf(url, (size_t)size, "https://www.bilibili.com/video/%s/", word); return true; }
        if (strstr(word, "://") || !strchr(word, '.') || strchr(word, '@') || strchr(word, '\\')) return false;
        snprintf(url, (size_t)size, "https://%s", word);
    } else {
        int n = 0;
        while (p[n] && (unsigned char)p[n] > ' ' && (unsigned char)p[n] < 128 && !strchr("\"<>\\^`{|}", p[n])) n++;
        if (n >= size) return false;
        memcpy(url, p, (size_t)n);
        url[n] = 0;
    }
    char host[256];
    host_of(url, host, sizeof host);
    char *dot = strrchr(host, '.');
    return dot && dot != host && strlen(dot) > 2 && strspn(host, "abcdefghijklmnopqrstuvwxyz0123456789.-") == strlen(host);
}

const char *music_site(const char *url) {
    static const char *const known[][2] = {
        {"youtube.com", "YouTube"}, {"youtu.be", "YouTube"}, {"youtube-nocookie.com", "YouTube"}, {"bilibili.com", "Bilibili"},
        {"b23.tv", "Bilibili"}, {"music.163.com", "NetEase Music"}, {"163cn.tv", "NetEase Music"}, {"y.qq.com", "QQ Music"},
        {"spotify.com", "Spotify"}, {"soundcloud.com", "SoundCloud"}, {"vimeo.com", "Vimeo"}, {"dailymotion.com", "Dailymotion"},
        {"music.apple.com", "Apple Music"}, {"bandcamp.com", "Bandcamp"}, {"twitch.tv", "Twitch"}, {"nicovideo.jp", "Niconico"},
        {"mixcloud.com", "Mixcloud"}, {"archive.org", "Internet Archive"}};
    char host[256];
    host_of(url, host, sizeof host);
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) if (host_is(host, known[i][0])) return known[i][1];
    return "";
}

/* letters, digits, - and _ only, so it is safe to put in the page */
static void query(const char *url, const char *key, char *out, int size) {
    out[0] = 0;
    size_t k = strlen(key);
    for (const char *p = strchr(url, '?'); p; p = strchr(p + 1, '&'))
        if (!strncmp(p + 1, key, k) && p[1 + k] == '=') {
            p += k + 2;
            int n = 0;
            while (n < size - 1 && (isalnum((unsigned char)p[n]) || p[n] == '-' || p[n] == '_')) { out[n] = p[n]; n++; }
            out[n] = 0;
            return;
        }
}
static bool youtube(const char *url, char *video, char *list, int size) {
    if (strcmp(music_site(url), "YouTube")) return false;
    query(url, "v", video, size);
    query(url, "list", list, size);
    static const char *const at[] = {"youtu.be/", "/embed/", "/shorts/", "/live/"};
    for (int i = 0; !video[0] && i < 4; i++) {
        const char *p = strstr(url, at[i]);
        if (!p) continue;
        p += strlen(at[i]);
        int n = 0;
        while (n < size - 1 && (isalnum((unsigned char)p[n]) || p[n] == '-' || p[n] == '_')) { video[n] = p[n]; n++; }
        video[n] = 0;
    }
    return video[0] || list[0];
}

bool music_has_source(void) { return music.url[0] != 0; }

void music_init(const char *default_url) {
    char v[16];
    music.default_url = default_url;
    pk_get_str("music/url", default_url, music.url, sizeof music.url);
    char ok[2048];
    if (music.url[0] && !music_parse(music.url, ok, sizeof ok)) music.url[0] = 0;
    music.volume = (int)pk_clamp(pk_get_int("music/volume", 60), 0, 100);
    pk_get_str("music/enabled", "true", v, sizeof v);
    music.enabled = !strcmp(v, "true");
    music.want = true;
}

static void push(void) {
    char js[200];
    snprintf(js, sizeof js, "window.__petSet&&__petSet(%s,%d,%s)", music.want ? "true" : "false", music.volume,
             music.muted ? "true" : "false");
    if (music.open) pk_web_js(js);
}
/* SoundCloud's own page asks visitors to sign in, its embedded player doesn't */
static bool soundcloud(const char *url, char *out, size_t size) {
    const char *p = strstr(url, "soundcloud.com/");
    if (!p || strstr(url, "w.soundcloud.com") || strstr(url, "on.soundcloud.com")) return false;
    p += 15;
    size_t n = strcspn(p, "?#");
    if (!memchr(p, '/', n) || !strncmp(p, "you/", 4) || !strncmp(p, "search/", 7) || !strncmp(p, "charts/", 7)) return false;
    size_t k = (size_t)snprintf(out, size, "https://w.soundcloud.com/player/?visual=true&auto_play=true&url=https%%3A%%2F%%2Fsoundcloud.com%%2F");
    for (size_t i = 0; i < n && k + 4 < size; i++)
        k += (size_t)snprintf(out + k, size - k, p[i] == '/' ? "%%2F" : "%c", p[i]);
    return true;
}
static void load(void) {
    char embed[1400];
    char video[80], list[120];
    music.ready = music.playing = false;
    music.title[0] = music.err[0] = 0;
    music.idx = music.n = 0;
    music.opened_at = pk_now();
    if (!youtube(music.url, video, list, sizeof video)) { pk_web_go(soundcloud(music.url, embed, sizeof embed) ? embed : music.url); return; }
    const PkAsset *a = pk_asset("youtube.html");
    size_t n = (size_t)(a->end - a->data);
    char *html = malloc(n + 400), *o = html;
    for (const char *p = (const char *)a->data, *e = p + n; p < e;) {
        const char *put = e - p > 7 && !strncmp(p, "@VIDEO@", 7) ? video : e - p > 6 && !strncmp(p, "@LIST@", 6) ? list : NULL;
        if (put) { o += sprintf(o, "%s", put); p += put == video ? 7 : 6; }
        else *o++ = *p++;
    }
    *o = 0;
    pk_web_page(html);
    free(html);
}

/* player.js sends tab-separated lines: "S" is the state once a second, "U" something the
 * person did in the player window. Pages can't do anything with this but show a wrong title. */
static void on_message(const char *msg) {
    char buf[1400], *f[12] = {0};
    int n = 0;
    snprintf(buf, sizeof buf, "%s", msg);
    for (char *p = buf; p && n < 12;) {
        f[n++] = p;
        p = strchr(p, '\t');
        if (p) *p++ = 0;
    }
    if (verbose) { printf("%.1f %s\n", pk_now() - music.opened_at, msg); fflush(stdout); }
    if (n >= 3 && !strcmp(f[0], "U")) {
        if (!strcmp(f[1], "want")) music.want = atoi(f[2]) != 0;
        if (!strcmp(f[1], "vol")) { music.volume = (int)pk_clamp(atoi(f[2]), 0, 100); pk_set_int("music/volume", music.volume); }
        return;
    }
    if (n < 11 || strcmp(f[0], "S")) return;
    int state = atoi(f[2]);
    music.heard_at = pk_now();
    music.ready = atoi(f[1]) != 0;
    music.playing = music.ready && (state == 1 || state == 3);
    music.idx = atoi(f[5]);
    music.n = atoi(f[6]);
    snprintf(music.title, sizeof music.title, "%s", f[9]);
    snprintf(music.err, sizeof music.err, "%s", f[10]);
    if (atoi(f[3]) != music.volume || (atoi(f[4]) != 0) != music.muted || (atoi(f[7]) != 0) != music.want) push();
}

void music_start(void) {
    if (music.open || !music.enabled || !music_has_source()) return;
    const PkAsset *a = pk_asset("player.js");
    size_t n = (size_t)(a->end - a->data);
    char *js = malloc(n + 1);
    memcpy(js, a->data, n);
    js[n] = 0;
    const char *err = NULL;
    music.open = pk_web_open("Music", js, on_message, &err);
    free(js);
    if (!music.open) { snprintf(music.err, sizeof music.err, "%s", err ? err : "no web player"); return; }
    load();
}
static void stop(void) {
    if (music.open) pk_web_close();
    music.open = music.ready = music.playing = false;
    music.title[0] = 0;
}
void music_play(void) { music.want = true; if (!music.open) music_start(); push(); }
void music_pause(void) { music.want = false; music.playing = false; push(); }
void music_toggle(void) { if (music.playing) music_pause(); else music_play(); }
void music_next(void) { if (music.open) pk_web_js("window.__petSkip&&__petSkip(1)"); }
void music_prev(void) { if (music.open) pk_web_js("window.__petSkip&&__petSkip(-1)"); }
void music_volume(int d) {
    music.volume = (int)pk_clamp(music.volume + d, 0, 100);
    music.muted = false;
    pk_set_int("music/volume", music.volume);
    push();
}
void music_mute(void) { music.muted = !music.muted; push(); }
void music_set_url(const char *url) {
    char u[2048];
    snprintf(u, sizeof u, "%s", url);
    snprintf(music.url, sizeof music.url, "%s", u);
    pk_set_str("music/url", music.url);
    music.want = true;
    if (!music_has_source()) stop();
    else if (!music.open) music_start();
    else load();
}
void music_enable(bool on) {
    music.enabled = on;
    pk_set_str("music/enabled", on ? "true" : "false");
    if (on) music_start(); else stop();
}
void music_toggle_window(void) {
    if (!music.open) music_start();
    if (music.open) pk_web_show(!pk_web_visible());
}
void music_step(void) {
    if (music.open && music.ready && pk_now() - music.heard_at > 8) music.ready = music.playing = false;
}

void music_ask(const char *title, const char *what) {
    char text[2048], url[2048], prompt[500];
    snprintf(text, sizeof text, "%s", music.url);
    snprintf(prompt, sizeof prompt, "%s\n\nYouTube, Bilibili, SoundCloud, NetEase Music, Vimeo, Spotify and most other sites work. "
             "To sign in to a site, choose Music > Show player.", what);
    while (pk_ask(title, prompt, text, sizeof text)) {
        bool blank = text[strspn(text, " \t\r\n")] == 0;
        if (blank) return;
        if (music_parse(text, url, sizeof url)) {
            if (!music.enabled) { music.enabled = true; pk_set_str("music/enabled", "true"); }
            music_set_url(url);
            return;
        }
        pk_message(title, "That doesn't look like a web link. Copy the address of the video, song or playlist and paste it here.");
    }
}

void music_line(char *out, int size, const char *hint) {
    double waited = pk_now() - music.opened_at;
    if (!music.enabled) snprintf(out, (size_t)size, "Music off (right-click > Music)");
    else if (!music_has_source()) snprintf(out, (size_t)size, "%s", hint);
    else if (music.err[0] && !music.playing) snprintf(out, (size_t)size, "Music unavailable (%s)", music.err);
    else if (!music.ready && music.open && waited > 25) snprintf(out, (size_t)size, "Nothing is playing yet: right-click > Music > Show player");
    else if (!music.ready) snprintf(out, (size_t)size, "Loading music...");
    else {
        char pre[40] = "";
        if (music.n > 1) snprintf(pre, sizeof pre, "%d/%d  ", music.idx, music.n);
        snprintf(out, (size_t)size, "%s%s%s", music.muted ? "[muted]  " : "", pre, music.title[0] ? music.title : "...");
    }
}

void music_menu(PkMenu *mu, bool study) {
    pk_menu_check(mu, "Music on", MC_ON, music.enabled);
    if (!music.enabled) return;
    if (!music_has_source()) {
        pk_menu_sep(mu);
        pk_menu_add(mu, "Add music (paste a link)...", MC_ADD);
        return;
    }
    char vol[60];
    snprintf(vol, sizeof vol, "Volume up  (%d%%)", music.volume);
    pk_menu_sep(mu);
    pk_menu_add(mu, music.playing ? "Pause" : "Play", MC_TOGGLE);
    pk_menu_add(mu, "Next song", MC_NEXT);
    pk_menu_add(mu, "Previous song", MC_PREV);
    pk_menu_add(mu, music.muted ? "Unmute" : "Mute", MC_MUTE);
    pk_menu_add(mu, vol, MC_UP);
    pk_menu_add(mu, "Volume down", MC_DOWN);
    pk_menu_sep(mu);
    pk_menu_add(mu, music.open && pk_web_visible() ? "Hide player" : "Show player", MC_SHOW);
    pk_menu_add(mu, "Change music (paste a link)...", MC_ADD);
    if (study) pk_menu_add(mu, "Remove music", MC_REMOVE);
    else pk_menu_add(mu, "Reset to default music", MC_DEFAULT);
}
bool music_command(int id) {
    switch (id) {
    case MC_ON: music_enable(!music.enabled); return true;
    case MC_ADD: music_ask("Music", "Paste a link to a video, song or playlist:"); return true;
    case MC_TOGGLE: music_toggle(); return true;
    case MC_NEXT: music_next(); return true;
    case MC_PREV: music_prev(); return true;
    case MC_MUTE: music_mute(); return true;
    case MC_UP: music_volume(10); return true;
    case MC_DOWN: music_volume(-10); return true;
    case MC_SHOW: music_toggle_window(); return true;
    case MC_REMOVE: music_set_url(""); return true;
    case MC_DEFAULT: music_set_url(music.default_url); return true;
    }
    return false;
}

void music_button(int b) {
    if (!music.open) music_start();
    switch (b) {
    case B_PREV: music_prev(); break;
    case B_PLAY: music_toggle(); break;
    case B_NEXT: music_next(); break;
    case B_MUTE: music_mute(); break;
    case B_DOWN: music_volume(-10); break;
    case B_UP: music_volume(10); break;
    }
}
static void tri(Cv *c, double x, double y, double a, double b, double d, double e, double f, double g) {
    plutovg_canvas_move_to(c, (float)(x + a), (float)(y + b));
    plutovg_canvas_line_to(c, (float)(x + d), (float)(y + e));
    plutovg_canvas_line_to(c, (float)(x + f), (float)(y + g));
    plutovg_canvas_close_path(c);
}
static void line(Cv *c, double x1, double y1, double x2, double y2) {
    plutovg_canvas_move_to(c, (float)x1, (float)y1);
    plutovg_canvas_line_to(c, (float)x2, (float)y2);
}
void music_icon(Cv *c, int which, Rect r, unsigned argb) {
    double x = r.x + r.w / 2, y = r.y + r.h / 2;
    float X = (float)x, Y = (float)y;
    pk_color(c, argb);
    plutovg_canvas_new_path(c);
    if (which == B_PLAY && music.playing) {
        plutovg_canvas_rect(c, X - 5, Y - 6, 3.5f, 12);
        plutovg_canvas_rect(c, X + 1.5f, Y - 6, 3.5f, 12);
    } else if (which == B_PLAY) tri(c, x, y, -4, -6.5, -4, 6.5, 6.5, 0);
    else if (which == B_NEXT) { tri(c, x, y, -6, -5.5, -6, 5.5, 2, 0); plutovg_canvas_rect(c, X + 2.5f, Y - 5.5f, 2.5f, 11); }
    else if (which == B_PREV) { tri(c, x, y, 6, -5.5, 6, 5.5, -2, 0); plutovg_canvas_rect(c, X - 5, Y - 5.5f, 2.5f, 11); }
    else { plutovg_canvas_rect(c, X - 7, Y - 3, 3.5f, 6); tri(c, x, y, -4, -3, 1, -7, 1, 7); plutovg_canvas_line_to(c, X - 4, Y + 3); }
    if (which >= B_MUTE) {
        plutovg_canvas_new_path(c);
        plutovg_canvas_rect(c, X - 7, Y - 3, 3.5f, 6);
        plutovg_canvas_move_to(c, X - 4, Y - 3); plutovg_canvas_line_to(c, X + 1, Y - 7);
        plutovg_canvas_line_to(c, X + 1, Y + 7); plutovg_canvas_line_to(c, X - 4, Y + 3); plutovg_canvas_close_path(c);
    }
    plutovg_canvas_fill(c);
    if (which < B_MUTE) return;
    plutovg_canvas_set_line_width(c, 1.4f);
    if (which == B_MUTE && music.muted) { line(c, x + 3, y - 3, x + 8, y + 3); line(c, x + 8, y - 3, x + 3, y + 3); }
    else if (which == B_MUTE) {
        plutovg_canvas_arc(c, X + 1.5f, Y, 3.7f, -1.05f, 1.05f, false);
        plutovg_canvas_stroke(c);
        plutovg_canvas_arc(c, X + 2, Y, 6.2f, -1.05f, 1.05f, false);
    } else {
        line(c, x + 3.5, y, x + 8.5, y);
        if (which == B_UP) line(c, x + 6, y - 2.5, x + 6, y + 2.5);
    }
    plutovg_canvas_stroke(c);
}

/* ------------------------------------------------------------------ --test-link */
static double test_end, test_pause_at;
static int test_stage;
static void test_step(double dt) {
    (void)dt;
    double t = pk_now();
    if (test_stage == 0 && music.playing && test_pause_at == 0) test_pause_at = t + 6;
    if (test_stage == 0 && test_pause_at && t > test_pause_at) { printf("-- pause\n"); music_pause(); test_stage = 1; }
    if (test_stage == 1 && t > test_pause_at + 3) { printf("-- play, volume 30\n"); music.volume = 30; music_play(); test_stage = 2; }
    if (test_stage == 2 && t > test_pause_at + 6) { printf("-- next\n"); music_next(); test_stage = 3; }
    if (t > test_end) pk_quit();
}
int music_test(int argc, char **argv) {
    verbose = true;
    memset(&music, 0, sizeof music);
    music.enabled = music.want = true;
    music.volume = 60;
    if (argc < 3 || !music_parse(argv[2], music.url, sizeof music.url)) { printf("not a link\n"); return 2; }
    printf("%s -> %s [%s]\n", argv[2], music.url, music_site(music.url));
    pk_web_silence(true);
    music_start();
    if (!music.open) { printf("no player: %s\n", music.err); return 3; }
    if (argc > 4) pk_web_show(true);
    test_end = pk_now() + (argc > 3 ? atof(argv[3]) : 35);
    pk_run(test_step);
    printf("RESULT %s ready=%d playing=%d stage=%d title=%s\n", music.url, music.ready, music.playing, test_stage, music.title);
    return test_stage >= 2 && music.ready ? 0 : 1;
}
