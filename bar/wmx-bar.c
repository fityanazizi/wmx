/* wmx-bar - one line of text at the bottom of the primary monitor
 *
 *   w: 2  t: 01 : 20 : 44  d: 21/12/26  c:  7%  m: 5.1G  b: 85%
 *
 * It lies on the desktop like text: the window manager leaves it alone, its
 * background is the desktop's, and clicks go through to the desktop.  It
 * reserves its row, and keeps stalonetray at the right end of that row.
 */

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>
#include <X11/extensions/Xrandr.h>

#include <glob.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define FONT          "Cascadia Code:size=11"
#define WIDTH_PERCENT 75
#define PADDING       6         /* added to the font's height */
#define TRAY_CLASS    "stalonetray"

static Display *dpy;
static Window root, bar, tray;
static Atom traySelection;
static int randrEvent;
static XftFont *font;
static XftDraw *draw;
static XftColor black;
static GC gc;

static struct { int x, y, w, h; } monitor;
static int barWidth, barHeight, trayHeight;

static Atom currentDesktop, clientList;

static Atom atom(const char *name)
{
    return XInternAtom(dpy, name, False);
}

/* The tray can disappear at any time, so errors must not be fatal. */
static int onError(Display *d, XErrorEvent *e)
{
    char text[128];
    if (e->error_code == BadWindow || e->error_code == BadDrawable) return 0;
    XGetErrorText(d, e->error_code, text, sizeof(text));
    fprintf(stderr, "wmx-bar: X error: %s (request %d)\n", text,
            e->request_code);
    return 0;
}

/* Read a list of 32-bit values; free it with XFree.  NULL if missing. */
static unsigned long *getList(Atom property, Atom type, unsigned long *count)
{
    Atom actual;
    int format;
    unsigned long extra;
    unsigned char *data = NULL;

    *count = 0;
    if (XGetWindowProperty(dpy, root, property, 0, 4096, False, type, &actual,
                           &format, count, &extra, &data) != Success)
        return NULL;
    if (data && (format != 32 || *count == 0)) {
        XFree(data);
        data = NULL;
    }
    return (unsigned long *)data;
}

/* ---- text ---- */

static int workspace(void)
{
    unsigned long n, *value = getList(currentDesktop, XA_CARDINAL, &n);
    int number = 0;
    if (value) {
        number = (int)value[0] + 1;
        XFree(value);
    }
    return number;
}

static int cpuPercent(void)
{
    static unsigned long long lastBusy, lastTotal;
    static int percent;
    unsigned long long v[8] = { 0 }, total = 0, busy;
    FILE *f = fopen("/proc/stat", "r");
    int n;

    if (!f) return percent;
    n = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
               v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7);
    fclose(f);
    if (n < 4) return percent;

    for (int i = 0; i < 8; ++i) total += v[i];
    busy = total - v[3] - v[4]; /* idle and iowait */

    if (total > lastTotal && busy >= lastBusy) {
        percent = (int)((100 * (busy - lastBusy) + (total - lastTotal) / 2) /
                        (total - lastTotal));
        if (percent > 100) percent = 100;
    }
    lastBusy = busy;
    lastTotal = total;
    return percent;
}

static void memoryUsed(char *out, size_t size)
{
    char line[128];
    unsigned long long total = 0, available = 0, used;
    FILE *f = fopen("/proc/meminfo", "r");

    if (f) {
        while (fgets(line, sizeof(line), f)) {
            sscanf(line, "MemTotal: %llu", &total);
            if (sscanf(line, "MemAvailable: %llu", &available) == 1) break;
        }
        fclose(f);
    }

    used = total > available ? total - available : 0; /* KiB */
    if (used < 1024 * 1024) snprintf(out, size, "%lluM", used / 1024);
    else snprintf(out, size, "%.1fG", used / (1024.0 * 1024.0));
}

