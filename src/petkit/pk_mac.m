/* macOS: borderless panels, menus, preferences, and WebKit (part of macOS) for music. */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <WebKit/WebKit.h>
#include <math.h>
#include <mach/mach_time.h>
#define Rect PetRect        /* the Mac headers have a Rect of their own */
#include "pk.h"

static NSString *str(const char *s) { NSString *n = [NSString stringWithUTF8String:s]; return n ? n : @""; }
static double screen_h(void) { return NSScreen.screens.firstObject.frame.size.height; }   /* y runs upwards on a Mac */

@interface PetView : NSView { @public struct PkWin *owner; }
@end
@interface PetPanel : NSPanel
@end
@implementation PetPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (NSRect)constrainFrameRect:(NSRect)r toScreen:(NSScreen *)s { (void)s; return r; }
@end
struct PkWin {
    __strong PetPanel *panel;
    __strong PetView *view;
    int w, h;
    PkPaint paint;
    PkEventFn ev;
    bool dirty, hand;
    struct PkWin *next;
};
static struct PkWin *wins;
static NSString *app_title;
static NSUserDefaults *prefs;

double pk_scale(void) { double s = NSScreen.screens.firstObject.backingScaleFactor; return s > 0 ? s : 1; }
double pk_now(void) { return NSProcessInfo.processInfo.systemUptime; }
Rect pk_workarea(void) {
    NSRect r = NSScreen.screens.firstObject.visibleFrame;
    return (Rect){r.origin.x, screen_h() - r.origin.y - r.size.height, r.size.width, r.size.height};
}
Pt pk_cursor(void) { NSPoint p = NSEvent.mouseLocation; return (Pt){p.x, screen_h() - p.y}; }
void pk_beep(void) { NSBeep(); }
int pk_double_click_ms(void) { return (int)(NSEvent.doubleClickInterval * 1000); }

@implementation PetView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { (void)e; return YES; }
- (void)send:(PkEvType)t event:(NSEvent *)e {
    if (!owner->ev) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    Pt g = pk_cursor();
    PkEvent k = {t, p.x, p.y, g.x, g.y};
    owner->ev(&k);
}
- (void)mouseDown:(NSEvent *)e {
    if (e.modifierFlags & NSEventModifierFlagControl) { [self send:PK_MENU event:e]; return; }
    [self send:e.clickCount && e.clickCount % 2 == 0 ? PK_DOUBLE : PK_DOWN event:e];
}
- (void)mouseUp:(NSEvent *)e { [self send:PK_UP event:e]; }
- (void)rightMouseDown:(NSEvent *)e { [self send:PK_MENU event:e]; }
- (void)mouseDragged:(NSEvent *)e { [self send:PK_MOVE event:e]; }
- (void)mouseMoved:(NSEvent *)e {
    [self send:PK_MOVE event:e];
    [(owner->hand ? NSCursor.pointingHandCursor : NSCursor.arrowCursor) set];
}
- (void)mouseEntered:(NSEvent *)e { (void)e; }
- (void)mouseExited:(NSEvent *)e { [self send:PK_LEAVE event:e]; [NSCursor.arrowCursor set]; }
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea *a in self.trackingAreas.copy) [self removeTrackingArea:a];
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:self.bounds
        options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways owner:self userInfo:nil]];
}
@end

static void free_pixels(void *info, const void *data, size_t n) { (void)data; (void)n; plutovg_surface_destroy(info); }
static void present(struct PkWin *w) {
    w->dirty = false;
    double s = pk_scale();
    int pw = (int)ceil(w->w * s), ph = (int)ceil(w->h * s);
    Img *im = plutovg_surface_create(pw, ph);
    Cv *c = plutovg_canvas_create(im);
    plutovg_canvas_scale(c, (float)s, (float)s);
    w->paint(c);
    plutovg_canvas_destroy(c);
    size_t stride = (size_t)plutovg_surface_get_stride(im);
    CGDataProviderRef d = CGDataProviderCreateWithData(im, plutovg_surface_get_data(im), stride * (size_t)ph, free_pixels);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef g = CGImageCreate((size_t)pw, (size_t)ph, 8, 32, stride, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little,
                                 d, NULL, false, kCGRenderingIntentDefault);
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    w->view.layer.contentsScale = s;
    w->view.layer.contents = (__bridge id)g;
    [CATransaction commit];
    CGImageRelease(g);
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(d);
}
PkWin *pk_win_new(const char *title, int w, int h, bool through, PkPaint paint, PkEventFn ev) {
    struct PkWin *p = calloc(1, sizeof *p);
    NSRect r = NSMakeRect(0, 0, w, h);
    p->w = w; p->h = h; p->paint = paint; p->ev = ev;
    p->panel = [[PetPanel alloc] initWithContentRect:r styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                             backing:NSBackingStoreBuffered defer:NO];
    p->panel.title = str(title);
    p->panel.opaque = NO;
    p->panel.backgroundColor = NSColor.clearColor;
    p->panel.hasShadow = NO;
    p->panel.level = NSStatusWindowLevel;
    p->panel.hidesOnDeactivate = NO;
    p->panel.releasedWhenClosed = NO;
    p->panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorStationary | NSWindowCollectionBehaviorFullScreenAuxiliary;
    p->view = [[PetView alloc] initWithFrame:r];
    p->view->owner = p;
    p->view.wantsLayer = YES;
    p->panel.contentView = p->view;
    if (through) p->panel.ignoresMouseEvents = YES;
    p->next = wins;
    wins = p;
    return p;
}
void pk_win_move(PkWin *w, double x, double y) { [w->panel setFrameOrigin:NSMakePoint(x, screen_h() - y - w->h)]; }
void pk_win_show(PkWin *w, bool show) {
    if (show) { present(w); [w->panel orderFrontRegardless]; } else [w->panel orderOut:nil];
}
bool pk_win_visible(PkWin *w) { return w->panel.visible; }
void pk_win_raise(PkWin *w) { if (w->panel.visible) [w->panel orderFrontRegardless]; }
void pk_win_redraw(PkWin *w) { w->dirty = true; }
void pk_win_hand(PkWin *w, bool hand) { w->hand = hand; }

