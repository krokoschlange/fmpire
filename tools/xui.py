#!/usr/bin/env python3
"""Runs the standalone FMpire app, drives its UI and takes screenshots of it.

For looking at the UI without a person: the app opens its window on the
current X display (DISPLAY), events are sent straight to that window with
XSendEvent (so the real mouse pointer is not touched) and a screenshot is the
rectangle of the screen the window is on (so the window must not be covered by
another one). Needs python3 with Pillow and libX11; the standalone needs a JACK
server (PipeWire provides one).

    import sys; sys.path.insert(0, "tools")
    from xui import App

    app = App("build/bin/fmpire", log="/tmp/fmpire.log")
    try:
        app.click(577, 48)            # the FX tab; coordinates are in the window
        app.click(232, 117)           # "+ FILTER"
        app.drag(186, 153, 300, 560, release=False)   # grab a panel's grip
        app.shot("/tmp/drag.png")     # a PNG to look at
        app.release(300, 560)
        app.scroll(600, 400, up=False, times=5)
    finally:
        app.close()                   # always: it ends the app

A window is 1024x768 at the start; `app.resize(w, h)` changes it. Wait a moment (the methods do) before a
screenshot of something animated. Without `app.close()` the app keeps running.
"""
import ctypes, ctypes.util, subprocess, time, os, signal
from PIL import Image

x11 = ctypes.CDLL(ctypes.util.find_library("X11"))

class XWindowAttributes(ctypes.Structure):
    _fields_ = [("x", ctypes.c_int), ("y", ctypes.c_int), ("width", ctypes.c_int), ("height", ctypes.c_int),
                ("border_width", ctypes.c_int), ("depth", ctypes.c_int), ("visual", ctypes.c_void_p),
                ("root", ctypes.c_ulong), ("klass", ctypes.c_int), ("bit_gravity", ctypes.c_int),
                ("win_gravity", ctypes.c_int), ("backing_store", ctypes.c_int), ("backing_planes", ctypes.c_ulong),
                ("backing_pixel", ctypes.c_ulong), ("save_under", ctypes.c_int), ("colormap", ctypes.c_ulong),
                ("map_installed", ctypes.c_int), ("map_state", ctypes.c_int), ("all_event_masks", ctypes.c_long),
                ("your_event_mask", ctypes.c_long), ("do_not_propagate_mask", ctypes.c_long),
                ("override_redirect", ctypes.c_int), ("screen", ctypes.c_void_p)]

class XImage(ctypes.Structure):
    _fields_ = [("width", ctypes.c_int), ("height", ctypes.c_int), ("xoffset", ctypes.c_int),
                ("format", ctypes.c_int), ("data", ctypes.POINTER(ctypes.c_char)), ("byte_order", ctypes.c_int),
                ("bitmap_unit", ctypes.c_int), ("bitmap_bit_order", ctypes.c_int), ("bitmap_pad", ctypes.c_int),
                ("depth", ctypes.c_int), ("bytes_per_line", ctypes.c_int), ("bits_per_pixel", ctypes.c_int)]

class XButtonEvent(ctypes.Structure):          # also the layout of XMotionEvent up to `state`
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                ("display", ctypes.c_void_p), ("window", ctypes.c_ulong), ("root", ctypes.c_ulong),
                ("subwindow", ctypes.c_ulong), ("time", ctypes.c_ulong), ("x", ctypes.c_int), ("y", ctypes.c_int),
                ("x_root", ctypes.c_int), ("y_root", ctypes.c_int), ("state", ctypes.c_uint),
                ("button", ctypes.c_uint), ("same_screen", ctypes.c_int)]

class XMotionEvent(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int),
                ("display", ctypes.c_void_p), ("window", ctypes.c_ulong), ("root", ctypes.c_ulong),
                ("subwindow", ctypes.c_ulong), ("time", ctypes.c_ulong), ("x", ctypes.c_int), ("y", ctypes.c_int),
                ("x_root", ctypes.c_int), ("y_root", ctypes.c_int), ("state", ctypes.c_uint),
                ("is_hint", ctypes.c_char), ("same_screen", ctypes.c_int)]

x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XDefaultRootWindow.restype = ctypes.c_ulong
x11.XGetImage.restype = ctypes.POINTER(XImage)
x11.XGetImage.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int, ctypes.c_uint,
                          ctypes.c_uint, ctypes.c_ulong, ctypes.c_int]
x11.XGetWindowAttributes.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XWindowAttributes)]
x11.XQueryTree.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_ulong),
                           ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),
                           ctypes.POINTER(ctypes.c_uint)]
x11.XResizeWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_uint, ctypes.c_uint]
x11.XFetchName.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_char_p)]
x11.XSendEvent.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long, ctypes.c_void_p]
x11.XTranslateCoordinates.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong, ctypes.c_int, ctypes.c_int,
                                      ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
                                      ctypes.POINTER(ctypes.c_ulong)]

ButtonPress, ButtonRelease, MotionNotify = 4, 5, 6
ButtonPressMask, ButtonReleaseMask, PointerMotionMask, Button1Mask = 4, 8, 64, 256

dpy = x11.XOpenDisplay(None)