/* "  b: 85%", with "+" while charging; empty without a battery. */
static void battery(char *out, size_t size)
{
    glob_t found;
    int percent = -1;
    char status[32] = "", path[256];

    out[0] = '\0';
    if (glob("/sys/class/power_supply/BAT*", 0, NULL, &found) == 0) {
        for (size_t i = 0; i < found.gl_pathc && percent < 0; ++i) {
            FILE *f;
            snprintf(path, sizeof(path), "%s/capacity", found.gl_pathv[i]);
            if (!(f = fopen(path, "r"))) continue;
            if (fscanf(f, "%d", &percent) != 1) percent = -1;
            fclose(f);
            snprintf(path, sizeof(path), "%s/status", found.gl_pathv[i]);
            if (!(f = fopen(path, "r"))) continue;
            if (fscanf(f, "%31s", status) != 1) status[0] = '\0';
            fclose(f);
        }
        globfree(&found);
    }
    if (percent >= 0) {
        snprintf(out, size, "  b: %d%%%s", percent,
                 strcmp(status, "Charging") ? "" : "+");
    }
}

static char text[256];

static void updateText(void)
{
    char clock[64], memory[32], power[32], number[24] = "";
    time_t now = time(NULL);
    int w = workspace();

    if (w > 0) snprintf(number, sizeof(number), "w: %d  ", w);
    strftime(clock, sizeof(clock), "t: %H : %M : %S  d: %d/%m/%y",
             localtime(&now));
    memoryUsed(memory, sizeof(memory));
    battery(power, sizeof(power));
    snprintf(text, sizeof(text), "%s%s  c: %2d%%  m: %s%s", number, clock,
             cpuPercent(), memory, power);
}

static void redraw(void)
{
    XGlyphInfo size;
    const FcChar8 *s = (const FcChar8 *)text;
    int length = (int)strlen(text);

    XftTextExtentsUtf8(dpy, font, s, length, &size);
    XClearWindow(dpy, bar);
    XDrawLine(dpy, bar, gc, 0, 0, barWidth, 0);
    XftDrawStringUtf8(draw, &black, font, (barWidth - size.xOff) / 2,
                      1 + (barHeight - 1 - font->ascent - font->descent) / 2 +
                      font->ascent, s, length);
}

/* ---- position ---- */

static void readMonitor(void)
{
    int n = 0;
    XRRMonitorInfo *list = XRRGetMonitors(dpy, root, True, &n);

    if (list && n > 0) {
        int chosen = 0;
        for (int i = 0; i < n; ++i) if (list[i].primary) chosen = i;
        monitor.x = list[chosen].x;
        monitor.y = list[chosen].y;
        monitor.w = list[chosen].width;
        monitor.h = list[chosen].height;
    } else if (monitor.w == 0) {
        monitor.w = DisplayWidth(dpy, DefaultScreen(dpy));
        monitor.h = DisplayHeight(dpy, DefaultScreen(dpy));
    } /* else every output is off for now: stay */

    if (list) XRRFreeMonitors(list);
}

static void place(void)
{
    int row = trayHeight > barHeight ? trayHeight : barHeight;
    int below = DisplayHeight(dpy, DefaultScreen(dpy)) -
        (monitor.y + monitor.h); /* the X screen may go further down */
    long strut[12] = { 0 };

    barWidth = monitor.w * WIDTH_PERCENT / 100;
    XMoveResizeWindow(dpy, bar, monitor.x + (monitor.w - barWidth) / 2,
                      monitor.y + monitor.h - barHeight, barWidth, barHeight);

    strut[3] = below + row;
    strut[10] = monitor.x;
    strut[11] = monitor.x + monitor.w - 1;
    XChangeProperty(dpy, bar, atom("_NET_WM_STRUT_PARTIAL"), XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)strut, 12);
    XChangeProperty(dpy, bar, atom("_NET_WM_STRUT"), XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)strut, 4);
}

static void findTray(void)
{
    unsigned long n, *windows = getList(clientList, XA_WINDOW, &n);
    Window found = None;

    for (unsigned long i = 0; i < n && windows && !found; ++i) {
        XClassHint hint = { NULL, NULL };
        if (!XGetClassHint(dpy, windows[i], &hint)) continue;
        if (hint.res_class && !strcasecmp(hint.res_class, TRAY_CLASS))
            found = windows[i];
        if (hint.res_name) XFree(hint.res_name);
        if (hint.res_class) XFree(hint.res_class);
    }
    if (windows) XFree(windows);

    if (found && found != tray)
        XSelectInput(dpy, found, StructureNotifyMask);
    tray = found;
}

