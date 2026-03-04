/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 *
 * Wrapper for libei (Emulated Input) for Wayland input injection.
 */

#pragma once

#if WINAPI_WAYLAND

struct wl_display;

// Opaque type for libei context (avoids including libei headers in callers).
struct WaylandEiContext;

class WaylandEiInput {
public:
    WaylandEiInput();
    ~WaylandEiInput();

    // Connect to compositor's EI server (uses WAYLAND_DISPLAY / wl_display).
    bool connect(struct wl_display* display);

    bool isConnected() const { return m_ctx != nullptr; }

    // Pointer (absolute position in range 0..32767 per axis typically).
    void pointerMoveAbsolute(int x, int y);
    void pointerMotionRelative(double dx, double dy);
    void pointerButton(unsigned int button, bool press);
    void pointerScroll(double dx, double dy);

    // Keyboard (linux evdev key code).
    void keyboardKey(unsigned int key, bool press);

private:
    WaylandEiContext* m_ctx;
};

#endif // WINAPI_WAYLAND