def _walk(window):
    root, parent = ctypes.c_ulong(), ctypes.c_ulong()
    children = ctypes.POINTER(ctypes.c_ulong)()
    count = ctypes.c_uint()
    if not x11.XQueryTree(dpy, window, ctypes.byref(root), ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count)):
        return
    for i in range(count.value):
        yield children[i]
        yield from _walk(children[i])
    if children:
        x11.XFree(children)

def _title(window):
    name = ctypes.c_char_p()
    if x11.XFetchName(dpy, window, ctypes.byref(name)) and name.value:
        return name.value.decode(errors="replace")
    return ""

class App:
    def __init__(self, binary, title="FMpire", log="/dev/null", env=None):
        self.log = open(log, "w")
        self.proc = subprocess.Popen([binary], stdout=self.log, stderr=subprocess.STDOUT, env=env)
        self.window = None
        for _ in range(100):
            time.sleep(0.1)
            for w in _walk(x11.XDefaultRootWindow(dpy)):
                if _title(w).endswith(title):
                    attrs = XWindowAttributes()
                    x11.XGetWindowAttributes(dpy, w, ctypes.byref(attrs))
                    if attrs.map_state == 2 and attrs.width > 50:
                        self.window, self.width, self.height = w, attrs.width, attrs.height
            if self.window:
                break
        if not self.window:
            self.close()
            raise RuntimeError("the window did not appear")
        time.sleep(1.0)

    def close(self):
        if self.proc.poll() is None:
            self.proc.send_signal(signal.SIGTERM)
            try:
                self.proc.wait(3)
            except subprocess.TimeoutExpired:
                self.proc.kill()
        self.log.close()

    def _send(self, kind, x, y, button=1, state=0):
        root = x11.XDefaultRootWindow(dpy)
        rx, ry, child = ctypes.c_int(), ctypes.c_int(), ctypes.c_ulong()
        x11.XTranslateCoordinates(dpy, self.window, root, x, y, ctypes.byref(rx), ctypes.byref(ry), ctypes.byref(child))
        buffer = (ctypes.c_char * 192)()
        if kind == MotionNotify:
            ev = XMotionEvent.from_buffer(buffer)
            ev.is_hint = b"\0"
            mask = PointerMotionMask
        else:
            ev = XButtonEvent.from_buffer(buffer)
            ev.button = button
            mask = ButtonPressMask if kind == ButtonPress else ButtonReleaseMask
        ev.type, ev.send_event, ev.display, ev.window, ev.root = kind, 1, dpy, self.window, root
        ev.time, ev.x, ev.y, ev.x_root, ev.y_root, ev.state, ev.same_screen = int(time.time() * 1000) & 0xFFFFFFFF, x, y, rx.value, ry.value, state, 1
        x11.XSendEvent(dpy, self.window, 1, mask, ctypes.byref(buffer))
        x11.XFlush(dpy)

    def move(self, x, y, held=False):
        self._send(MotionNotify, x, y, state=Button1Mask if held else 0)
        time.sleep(0.05)

    def click(self, x, y, button=1):
        self.move(x, y)
        self._send(ButtonPress, x, y, button)
        time.sleep(0.08)
        self._send(ButtonRelease, x, y, button, state=Button1Mask)
        time.sleep(0.3)

    def drag(self, x1, y1, x2, y2, steps=12, hold_at_end=0.0, release=True):
        self.move(x1, y1)
        self._send(ButtonPress, x1, y1)
        time.sleep(0.1)
        for i in range(1, steps + 1):
            self.move(x1 + (x2 - x1) * i // steps, y1 + (y2 - y1) * i // steps, held=True)
        time.sleep(0.3 + hold_at_end)
        if release:
            self._send(ButtonRelease, x2, y2, state=Button1Mask)
            time.sleep(0.4)

    def release(self, x, y):
        self._send(ButtonRelease, x, y, state=Button1Mask)
        time.sleep(0.4)

    def shot(self, path):
        root = x11.XDefaultRootWindow(dpy)
        rx, ry, child = ctypes.c_int(), ctypes.c_int(), ctypes.c_ulong()
        x11.XTranslateCoordinates(dpy, self.window, root, 0, 0, ctypes.byref(rx), ctypes.byref(ry), ctypes.byref(child))
        time.sleep(0.3)
        image = x11.XGetImage(dpy, root, rx.value, ry.value, self.width, self.height, 0xFFFFFFFF, 2)
        raw = ctypes.string_at(image.contents.data, image.contents.bytes_per_line * self.height)
        Image.frombytes("RGB", (self.width, self.height), raw, "raw", "BGRX", image.contents.bytes_per_line).save(path)
        return path

def _resize(self, width, height):
    """Resizes the window (like a user dragging its edge) and waits for the redraw."""
    x11.XResizeWindow(dpy, self.window, width, height)
    x11.XFlush(dpy)
    time.sleep(1.0)
    attrs = XWindowAttributes()
    x11.XGetWindowAttributes(dpy, self.window, ctypes.byref(attrs))
    self.width, self.height = attrs.width, attrs.height
    return self.width, self.height
App.resize = _resize

def _scroll(self, x, y, up=True, times=1):
    self.move(x, y)
    for _ in range(times):
        self._send(ButtonPress, x, y, 4 if up else 5)
        self._send(ButtonRelease, x, y, 4 if up else 5)
        time.sleep(0.05)
    time.sleep(0.3)
App.scroll = _scroll