/* ------------------------------------------------------------------ main loop, menu, questions */
@interface PetHelper : NSObject <NSApplicationDelegate, NSWindowDelegate, WKScriptMessageHandler, WKUIDelegate>
@property NSInteger picked;
@end
static PetHelper *helper;
static void (*web_msg)(const char *);
static WKWebView *web;
static NSWindow *web_wnd;
static bool web_shown;
static void web_hide(void) {
    /* stays on screen but invisible, because WebKit slows down pages whose window is closed */
    web_shown = false;
    web_wnd.alphaValue = 0.01;
    web_wnd.ignoresMouseEvents = YES;
    web_wnd.level = NSNormalWindowLevel - 1;
    [web_wnd orderBack:nil];
}
@implementation PetHelper
- (void)pick:(NSMenuItem *)i { self.picked = i.tag; }
- (BOOL)windowShouldClose:(NSWindow *)w { (void)w; web_hide(); return NO; }
- (void)userContentController:(WKUserContentController *)c didReceiveScriptMessage:(WKScriptMessage *)m {
    (void)c;
    if ([m.body isKindOfClass:NSString.class] && web_msg) web_msg([m.body UTF8String]);
}
- (WKWebView *)webView:(WKWebView *)v createWebViewWithConfiguration:(WKWebViewConfiguration *)c
   forNavigationAction:(WKNavigationAction *)a windowFeatures:(WKWindowFeatures *)f {
    (void)c; (void)f;
    if (a.navigationType == WKNavigationTypeLinkActivated && a.request.URL) [v loadRequest:a.request];
    return nil;
}
@end
void pk_run(void (*step)(double)) {
    __block double last = pk_now();
    NSTimer *t = [NSTimer timerWithTimeInterval:1 / 60.0 repeats:YES block:^(NSTimer *x) {
        (void)x;
        double n = pk_now();
        step(n - last);
        last = n;
        for (struct PkWin *w = wins; w; w = w->next) if (w->dirty && w->panel.visible) present(w);
    }];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
    [NSApp run];
}
void pk_quit(void) {
    [NSApp stop:nil];
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0
                                    windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:YES];
}
static NSMenu *build_menu(PkMenu *m) {
    NSMenu *n = [[NSMenu alloc] init];
    n.autoenablesItems = NO;
    for (int i = 0; i < m->n; i++) {
        if (m->it[i].kind == PK_SEP) { [n addItem:NSMenuItem.separatorItem]; continue; }
        NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:str(m->it[i].label) action:@selector(pick:) keyEquivalent:@""];
        it.target = helper;
        it.tag = m->it[i].id;
        it.state = m->it[i].on ? NSControlStateValueOn : NSControlStateValueOff;
        it.enabled = m->it[i].id || m->it[i].kind == PK_SUB;
        if (m->it[i].kind == PK_SUB) it.submenu = build_menu(m->it[i].sub);
        [n addItem:it];
    }
    return n;
}
int pk_menu_run(PkMenu *m, PkWin *w) {
    (void)w;
    NSMenu *n = build_menu(m);
    pk_menu_free(m);
    helper.picked = 0;
    [n popUpMenuPositioningItem:nil atLocation:NSEvent.mouseLocation inView:nil];
    [NSRunLoop.mainRunLoop runMode:NSDefaultRunLoopMode beforeDate:NSDate.date];
    return (int)helper.picked;
}
void pk_message(const char *title, const char *text) {
    [NSApp activateIgnoringOtherApps:YES];
    NSAlert *a = [[NSAlert alloc] init];
    a.messageText = str(title);
    a.informativeText = str(text);
    [a runModal];
}
bool pk_ask(const char *title, const char *prompt, char *text, int size) {
    [NSApp activateIgnoringOtherApps:YES];
    NSAlert *a = [[NSAlert alloc] init];
    a.messageText = str(title);
    a.informativeText = str(prompt);
    [a addButtonWithTitle:@"OK"];
    [a addButtonWithTitle:@"Cancel"];
    NSTextField *f = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 380, 24)];
    f.stringValue = str(text);
    a.accessoryView = f;
    a.window.level = NSStatusWindowLevel + 1;
    a.window.initialFirstResponder = f;
    if ([a runModal] != NSAlertFirstButtonReturn) return false;
    snprintf(text, (size_t)size, "%s", f.stringValue.UTF8String);
    return true;
}