/*
 * Icons bridged by snixembed can stay at their original size (Tailscale: 200
 * pixels), so that only an empty part shows. Shrink them to their slot.
 */
static void fitIcons(void)
{
    Window ignored, *slots, *icons;
    unsigned int nSlots, nIcons;
    XWindowAttributes slot, icon;

    if (!tray || !XQueryTree(dpy, tray, &ignored, &ignored, &slots, &nSlots))
        return;

    for (unsigned int i = 0; i < nSlots; ++i) {
        if (!XGetWindowAttributes(dpy, slots[i], &slot) || slot.width <= 1 ||
            !XQueryTree(dpy, slots[i], &ignored, &ignored, &icons, &nIcons))
            continue;
        for (unsigned int j = 0; j < nIcons; ++j)
            if (XGetWindowAttributes(dpy, icons[j], &icon) &&
                (icon.width > slot.width || icon.height > slot.height))
                XResizeWindow(dpy, icons[j], slot.width, slot.height);
        if (icons) XFree(icons);
    }
    if (slots) XFree(slots);
}

/*
 * The tray sometimes loses an icon while it is being added. The icon is then
 * an unmapped top-level window that still asks to be shown; dock it again.
 * If that keeps failing the tray has a stale entry for it, and only a new tray
 * helps: disconnect it once per icon, and systemd starts it again.
 */
static void redockIcons(void)
{
    Atom info = XInternAtom(dpy, "_XEMBED_INFO", False);
    Window owner = XGetSelectionOwner(dpy, traySelection);
    Window ignored, *windows, lost = None;
    unsigned int n;
    static Window lastLost, gaveUp;
    static int tries;

    if (!owner || !XQueryTree(dpy, root, &ignored, &ignored, &windows, &n))
        return;

    for (unsigned int i = 0; i < n; ++i) {
        XWindowAttributes attr;
        Atom type;
        int format;
        unsigned long count, left;
        unsigned char *data = NULL;

        if (!XGetWindowAttributes(dpy, windows[i], &attr) ||
            attr.map_state != IsUnmapped ||
            XGetWindowProperty(dpy, windows[i], info, 0, 2, False, info,
                               &type, &format, &count, &left, &data) != Success)
            continue;

        /* The second value holds the flags, bit 0 is XEMBED_MAPPED. */
        if (data && format == 32 && count == 2 &&
            (((unsigned long *)data)[1] & 1)) {
            XEvent e;
            memset(&e, 0, sizeof(e));
            e.xclient.type = ClientMessage;
            e.xclient.window = owner;
            e.xclient.message_type =
                XInternAtom(dpy, "_NET_SYSTEM_TRAY_OPCODE", False);
            e.xclient.format = 32;
            e.xclient.data.l[0] = CurrentTime;
            e.xclient.data.l[1] = 0;    /* SYSTEM_TRAY_REQUEST_DOCK */
            e.xclient.data.l[2] = (long)windows[i];
            XSendEvent(dpy, owner, False, NoEventMask, &e);
            if (!lost && windows[i] != gaveUp) lost = windows[i];
        }
        if (data) XFree(data);
    }
    if (windows) XFree(windows);

    tries = lost && lost == lastLost ? tries + 1 : 0;
    lastLost = lost;
    if (tries >= 3) {
        fprintf(stderr, "wmx-bar: icon 0x%lx stays lost, restarting the tray\n",
                lost);
        gaveUp = lost;
        tries = 0;
        XKillClient(dpy, owner);
    }
}

/* Put the tray in the corner again if it has moved, grown or shrunk. */
static void placeTray(void)
{
    Window ignored;
    int x, y, wantedX, wantedY, height = 0;
    unsigned int w, h, border, depth;

    if (tray && XGetGeometry(dpy, tray, &ignored, &x, &y, &w, &h, &border,
                             &depth) &&
        XTranslateCoordinates(dpy, tray, root, 0, 0, &x, &y, &ignored)) {
        wantedX = monitor.x + monitor.w - (int)w;
        wantedY = monitor.y + monitor.h - (int)h;
        if (x != wantedX || y != wantedY)
            XMoveWindow(dpy, tray, wantedX, wantedY);
        height = (int)h;
    }

    if (height != trayHeight) {
        trayHeight = height;
        place();
    }
}

