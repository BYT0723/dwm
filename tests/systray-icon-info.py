#!/usr/bin/env python3
"""Dump dwm systray icon windows with ids, classes, parents and sizes.

Run it from the session that owns the tray, then copy the printed
`xwininfo -id ...` command for the icon you want to inspect.

    python3 tests/systray-icon-info.py
    DISPLAY=:0 python3 tests/systray-icon-info.py
"""
import sys

from Xlib import X, display

dpy = display.Display()
root = dpy.screen().root
screen = dpy.get_default_screen()


def atom(name):
    return dpy.intern_atom(name)


def kids(w):
    try:
        return w.query_tree().children
    except Exception:
        return []


def prop(w, name):
    try:
        p = w.get_full_property(atom(name), X.AnyPropertyType)
        if p is None or not p.value:
            return None
        v = p.value
        if isinstance(v, bytes):
            return v.decode('latin1')
        return bytes(v).decode('latin1')
    except Exception:
        return None


def prop_card(w, name):
    try:
        p = w.get_full_property(atom(name), X.AnyPropertyType)
        if p is None or not p.value:
            return None
        v = p.value
        if isinstance(v, (bytes, bytearray)):
            return int.from_bytes(v, sys.byteorder)
        return int(v[0])
    except Exception:
        return None


def wmclass(w):
    try:
        return w.get_wm_class()
    except Exception:
        return None


def geom(w):
    try:
        g = w.get_geometry()
        a = w.get_attributes()
        return g, a
    except Exception:
        return None, None


def describe(w, indent='  '):
    g, a = geom(w)
    if g is None:
        return
    p = w.query_tree().parent
    cls = wmclass(w)
    saved = prop(w, '_DWM_SYSTRAY_CLASS')
    print("%sid=0x%x parent=0x%x class=%s saved_class=%s map=%d size=%dx%d"
          % (indent, w.id, p.id if p else 0, cls, saved, a.map_state,
             g.width, g.height))
    print("%s    xwininfo -id 0x%x" % (indent, w.id))


owner = dpy.get_selection_owner(
    dpy.intern_atom('_NET_SYSTEM_TRAY_S%d' % screen))
pane = None
for w in kids(root):
    if wmclass(w) == ('dwm-systray-pane', 'dwm-systray-pane'):
        pane = w

print("tray owner: 0x%x" % (owner.id if owner else 0))
if owner:
    print("  icon size: %s" % prop_card(owner, '_NET_SYSTEM_TRAY_ICON_SIZE'))
print("pane:      0x%x" % (pane.id if pane else 0))
if pane:
    print("  icon size: %s" % prop_card(pane, '_NET_SYSTEM_TRAY_ICON_SIZE'))
print("icons:")


def walk(w):
    for c in kids(w):
        cls = wmclass(c)
        saved = prop(c, '_DWM_SYSTRAY_CLASS')
        if saved or cls == ('Systray', 'systray') or (
                cls and 'dwm-systray' in str(cls)):
            describe(c)
        walk(c)


walk(root)