/* ------------------------------------------------------------------ settings (where the Python versions kept them) */
static NSString *pref(const char *key) { return [str(key) stringByReplacingOccurrencesOfString:@"/" withString:@"."]; }
void pk_get_str(const char *key, const char *def, char *out, int size) {
    NSString *v = [prefs stringForKey:pref(key)];
    snprintf(out, (size_t)size, "%s", v ? v.UTF8String : def);
}
int pk_get_int(const char *key, int def) { return [prefs objectForKey:pref(key)] ? (int)[prefs integerForKey:pref(key)] : def; }
void pk_set_str(const char *key, const char *v) { [prefs setObject:str(v) forKey:pref(key)]; }
void pk_set_int(const char *key, int v) { [prefs setInteger:v forKey:pref(key)]; }

bool pk_init(const char *org, const char *app, const char *title) {
    [NSApplication sharedApplication];
    if (!NSBundle.mainBundle.bundleIdentifier) [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    helper = [[PetHelper alloc] init];
    NSApp.delegate = helper;
    app_title = str(title);
    prefs = [[NSUserDefaults alloc] initWithSuiteName:[NSString stringWithFormat:@"com.%@.%@", str(org).lowercaseString, str(app)]];
    if (!prefs) prefs = NSUserDefaults.standardUserDefaults;
    /* an Edit menu, so that copy and paste work in the question box */
    NSMenu *bar = [[NSMenu alloc] init], *am = [[NSMenu alloc] init], *em = [[NSMenu alloc] initWithTitle:@"Edit"];
    [am addItemWithTitle:[@"Quit " stringByAppendingString:app_title] action:@selector(terminate:) keyEquivalent:@"q"];
    [em addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [em addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [em addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [em addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    [bar addItemWithTitle:@"" action:nil keyEquivalent:@""].submenu = am;
    [bar addItemWithTitle:@"Edit" action:nil keyEquivalent:@""].submenu = em;
    NSApp.mainMenu = bar;
    [NSApp finishLaunching];
    return true;
}

/* ------------------------------------------------------------------ WebKit */
bool pk_web_open(const char *title, const char *script, void (*msg)(const char *), const char **err) {
    (void)err;
    web_msg = msg;
    WKWebViewConfiguration *c = [[WKWebViewConfiguration alloc] init];
    c.mediaTypesRequiringUserActionForPlayback = WKAudiovisualMediaTypeNone;
    [c.userContentController addUserScript:[[WKUserScript alloc] initWithSource:str(script)
        injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:NO]];
    [c.userContentController addScriptMessageHandler:helper name:@"pet"];
    NSRect r = NSMakeRect(0, 0, 960, 620);
    web = [[WKWebView alloc] initWithFrame:r configuration:c];
    web.UIDelegate = helper;
    web.allowsBackForwardNavigationGestures = YES;
    /* some sites turn away browsers they don't recognise */
    web.customUserAgent = @"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.3 Safari/605.1.15";
    web_wnd = [[NSWindow alloc] initWithContentRect:r styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                            backing:NSBackingStoreBuffered defer:NO];
    web_wnd.releasedWhenClosed = NO;
    web_wnd.title = [NSString stringWithFormat:@"%@ - %@", app_title, str(title)];
    web_wnd.contentView = web;
    web_wnd.delegate = helper;
    [web_wnd center];
    web_hide();
    return true;
}
void pk_web_go(const char *url) {
    NSURL *u = [NSURL URLWithString:str(url)];
    if (u) [web loadRequest:[NSURLRequest requestWithURL:u]];
}
void pk_web_page(const char *html) { [web loadHTMLString:str(html) baseURL:[NSURL URLWithString:@"https://petplayer.example/"]]; }
void pk_web_js(const char *code) { [web evaluateJavaScript:str(code) completionHandler:nil]; }
void pk_web_show(bool show) {
    if (!web_wnd) return;
    if (!show) { web_hide(); return; }
    web_shown = true;
    web_wnd.alphaValue = 1;
    web_wnd.ignoresMouseEvents = NO;
    web_wnd.level = NSNormalWindowLevel;
    [NSApp activateIgnoringOtherApps:YES];
    [web_wnd makeKeyAndOrderFront:nil];
}
bool pk_web_visible(void) { return web_wnd && web_shown; }
void pk_web_silence(bool on) { (void)on; }
void pk_web_close(void) {
    [web stopLoading];
    [web.configuration.userContentController removeScriptMessageHandlerForName:@"pet"];
    [web loadHTMLString:@"" baseURL:nil];
    [web_wnd orderOut:nil];
    web_wnd.contentView = nil;
    web = nil;
    web_wnd = nil;
}
