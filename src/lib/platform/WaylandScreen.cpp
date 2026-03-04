/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#if WINAPI_WAYLAND

#include "platform/WaylandScreen.h"
#include "platform/WaylandEventQueueBuffer.h"
#include "platform/WaylandClipboard.h"
#include "platform/WaylandKeyState.h"
#include "platform/WaylandEiInput.h"
#include "barrier/mouse_types.h"
#include "base/Event.h"
#include "base/IEventQueue.h"
#include "base/TMethodEventJob.h"
#include "base/Log.h"

#include <wayland-client.h>
#include <cstdlib>
#include <cstring>

// Linux evdev button codes for pointer (libei uses these).
static unsigned int buttonIDToEvdev(ButtonID id) {
    switch (id) {
        case kButtonLeft:   return 0x110; // BTN_LEFT
        case kButtonRight:  return 0x111;  // BTN_RIGHT
        case kButtonMiddle: return 0x112;  // BTN_MIDDLE
        case kButtonExtra0: return 0x113; // BTN_SIDE
        case kButtonExtra1: return 0x114;  // BTN_EXTRA
        default:            return 0x110;
    }
}

bool isWaylandSession()
{
    return std::getenv("WAYLAND_DISPLAY") != nullptr;
}

WaylandScreen::WaylandScreen(bool isPrimary, IEventQueue* events)
    : PlatformScreen(events),
      m_isPrimary(isPrimary),
      m_x(0), m_y(0), m_w(1920), m_h(1080),
      m_cursorX(960), m_cursorY(540),
      m_sequenceNumber(0),
      m_display(nullptr),
      m_eventQueueBuffer(nullptr),
      m_eiInput(nullptr)
{
    for (ClipboardID id = 0; id < kClipboardEnd; ++id)
        m_clipboard[id] = nullptr;
    m_keyState = nullptr;

    m_display = wl_display_connect(nullptr);
    if (!m_display) {
        throw std::runtime_error("Wayland: wl_display_connect failed");
    }

    m_keyState = new WaylandKeyState(events, m_keyMap, nullptr);

    m_eiInput = new WaylandEiInput();
    if (m_eiInput->connect(static_cast<struct wl_display*>(m_display))) {
        m_keyState->setEiInput(m_eiInput);
    } else {
        delete m_eiInput;
        m_eiInput = nullptr;
    }

    for (ClipboardID id = 0; id < kClipboardEnd; ++id)
        m_clipboard[id] = new WaylandClipboard(id);

    m_eventQueueBuffer = new WaylandEventQueueBuffer(static_cast<struct wl_display*>(m_display), events);
    m_events->adoptBuffer(static_cast<IEventQueueBuffer*>(m_eventQueueBuffer));

    m_events->adoptHandler(Event::kSystem, m_events->getSystemTarget(),
        new TMethodEventJob<WaylandScreen>(this, &WaylandScreen::handleSystemEvent));

    LOG((CLOG_INFO "Wayland screen: %dx%d at (%d,%d)", m_w, m_h, m_x, m_y));
}

WaylandScreen::~WaylandScreen()
{
    m_events->removeHandler(Event::kSystem, m_events->getSystemTarget());
    m_events->removeBuffer(static_cast<IEventQueueBuffer*>(m_eventQueueBuffer));
    delete static_cast<WaylandEventQueueBuffer*>(m_eventQueueBuffer);
    for (ClipboardID id = 0; id < kClipboardEnd; ++id) {
        delete m_clipboard[id];
        m_clipboard[id] = nullptr;
    }
    delete m_eiInput;
    m_eiInput = nullptr;
    delete m_keyState;
    m_keyState = nullptr;
    if (m_display) {
        wl_display_disconnect(static_cast<struct wl_display*>(m_display));
        m_display = nullptr;
    }
}

void* WaylandScreen::getEventTarget() const
{
    return const_cast<WaylandScreen*>(this);
}

bool WaylandScreen::getClipboard(ClipboardID id, IClipboard* clipboard) const
{
    if (id >= kClipboardEnd || !m_clipboard[id]) return false;
    return IClipboard::copy(clipboard, m_clipboard[id]);
}

void WaylandScreen::getShape(SInt32& x, SInt32& y, SInt32& width, SInt32& height) const
{
    x = m_x; y = m_y; width = m_w; height = m_h;
}

void WaylandScreen::getCursorPos(SInt32& x, SInt32& y) const
{
    x = m_cursorX; y = m_cursorY;
}

void WaylandScreen::reconfigure(UInt32) { }
void WaylandScreen::warpCursor(SInt32 x, SInt32 y) {
    m_cursorX = x; m_cursorY = y;
    if (m_eiInput && m_eiInput->isConnected()) {
        int px = (m_w > 0) ? (x * 32767 / m_w) : x;
        int py = (m_h > 0) ? (y * 32767 / m_h) : y;
        m_eiInput->pointerMoveAbsolute(px, py);
    }
}
UInt32 WaylandScreen::registerHotKey(KeyID, KeyModifierMask) { return 0; }
void WaylandScreen::unregisterHotKey(UInt32) { }
void WaylandScreen::fakeInputBegin() { }
void WaylandScreen::fakeInputEnd() { }
SInt32 WaylandScreen::getJumpZoneSize() const { return 10; }
bool WaylandScreen::isAnyMouseButtonDown(UInt32&) const { return false; }
void WaylandScreen::getCursorCenter(SInt32& x, SInt32& y) const { x = m_x + m_w/2; y = m_y + m_h/2; }

