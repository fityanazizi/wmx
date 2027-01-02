/* -*- c-basic-offset: 4 indent-tabs-mode: nil -*-  vi:set ts=8 sts=4 sw=4: */

// Alt+Tab, and the "most recently used" order of the windows behind it.

#include "Manager.h"
#include "Client.h"
#include <X11/keysym.h>

Boolean WindowManager::isAlive(Client *c)
{
    for (int i = 0; i < m_clients.count(); ++i) {
        if (m_clients.item(i) == c) return True;
    }
    return False;
}


// The windows on this channel that can have the focus, last used first.

void WindowManager::recentClients(ClientList &list)
{
    list.remove_all();

    for (int i = 0; i < m_clients.count(); ++i) {
        if (m_clients.item(i)->canBeSwitchedTo()) list.append(m_clients.item(i));
    }

    for (int i = 1; i < list.count(); ++i) {
        Client *c = list.item(i);
        int j = i;
        for (; j > 0 && list.item(j-1)->lastUsed() < c->lastUsed(); --j) {
            list.item(j) = list.item(j-1);
        }
        list.item(j) = c;
    }
}


// For when the active window goes away.  Returns False if there is no other.

Boolean WindowManager::focusRecentClient(Client *except)
{
    ClientList recent;
    recentClients(recent);

    for (int i = 0; i < recent.count(); ++i) {
        if (recent.item(i) == except) continue;
        recent.item(i)->activate();
        return True;
    }
    return False;
}


Boolean WindowManager::switchKeyHeld()
{
    Window rw, cw;
    int rx, ry, cx, cy;
    unsigned int k = 0;

    XQueryPointer(display(), root(), &rw, &cw, &rx, &ry, &cx, &cy, &k);
    return (k & CONFIG_SWITCH_MODIFIER) != 0;
}


// Alt+Tab shows the next window while Alt is held, with Shift the previous
// one.  Releasing Alt keeps the window that is shown, Escape goes back.
// Returns True if the key has been dealt with.

Boolean WindowManager::handleSwitchKey(XKeyEvent *ev, KeySym key)
{
    if (!CONFIG_USE_KEYBOARD) return False;

    if (!m_switching) {

        unsigned int state = ev->state &
            (ControlMask | CONFIG_SWITCH_MODIFIER | m_altModMask);

        if (key != CONFIG_SWITCH_KEY || state != CONFIG_SWITCH_MODIFIER) {
            return False;
        }

        recentClients(m_switchOrder);
        if (m_switchOrder.count() == 0) return True;

        m_switchStack.remove_all();
        for (int layer = 0; layer <= MAX_LAYER; ++layer) {
            for (int i = m_orderedClients[layer].count()-1; i >= 0; --i) {
                m_switchStack.append(m_orderedClients[layer].item(i));
            }
        }

        // without an active window, the first step is to the last used one
        m_switchOrigin = m_activeClient;
        m_switchIndex = (m_activeClient == m_switchOrder.item(0)) ? 0 : -1;
        m_switching = True;

        // Needed to see the release of Alt.  If it is up already, or there
        // is no grab, this was a single step.
        Boolean grabbed =
            (attemptGrabKey(root(), ev->time) == GrabSuccess);

        switchStep((ev->state & ShiftMask) ? -1 : 1);
        if (!grabbed || !switchKeyHeld()) endSwitch(False);
        return True;
    }

    if (key == CONFIG_SWITCH_KEY) {
        switchStep((ev->state & ShiftMask) ? -1 : 1);
    } else if (key == XK_Escape) {
        endSwitch(True);
    }
    return True; // other keys do nothing meanwhile
}


// The windows passed on the way go back to their place in the stack.

void WindowManager::restoreSwitchStack()
{
    for (int i = 0; i < m_switchStack.count(); ++i) {
        if (isAlive(m_switchStack.item(i))) hoistToTop(m_switchStack.item(i));
    }
}


void WindowManager::switchStep(int direction)
{
    int n = m_switchOrder.count();
    int next = m_switchIndex;
    if (next < 0 && direction < 0) next = 0;

    for (int tries = 0; tries < n; ++tries) {

        next = (next + direction + n) % n;
        Client *c = m_switchOrder.item(next);

        // it may have been closed or hidden since
        if (!isAlive(c) || !c->canBeSwitchedTo()) continue;

        m_switchIndex = next;
        restoreSwitchStack();
        c->activate();
        c->mapRaised();
        return;
    }
}


void WindowManager::endSwitch(Boolean cancel)
{
    if (!m_switching) return;

    XUngrabKeyboard(display(), CurrentTime);

    if (cancel) {
        restoreSwitchStack();
        if (m_switchOrigin && isAlive(m_switchOrigin) &&
            m_switchOrigin->canBeSwitchedTo()) {
            m_switchOrigin->activate();
        }
        updateStackingOrder();
    }

    m_switching = False;
    m_switchOrigin = 0;
    m_switchOrder.remove_all();
    m_switchStack.remove_all();

    if (m_activeClient) m_activeClient->setLastUsed(nextUse());
}