/* ---- main ---- */

static int untilNextSecond(void)
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return 1000 - (int)(now.tv_nsec / 1000000) + 1;
}

int main(void)
{
    XSetWindowAttributes wa;
    XClassHint hint = { "wmx-bar", "wmx-bar" };
    Atom type;
    int screen, errorBase;
    time_t drawn = 0;
    char name[32];

    if (!(dpy = XOpenDisplay(NULL))) {
        fprintf(stderr, "wmx-bar: can't open display\n");
        return 1;
    }
    XSetErrorHandler(onError);
    screen = DefaultScreen(dpy);
    root = RootWindow(dpy, screen);
    currentDesktop = atom("_NET_CURRENT_DESKTOP");
    clientList = atom("_NET_CLIENT_LIST");

    if (!(font = XftFontOpenName(dpy, screen, FONT))) {
        fprintf(stderr, "wmx-bar: can't open a font\n");
        return 1;
    }
    barHeight = font->ascent + font->descent + PADDING;

    wa.override_redirect = True;
    wa.background_pixmap = ParentRelative;
    wa.event_mask = ExposureMask;
    bar = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, CopyFromParent, InputOutput,
                        CopyFromParent,
                        CWOverrideRedirect | CWBackPixmap | CWEventMask, &wa);
    XStoreName(dpy, bar, "wmx-bar");
    XSetClassHint(dpy, bar, &hint);
    type = atom("_NET_WM_WINDOW_TYPE_DOCK");
    XChangeProperty(dpy, bar, atom("_NET_WM_WINDOW_TYPE"), XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)&type, 1);

    gc = XCreateGC(dpy, bar, 0, NULL);
    XSetForeground(dpy, gc, BlackPixel(dpy, screen));
    draw = XftDrawCreate(dpy, bar, DefaultVisual(dpy, screen),
                         DefaultColormap(dpy, screen));
    XftColorAllocName(dpy, DefaultVisual(dpy, screen),
                      DefaultColormap(dpy, screen), "black", &black);

    XSelectInput(dpy, root, PropertyChangeMask);
    if (XRRQueryExtension(dpy, &randrEvent, &errorBase)) {
        XRRSelectInput(dpy, root, RRScreenChangeNotifyMask |
                       RRCrtcChangeNotifyMask | RROutputChangeNotifyMask);
    } else randrEvent = -1;

    readMonitor();
    place();
    XLowerWindow(dpy, bar);
    XMapWindow(dpy, bar);
    snprintf(name, sizeof(name), "_NET_SYSTEM_TRAY_S%d", DefaultScreen(dpy));
    traySelection = XInternAtom(dpy, name, False);
    findTray();
    placeTray();

    for (;;) {

        Bool paint = False, moved = False, newTray = False,
            checkTray = False;

        while (XPending(dpy)) {
            XEvent e;
            XNextEvent(dpy, &e);

            if (randrEvent >= 0 && e.type >= randrEvent &&
                e.type <= randrEvent + RRNotify) {
                XRRUpdateConfiguration(&e);
                moved = True;
            } else if (e.type == Expose) {
                paint = True;
            } else if (e.type == PropertyNotify && e.xproperty.window == root) {
                if (e.xproperty.atom == currentDesktop) drawn = 0;
                if (e.xproperty.atom == clientList) newTray = True;
            } else if (e.type == ConfigureNotify && e.xconfigure.window == tray) {
                checkTray = True;
            }
        }

        if (moved) {
            readMonitor();
            place();
            paint = checkTray = True;
        }
        if (newTray) findTray();
        if (newTray || checkTray) placeTray();

        if (time(NULL) != drawn) {
            drawn = time(NULL);
            updateText();
            if (tray) placeTray();
            fitIcons();
            if (drawn % 3 == 0) redockIcons();
            paint = True;
        }
        if (paint) redraw();
        XFlush(dpy);

        if (!XPending(dpy)) {
            struct pollfd fd = { ConnectionNumber(dpy), POLLIN, 0 };
            poll(&fd, 1, untilNextSecond());
        }
    }
}