void WaylandScreen::fakeMouseButton(ButtonID id, bool press) {
    if (m_eiInput && m_eiInput->isConnected())
        m_eiInput->pointerButton(buttonIDToEvdev(id), press);
}
void WaylandScreen::fakeMouseMove(SInt32 x, SInt32 y) {
    m_cursorX = x; m_cursorY = y;
    if (m_eiInput && m_eiInput->isConnected()) {
        int px = (m_w > 0) ? (x * 32767 / m_w) : x;
        int py = (m_h > 0) ? (y * 32767 / m_h) : y;
        m_eiInput->pointerMoveAbsolute(px, py);
    }
}
void WaylandScreen::fakeMouseRelativeMove(SInt32 dx, SInt32 dy) const {
    WaylandScreen* self = const_cast<WaylandScreen*>(this);
    self->m_cursorX += dx; self->m_cursorY += dy;
    if (self->m_eiInput && self->m_eiInput->isConnected())
        self->m_eiInput->pointerMotionRelative(static_cast<double>(dx), static_cast<double>(dy));
}
void WaylandScreen::fakeMouseWheel(SInt32 xDelta, SInt32 yDelta) const {
    if (const_cast<WaylandScreen*>(this)->m_eiInput && const_cast<WaylandScreen*>(this)->m_eiInput->isConnected())
        const_cast<WaylandScreen*>(this)->m_eiInput->pointerScroll(static_cast<double>(xDelta), static_cast<double>(yDelta));
}

void WaylandScreen::enable() { }
void WaylandScreen::disable() { }
void WaylandScreen::enter() { }
bool WaylandScreen::leave() { return true; }

bool WaylandScreen::setClipboard(ClipboardID id, const IClipboard* clipboard)
{
    if (id >= kClipboardEnd || !m_clipboard[id]) return false;
    return IClipboard::copy(m_clipboard[id], clipboard);
}

void WaylandScreen::checkClipboards() { }
void WaylandScreen::openScreensaver(bool) { }
void WaylandScreen::closeScreensaver() { }
void WaylandScreen::screensaver(bool) { }
void WaylandScreen::resetOptions() { }
void WaylandScreen::setOptions(const OptionsList&) { }
void WaylandScreen::setSequenceNumber(UInt32 seq) { m_sequenceNumber = seq; }
bool WaylandScreen::isPrimary() const { return m_isPrimary; }

void WaylandScreen::updateKeyMap() { if (m_keyState) m_keyState->updateKeyMap(); }
void WaylandScreen::updateKeyState() { if (m_keyState) m_keyState->updateKeyState(); }
void WaylandScreen::setHalfDuplexMask(KeyModifierMask m) { if (m_keyState) m_keyState->setHalfDuplexMask(m); }
void WaylandScreen::fakeKeyDown(KeyID id, KeyModifierMask mask, KeyButton button) { if (m_keyState) m_keyState->fakeKeyDown(id, mask, button); }
bool WaylandScreen::fakeKeyRepeat(KeyID id, KeyModifierMask mask, SInt32 count, KeyButton button) { return m_keyState ? m_keyState->fakeKeyRepeat(id, mask, count, button) : false; }
bool WaylandScreen::fakeKeyUp(KeyButton button) { return m_keyState ? m_keyState->fakeKeyUp(button) : false; }
void WaylandScreen::fakeAllKeysUp() { if (m_keyState) m_keyState->fakeAllKeysUp(); }
bool WaylandScreen::fakeCtrlAltDel() { return m_keyState ? m_keyState->fakeCtrlAltDel() : false; }
bool WaylandScreen::isKeyDown(KeyButton b) const { return m_keyState ? m_keyState->isKeyDown(b) : false; }
KeyModifierMask WaylandScreen::getActiveModifiers() const { return m_keyState ? m_keyState->getActiveModifiers() : 0; }
KeyModifierMask WaylandScreen::pollActiveModifiers() const { return m_keyState ? m_keyState->pollActiveModifiers() : 0; }
SInt32 WaylandScreen::pollActiveGroup() const { return m_keyState ? m_keyState->pollActiveGroup() : 0; }
void WaylandScreen::pollPressedKeys(KeyButtonSet& keys) const { if (m_keyState) m_keyState->pollPressedKeys(keys); }

String& WaylandScreen::getDraggingFilename() { return m_draggingFilename; }
void WaylandScreen::clearDraggingFilename() { m_draggingFilename.clear(); }
bool WaylandScreen::isDraggingStarted() { return false; }
bool WaylandScreen::isFakeDraggingStarted() { return false; }
void WaylandScreen::fakeDraggingFiles(DragFileList) { }
const String& WaylandScreen::getDropTarget() const { static String empty; return empty; }
void WaylandScreen::setDropTarget(const String&) { }

void WaylandScreen::updateButtons() { }
IKeyState* WaylandScreen::getKeyState() const { return m_keyState; }
void WaylandScreen::handleSystemEvent(const Event&, void*) { }

#endif // WINAPI_WAYLAND
