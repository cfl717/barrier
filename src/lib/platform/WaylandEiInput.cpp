/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 *
 * libei (Emulated Input) integration for Wayland.
 * See https://libinput.pages.freedesktop.org/libei/
 */

#if WINAPI_WAYLAND

#include "platform/WaylandEiInput.h"
#include "base/Log.h"

#include <wayland-client.h>
#include <cstdlib>

// libei header: try common locations
#if __has_include(<libei/ei.h>)
#  include <libei/ei.h>
#elif __has_include(<libei.h>)
#  include <libei.h>
#else
#  include <ei.h>
#endif

struct WaylandEiContext {
    ei_sender_context* sender_ctx;
    ei_seat* seat;
    ei_device* pointer;
    ei_device* keyboard;
};

WaylandEiInput::WaylandEiInput() : m_ctx(nullptr)
{
}

WaylandEiInput::~WaylandEiInput()
{
    if (!m_ctx) return;
    if (m_ctx->sender_ctx)
        ei_sender_context_destroy(m_ctx->sender_ctx);
    delete m_ctx;
    m_ctx = nullptr;
}

bool WaylandEiInput::connect(struct wl_display* display)
{
    if (m_ctx) return true;
    ei_sender_context* ctx = ei_sender_context_new();
    if (!ctx) {
        LOG((CLOG_ERR "Wayland/libei: ei_sender_context_new failed"));
        return false;
    }
    if (!ei_sender_context_connect_wayland(ctx, display)) {
        LOG((CLOG_ERR "Wayland/libei: ei_sender_context_connect_wayland failed"));
        ei_sender_context_destroy(ctx);
        return false;
    }
    ei_seat* seat = ei_sender_context_get_seat(ctx, 0);
    if (!seat) {
        LOG((CLOG_ERR "Wayland/libei: no seat"));
        ei_sender_context_destroy(ctx);
        return false;
    }
    ei_device* pointer = ei_seat_get_pointer(seat);
    ei_device* keyboard = ei_seat_get_keyboard(seat);
    if (!pointer || !keyboard) {
        LOG((CLOG_ERR "Wayland/libei: pointer or keyboard not available"));
        ei_sender_context_destroy(ctx);
        return false;
    }
    m_ctx = new WaylandEiContext();
    m_ctx->sender_ctx = ctx;
    m_ctx->seat = seat;
    m_ctx->pointer = pointer;
    m_ctx->keyboard = keyboard;
    ei_device_start_emulating(m_ctx->pointer);
    ei_device_start_emulating(m_ctx->keyboard);
    LOG((CLOG_INFO "Wayland/libei: connected"));
    return true;
}

void WaylandEiInput::pointerMoveAbsolute(int x, int y)
{
    if (!m_ctx || !m_ctx->pointer) return;
    ei_device_pointer_motion_absolute(m_ctx->pointer, x, y);
    ei_device_frame(m_ctx->pointer);
}

void WaylandEiInput::pointerMotionRelative(double dx, double dy)
{
    if (!m_ctx || !m_ctx->pointer) return;
    ei_device_pointer_motion(m_ctx->pointer, dx, dy);
    ei_device_frame(m_ctx->pointer);
}

void WaylandEiInput::pointerButton(unsigned int button, bool press)
{
    if (!m_ctx || !m_ctx->pointer) return;
    ei_device_button_button(m_ctx->pointer, button, press ? EI_BUTTON_STATE_PRESSED : EI_BUTTON_STATE_RELEASED);
    ei_device_frame(m_ctx->pointer);
}

void WaylandEiInput::pointerScroll(double dx, double dy)
{
    if (!m_ctx || !m_ctx->pointer) return;
    ei_device_scroll_discrete(m_ctx->pointer, dx, dy);
    ei_device_frame(m_ctx->pointer);
}

void WaylandEiInput::keyboardKey(unsigned int key, bool press)
{
    if (!m_ctx || !m_ctx->keyboard) return;
    ei_device_keyboard_key(m_ctx->keyboard, key, press ? EI_KEY_STATE_PRESSED : EI_KEY_STATE_RELEASED);
    ei_device_frame(m_ctx->keyboard);
}

#endif // WINAPI_WAYLAND
