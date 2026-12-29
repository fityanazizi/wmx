/* -*- c-basic-offset: 4 indent-tabs-mode: nil -*-  vi:set ts=8 sts=4 sw=4: */

// Which monitors there are, and how much of each one windows may use.
// "Monitor area" is the whole monitor; "work area" leaves out the rows
// reserved by bars and docks through _NET_WM_STRUT(_PARTIAL).

#include "Manager.h"
#include "Client.h"

#include <X11/Xmd.h>

static Boolean contains(const Area &a, const Area &b)
{
    return b.x >= a.x && b.y >= a.y &&
        b.x + b.w <= a.x + a.w && b.y + b.h <= a.y + a.h;
}

static int overlap(int a, int aLength, int b, int bLength)
{
    int start = a > b ? a : b;
    int end = a + aLength < b + bLength ? a + aLength : b + bLength;
    return end > start ? end - start : 0;
}

// The monitor containing a point, or else the closest one.
static int monitorAt(const Monitor *monitors, int count, int x, int y)
{
    int best = 0;
    double bestDistance = -1;

    for (int i = 0; i < count; ++i) {
        const Area &a = monitors[i].area;
        double dx = x < a.x ? a.x - x : x >= a.x + a.w ? x - (a.x + a.w - 1) : 0;
        double dy = y < a.y ? a.y - y : y >= a.y + a.h ? y - (a.y + a.h - 1) : 0;
        double distance = dx * dx + dy * dy;
        if (bestDistance < 0 || distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }

    return best;
}

void WindowManager::readMonitors()
{
    Monitor found[MAX_MONITORS];
    int count = 0, major = 0, minor = 0;

    if (m_randrEvent >= 0 && XRRQueryVersion(m_display, &major, &minor) &&
        (major > 1 || (major == 1 && minor >= 5))) {

        int n = 0;
        XRRMonitorInfo *info = XRRGetMonitors(m_display, m_root[0], True, &n);

        for (int i = 0; info && i < n && count < MAX_MONITORS; ++i) {
            if (info[i].width <= 0 || info[i].height <= 0) continue;
            found[count].name = info[i].name;
            found[count].area.x = info[i].x;
            found[count].area.y = info[i].y;
            found[count].area.w = info[i].width;
            found[count].area.h = info[i].height;
            if (info[i].primary && count > 0) { // the primary goes first
                Monitor m = found[0];
                found[0] = found[count];
                found[count] = m;
            }
            ++count;
        }

        if (info) XRRFreeMonitors(info);

        // every output is off: they will be back, so leave windows alone
        if (count == 0 && m_monitorCount > 0) return;
    }

    if (count == 0) {
        found[0].name = None;
        found[0].area.x = found[0].area.y = 0;
        found[0].area.w = DisplayWidth(m_display, m_screenNumber);
        found[0].area.h = DisplayHeight(m_display, m_screenNumber);
        count = 1;
    }

    // Mirrored monitors overlap: keep the smallest, which is visible on all.
    for (int i = 0; i < count; ++i) {
        for (int j = 0; j < count; ++j) {
            if (i == j || !contains(found[i].area, found[j].area)) continue;
            if (i < j && contains(found[j].area, found[i].area)) continue;
            for (int k = i; k < count - 1; ++k) found[k] = found[k + 1];
            --count;
            --i;
            break;
        }
    }

    for (int i = 0; i < count; ++i) {
        m_monitors[i] = found[i];
        fprintf(stderr, "wmx: monitor %d is %dx%d+%d+%d\n", i, found[i].area.w,
                found[i].area.h, found[i].area.x, found[i].area.y);
    }
    m_monitorCount = count;
}

Area WindowManager::monitorArea(int x, int y)
{
    return m_monitors[monitorAt(m_monitors, m_monitorCount, x, y)].area;
}

Area WindowManager::pointerMonitorArea()
{
    Window w1, w2;
    int x = 0, y = 0, wx, wy;
    unsigned int state;

    XQueryPointer(m_display, m_root[0], &w1, &w2, &x, &y, &wx, &wy, &state);
    return monitorArea(x, y);
}

Area WindowManager::workArea(int x, int y)
{
    return usableArea(monitorArea(x, y));
}

Area WindowManager::usableArea(const Area &monitor)
{
    int sw = DisplayWidth(m_display, m_screenNumber);
    int sh = DisplayHeight(m_display, m_screenNumber);
    int left = monitor.x, right = monitor.x + monitor.w;
    int top = monitor.y, bottom = monitor.y + monitor.h;

    // Struts are measured from the edges of the whole X screen, so one may
    // reach across other monitors.  If it would take half of this monitor or
    // more, it belongs to a bar on another one.

    for (int i = 0; i < m_strutCount; ++i) {
        const long *s = m_struts[i].size;
        const long *r = m_struts[i].range;
        Boolean column, row;

        row = overlap(monitor.y, monitor.h, r[0], r[1] - r[0] + 1) > 0;
        if (row && s[0] > left && s[0] - monitor.x < monitor.w / 2)
            left = s[0];

        row = overlap(monitor.y, monitor.h, r[2], r[3] - r[2] + 1) > 0;
        if (row && s[1] > 0 && sw - s[1] < right &&
            monitor.x + monitor.w - (sw - s[1]) < monitor.w / 2)
            right = sw - s[1];

        column = overlap(monitor.x, monitor.w, r[4], r[5] - r[4] + 1) > 0;
        if (column && s[2] > top && s[2] - monitor.y < monitor.h / 2)
            top = s[2];

        column = overlap(monitor.x, monitor.w, r[6], r[7] - r[6] + 1) > 0;
        if (column && s[3] > 0 && sh - s[3] < bottom &&
            monitor.y + monitor.h - (sh - s[3]) < monitor.h / 2)
            bottom = sh - s[3];
    }

    Area a;
    a.x = left;
    a.y = top;
    a.w = right - left;
    a.h = bottom - top;
    return a;
}

Boolean WindowManager::isOnMonitor(int x, int y)
{
    Area a = monitorArea(x, y);
    return x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h;
}

// True if no part of the rectangle is off the monitors.
Boolean WindowManager::isFullyVisible(int x, int y, int w, int h)
{
    double visible = 0;

    for (int i = 0; i < m_monitorCount; ++i) {
        const Area &a = m_monitors[i].area;
        visible += (double)overlap(x, w, a.x, a.w) * overlap(y, h, a.y, a.h);
    }

    return visible >= (double)w * h;
}

void WindowManager::screenChanged()
{
    Monitor old[MAX_MONITORS];
    int oldCount = m_monitorCount;
    for (int i = 0; i < oldCount; ++i) old[i] = m_monitors[i];

    readMonitors();

    for (int i = 0; i < m_clients.count(); ++i) {

        Client *c = m_clients.item(i);
        if (!c->canBeRefitted()) continue;

        const Monitor &from = old[monitorAt(old, oldCount,
                                            c->m_x + c->m_w / 2,
                                            c->m_y + c->m_h / 2)];

        // stay on the same monitor, or go to the primary if that is gone
        int to = 0;
        for (int j = 0; j < m_monitorCount; ++j) {
            if (m_monitors[j].name == from.name) to = j;
        }

        const Area &a = m_monitors[to].area;
        if (m_monitors[to].name == from.name &&
            contains(a, from.area) && contains(from.area, a)) continue;

        c->refit(a.x - from.area.x, a.y - from.area.y, usableArea(a));
    }

    workAreaChanged();
}

void WindowManager::workAreaChanged()
{
    for (int i = 0; i < m_clients.count(); ++i) {
        Client *c = m_clients.item(i);
        if (c->canBeRefitted() && (c->m_isFullHeight || c->m_isFullWidth)) {
            c->refit(0, 0, c->workArea());
        }
    }

    netwmUpdateWorkArea();
}

// Read the space a mapped window wants to keep free, if any.
void WindowManager::updateStrut(Window w)
{
    Strut strut;
    int found = 0;
    static const long wholeEdge[8] = { 0, 65535, 0, 65535, 0, 65535, 0, 65535 };

    strut.window = w;
    memcpy(strut.range, wholeEdge, sizeof(wholeEdge));

    ignoreBadWindowErrors = True; // it may have gone already

    for (int partial = 1; partial >= 0 && !found; --partial) {

        Atom type;
        int format;
        unsigned long n = 0, extra;
        unsigned char *data = 0;
        unsigned long wanted = partial ? 12 : 4;

        if (XGetWindowProperty(m_display, w,
                               partial ? Atoms::netwm_winStrutPartial :
                               Atoms::netwm_winStrut,
                               0, wanted, False, XA_CARDINAL, &type, &format,
                               &n, &extra, &data) != Success) continue;

        if (data && format == 32 && n == wanted) {
            memcpy(strut.size, data, sizeof(strut.size));
            if (partial) {
                memcpy(strut.range, (long *)data + 4, sizeof(strut.range));
            }
            found = strut.size[0] || strut.size[1] ||
                strut.size[2] || strut.size[3];
            if (partial) partial = 0; // the partial form wins, even if empty
        }
        if (data) XFree(data);
    }

    if (found) {

        int i = 0;
        while (i < m_strutCount && m_struts[i].window != w) ++i;

        if (i == m_strutCount) {
            if (m_strutCount < MAX_STRUTS) {
                ++m_strutCount;
                // our own clients are already being watched
                if (!windowToClient(w)) {
                    XSelectInput(m_display, w, PropertyChangeMask);
                    XSync(m_display, False);
                }
            } else {
                found = 0;
            }
        } else if (!memcmp(m_struts[i].size, strut.size, sizeof(strut.size)) &&
                   !memcmp(m_struts[i].range, strut.range,
                           sizeof(strut.range))) {
            found = 0;          // no change
        }

        if (found) {
            m_struts[i] = strut;
            workAreaChanged();
            updateStackingOrder(); // see isBehindWindows()
        }
    } else {
        removeStrut(w);
    }

    ignoreBadWindowErrors = False;
}

void WindowManager::removeStrut(Window w)
{
    for (int i = 0; i < m_strutCount; ++i) {
        if (m_struts[i].window == w) {
            m_struts[i] = m_struts[--m_strutCount];
            workAreaChanged();
            return;
        }
    }
}

Boolean WindowManager::hasStrut(Window w)
{
    for (int i = 0; i < m_strutCount; ++i) {
        if (m_struts[i].window == w) return True;
    }
    return False;
}

// One rectangle per channel, around the work areas of all monitors.  This is
// only a hint for applications, wmx itself works per monitor.
void WindowManager::netwmUpdateWorkArea()
{
    int left = 0, top = 0, right = 0, bottom = 0;

    for (int i = 0; i < m_monitorCount; ++i) {
        Area a = usableArea(m_monitors[i].area);
        if (i == 0 || a.x < left) left = a.x;
        if (i == 0 || a.y < top) top = a.y;
        if (i == 0 || a.x + a.w > right) right = a.x + a.w;
        if (i == 0 || a.y + a.h > bottom) bottom = a.y + a.h;
    }

    long *areas = new long[m_channels * 4]; // format 32 means long to Xlib

    for (int i = 0; i < m_channels; ++i) {
        areas[i * 4] = left;
        areas[i * 4 + 1] = top;
        areas[i * 4 + 2] = right - left;
        areas[i * 4 + 3] = bottom - top;
    }

    XChangeProperty(m_display, m_root[0], Atoms::netwm_workArea, XA_CARDINAL,
                    32, PropModeReplace, (unsigned char *)areas,
                    m_channels * 4);
    delete[] areas;
}

Area Client::workArea()
{
    return m_windowManager->workArea(m_x + m_w / 2, m_y + m_h / 2);
}

Boolean Client::canBeRefitted()
{
    return m_managed && !isKilled() && !isWithdrawn() && parent() != root() &&
        m_type != DockClient && m_type != DesktopClient;
}

// Make a window geometry fit an area, including the frame.
void Client::fitInto(const Area &a, int &x, int &y, int &w, int &h)
{
    int xi = m_border->xIndent(), yi = m_border->yIndent();
    int maxW = a.w - xi - 1, maxH = a.h - yi - 1;

    if (!m_fixedSize && (w > maxW || h > maxH)) {
        int dw, dh;
        if (w > maxW) w = maxW;
        if (h > maxH) h = maxH;
        fixResizeDimensions(w, h, dw, dh);
    }

    if (x + w > a.x + a.w - 1) x = a.x + a.w - 1 - w;
    if (y + h > a.y + a.h - 1) y = a.y + a.h - 1 - h;
    if (x < a.x + xi) x = a.x + xi;
    if (y < a.y + yi) y = a.y + yi;
}

// Move by an offset, then fit into an area; maximised windows fill it.
void Client::refit(int dx, int dy, const Area &a)
{
    int oldX = m_x, oldY = m_y, oldW = m_w, oldH = m_h;

    if (m_isFullscreen) {

        m_restoreX += dx; m_restoreY += dy;
        if (m_isFullWidth)  m_normalX += dx;
        if (m_isFullHeight) m_normalY += dy;

        Area all = m_windowManager->monitorArea(a.x + a.w / 2, a.y + a.h / 2);
        m_x = all.x; m_y = all.y;
        m_w = all.w; m_h = all.h;

        if (m_x == oldX && m_y == oldY && m_w == oldW && m_h == oldH) return;

        m_border->configure(m_x, m_y, m_w, m_h,
                            CWX | CWY | CWWidth | CWHeight, 0, True);
        XResizeWindow(display(), m_window, m_w, m_h);
        sendConfigureNotify();
        return;
    }

    m_x += dx;
    m_y += dy;

    if (m_isFullWidth || m_isFullHeight) {

        // the geometry to go back to has to fit as well
        int x = m_isFullWidth  ? m_normalX + dx : m_x;
        int y = m_isFullHeight ? m_normalY + dy : m_y;
        int w = m_isFullWidth  ? m_normalW : m_w;
        int h = m_isFullHeight ? m_normalH : m_h;
        int dw, dh;

        fitInto(a, x, y, w, h);

        if (m_isFullWidth) {
            m_normalX = x; m_normalW = w;
            m_x = a.x + m_border->xIndent();
            m_w = a.w - m_border->xIndent() - 1;
        }
        if (m_isFullHeight) {
            m_normalY = y; m_normalH = h;
            m_y = a.y + m_border->yIndent();
            m_h = a.h - m_border->yIndent() - 1;
        }
        fixResizeDimensions(m_w, m_h, dw, dh);
    }

    fitInto(a, m_x, m_y, m_w, m_h);

    if (m_x == oldX && m_y == oldY && m_w == oldW && m_h == oldH) return;

    m_border->configure(m_x, m_y, m_w, m_h,
                        CWX | CWY | CWWidth | CWHeight, 0, True);
    XResizeWindow(display(), m_window, m_w, m_h);
    sendConfigureNotify();
}
