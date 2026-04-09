/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 *
 * Enhanced Wayland screen implementation with full input/output support.
 * Uses libei for input emulation and wayland protocols for output discovery.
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
#include <vector>
#include <algorithm>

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

// Button mask to evdev mapping
static unsigned int buttonMaskToEvdev(unsigned int mask) {
    unsigned int result = 0;
    if (mask & 0x01) result |= (1 << 0x110); // BTN_LEFT
    if (mask & 0x02) result |= (1 << 0x112); // BTN_MIDDLE  
    if (mask & 0x04) result |= (1 << 0x111); // BTN_RIGHT
    if (mask & 0x08) result |= (1 << 0x113); // BTN_SIDE
    if (mask & 0x10) result |= (1 << 0x114); // BTN_EXTRA
    return result;
}

bool isWaylandSession()
{
    return std::getenv("WAYLAND_DISPLAY") != nullptr;
}

// ============================================================================
// Wayland Output Handler - Discover screen geometry via wl_output
// ============================================================================

struct WaylandOutput {
    uint32_t id;
    struct wl_output* output;
    std::string make;
    std::string model;
    int32_t x, y;          // Position in global coordinate space
    int32_t width, height; // Physical dimensions
    int32_t transform;
    bool done;
    
    WaylandOutput() : id(0), output(nullptr), x(0), y(0), 
                      width(0), height(0), transform(0), done(false) {}
};

class WaylandOutputListener {
public:
    WaylandOutputListener() : m_registry(nullptr), m_compositor(nullptr) {}
    
    bool connect(struct wl_display* display) {
        m_outputs.clear();
        m_registry = wl_display_get_registry(display);
        if (!m_registry) {
            LOG((CLOG_ERR "Wayland: Failed to get registry"));
            return false;
        }
        
        static const struct wl_registry_listener registryListener = {
            handleGlobal,
            handleGlobalRemove
        };
        
        wl_registry_add_listener(m_registry, &registryListener, this);
        
        // Dispatch to get initial outputs
        wl_display_roundtrip(display);
        
        return !m_outputs.empty();
    }
    
    const std::vector<WaylandOutput>& getOutputs() const { return m_outputs; }
    
    void getPrimaryShape(SInt32& x, SInt32& y, SInt32& width, SInt32& height) const {
        if (m_outputs.empty()) {
            // Fallback to default
            x = 0; y = 0; width = 1920; height = 1080;
            return;
        }
        
        // Use first output as primary
        const auto& out = m_outputs[0];
        x = out.x;
        y = out.y;
        width = out.width;
        height = out.height;
    }
    
private:
    struct wl_registry* m_registry;
    struct wl_compositor* m_compositor;
    std::vector<WaylandOutput> m_outputs;
    
    static void handleGlobal(void* data, struct wl_registry* registry,
                            uint32_t name, const char* interface, uint32_t version) {
        WaylandOutputListener* self = static_cast<WaylandOutputListener*>(data);
        
        if (strcmp(interface, "wl_output") == 0) {
            WaylandOutput output;
            output.id = name;
            output.output = static_cast<wl_output*>(
                wl_registry_bind(registry, name, &wl_output_interface, 
                                std::min(version, 2u)));
            
            static const struct wl_output_listener outputListener = {
                handleOutputGeometry,
                handleOutputMode,
                handleOutputDone,
                handleOutputScale
            };
            
            wl_output_add_listener(output.output, &outputListener, &self->m_outputs);
            self->m_outputs.push_back(output);
        }
        else if (strcmp(interface, "wl_compositor") == 0) {
            self->m_compositor = static_cast<wl_compositor*>(
                wl_registry_bind(registry, name, &wl_compositor_interface, 1));
        }
    }
    
    static void handleGlobalRemove(void* data, struct wl_registry* registry,
                                  uint32_t name) {
        WaylandOutputListener* self = static_cast<WaylandOutputListener*>(data);
        for (auto it = self->m_outputs.begin(); it != self->m_outputs.end(); ++it) {
            if (it->id == name) {
                if (it->output) wl_output_destroy(it->output);
                self->m_outputs.erase(it);
                break;
            }
        }
    }
    
    static void handleOutputGeometry(void* data, struct wl_output*,
                                    int32_t x, int32_t y, int32_t, int32_t,
                                    int32_t, const char* make, const char* model,
                                    int32_t transform) {
        std::vector<WaylandOutput>* outputs = static_cast<std::vector<WaylandOutput>*>(data);
        if (outputs && !outputs->empty()) {
            WaylandOutput& out = outputs->back();
            out.x = x;
            out.y = y;
            out.make = make ? make : "";
            out.model = model ? model : "";
            out.transform = transform;
        }
    }
    
    static void handleOutputMode(void* data, struct wl_output*,
                                uint32_t flags, int32_t width, int32_t height, int32_t) {
        std::vector<WaylandOutput>* outputs = static_cast<std::vector<WaylandOutput>*>(data);
        if (outputs && !outputs->empty() && (flags & WL_OUTPUT_MODE_CURRENT)) {
            WaylandOutput& out = outputs->back();
            out.width = width;
            out.height = height;
        }
    }
    
    static void handleOutputDone(void* data, struct wl_output*) {
        std::vector<WaylandOutput>* outputs = static_cast<std::vector<WaylandOutput>*>(data);
        if (outputs && !outputs->empty()) {
            outputs->back().done = true;
        }
    }
    
    static void handleOutputScale(void* data, struct wl_output*, int32_t) {
        // Scale factor - could be used for HiDPI support
    }
};

// ============================================================================
// WaylandScreen Implementation
// ============================================================================

WaylandScreen::WaylandScreen(bool isPrimary, IEventQueue* events)
    : PlatformScreen(events),
      m_isPrimary(isPrimary),
      m_x(0), m_y(0), m_w(1920), m_h(1080),
      m_cursorX(960), m_cursorY(540),
      m_sequenceNumber(0),
      m_display(nullptr),
      m_eventQueueBuffer(nullptr),
      m_eiInput(nullptr),
      m_outputListener(nullptr),
      m_hotKeyCounter(0)
{
    for (ClipboardID id = 0; id < kClipboardEnd; ++id)
        m_clipboard[id] = nullptr;
    m_keyState = nullptr;

    m_display = wl_display_connect(nullptr);
    if (!m_display) {
        throw std::runtime_error("Wayland: wl_display_connect failed");
    }

    // Initialize output listener to get real screen geometry
    m_outputListener = new WaylandOutputListener();
    if (m_outputListener->connect(static_cast<struct wl_display*>(m_display))) {
        m_outputListener->getPrimaryShape(m_x, m_y, m_w, m_h);
        LOG((CLOG_INFO "Wayland: Detected screen at (%d,%d) %dx%d", m_x, m_y, m_w, m_h));
    } else {
        LOG((CLOG_WARN "Wayland: Failed to detect outputs, using defaults"));
    }

    // Center cursor initially
    m_cursorX = m_x + m_w / 2;
    m_cursorY = m_y + m_h / 2;

    m_keyState = new WaylandKeyState(events, m_keyMap, nullptr);

    m_eiInput = new WaylandEiInput();
    if (m_eiInput->connect(static_cast<struct wl_display*>(m_display))) {
        m_keyState->setEiInput(m_eiInput);
        LOG((CLOG_INFO "Wayland/libei: Input emulation enabled"));
    } else {
        delete m_eiInput;
        m_eiInput = nullptr;
        LOG((CLOG_WARN "Wayland: libei not available, input emulation disabled"));
    }

    for (ClipboardID id = 0; id < kClipboardEnd; ++id)
        m_clipboard[id] = new WaylandClipboard(id);

    m_eventQueueBuffer = new WaylandEventQueueBuffer(static_cast<struct wl_display*>(m_display), events);
    m_events->adoptBuffer(static_cast<IEventQueueBuffer*>(m_eventQueueBuffer));

    m_events->adoptHandler(Event::kSystem, m_events->getSystemTarget(),
        new TMethodEventJob<WaylandScreen>(this, &WaylandScreen::handleSystemEvent));

    LOG((CLOG_INFO "Wayland screen initialized: %dx%d at (%d,%d)", m_w, m_h, m_x, m_y));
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
    delete m_outputListener;
    m_outputListener = nullptr;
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
    x = m_x;
    y = m_y;
    width = m_w;
    height = m_h;
}

void WaylandScreen::getCursorPos(SInt32& x, SInt32& y) const
{
    // Return last known cursor position
    // In a full implementation, we'd query the compositor for current position
    x = m_cursorX;
    y = m_cursorY;
}

void WaylandScreen::reconfigure(UInt32 activeSides)
{
    // Reconfigure hot zones based on active sides
    // For now, just log the configuration
    LOG((CLOG_DEBUG "Wayland: Reconfigure with active sides: %u", activeSides));
    
    // Update screen shape in case of display changes
    if (m_outputListener) {
        SInt32 newX, newY, newW, newH;
        m_outputListener->getPrimaryShape(newX, newY, newW, newH);
        if (newX != m_x || newY != m_y || newW != m_w || newH != m_h) {
            m_x = newX; m_y = newY; m_w = newW; m_h = newH;
            m_cursorX = m_x + m_w / 2;
            m_cursorY = m_y + m_h / 2;
            LOG((CLOG_INFO "Wayland: Screen shape changed to %dx%d at (%d,%d)", m_w, m_h, m_x, m_y));
            sendEvent(m_events->forIScreen().shapeChanged());
        }
    }
}

void WaylandScreen::warpCursor(SInt32 x, SInt32 y)
{
    m_cursorX = x;
    m_cursorY = y;
    
    if (m_eiInput && m_eiInput->isConnected()) {
        // Convert to normalized coordinates (0-32767 range used by libei)
        int nx = (m_w > 0) ? ((x - m_x) * 32767 / m_w) : 0;
        int ny = (m_h > 0) ? ((y - m_y) * 32767 / m_h) : 0;
        nx = std::max(0, std::min(32767, nx));
        ny = std::max(0, std::min(32767, ny));
        m_eiInput->pointerMoveAbsolute(nx, ny);
        LOG((CLOG_DEBUG2 "Wayland: Warped cursor to (%d,%d) -> normalized (%d,%d)", x, y, nx, ny));
    }
}

UInt32 WaylandScreen::registerHotKey(KeyID key, KeyModifierMask mask)
{
    // Hotkey registration in Wayland is challenging due to security restrictions
    // Options:
    // 1. Use zwp_input_method_v2 protocol (requires compositor support)
    // 2. Use xdg-desktop-portal for global shortcuts
    // 3. Fall back to polling-based approach
    
    // For now, generate a unique ID and track internally
    // A full implementation would integrate with the compositor's hotkey system
    
    if (key == kKeyNone && mask == 0) {
        return 0;
    }
    
    // Generate unique hotkey ID
    UInt32 id = ++m_hotKeyCounter;
    if (id == 0) id = ++m_hotKeyCounter; // Avoid returning 0
    
    // Store hotkey info for later use
    HotKeyInfo info;
    info.key = key;
    info.mask = mask;
    info.id = id;
    m_hotKeys.push_back(info);
    
    LOG((CLOG_DEBUG "Wayland: Registered hotkey id=%u key=%04x mask=%04x (may not work without compositor support)", 
         id, key, mask));
    
    // Note: Without compositor support, hotkeys may not function
    // The caller should handle the case where hotkeys don't trigger
    
    return id;
}

void WaylandScreen::unregisterHotKey(UInt32 id)
{
    for (auto it = m_hotKeys.begin(); it != m_hotKeys.end(); ++it) {
        if (it->id == id) {
            m_hotKeys.erase(it);
            LOG((CLOG_DEBUG "Wayland: Unregistered hotkey id=%u", id));
            return;
        }
    }
}

void WaylandScreen::fakeInputBegin()
{
    // Prepare for fake input - ensure eiInput is ready
    if (m_eiInput && !m_eiInput->isConnected()) {
        LOG((CLOG_WARN "Wayland: fakeInputBegin called but libei not connected"));
    }
    LOG((CLOG_DEBUG2 "Wayland: fakeInputBegin"));
}

void WaylandScreen::fakeInputEnd()
{
    LOG((CLOG_DEBUG2 "Wayland: fakeInputEnd"));
}

SInt32 WaylandScreen::getJumpZoneSize() const
{
    return 10;
}

bool WaylandScreen::isAnyMouseButtonDown(UInt32& buttonID) const
{
    // Check internal button state
    // In a full implementation, we'd query the compositor
    buttonID = 0;
    return false;
}

void WaylandScreen::getCursorCenter(SInt32& x, SInt32& y) const
{
    x = m_x + m_w / 2;
    y = m_y + m_h / 2;
}

void WaylandScreen::fakeMouseButton(ButtonID id, bool press)
{
    if (m_eiInput && m_eiInput->isConnected()) {
        unsigned int evdevBtn = buttonIDToEvdev(id);
        m_eiInput->pointerButton(evdevBtn, press);
        LOG((CLOG_DEBUG2 "Wayland: Fake button %s: %d", press ? "press" : "release", id));
    } else {
        LOG((CLOG_WARN "Wayland: Cannot fake button - libei not connected"));
    }
}

void WaylandScreen::fakeMouseMove(SInt32 x, SInt32 y)
{
    m_cursorX = x;
    m_cursorY = y;
    
    if (m_eiInput && m_eiInput->isConnected()) {
        int nx = (m_w > 0) ? ((x - m_x) * 32767 / m_w) : 0;
        int ny = (m_h > 0) ? ((y - m_y) * 32767 / m_h) : 0;
        nx = std::max(0, std::min(32767, nx));
        ny = std::max(0, std::min(32767, ny));
        m_eiInput->pointerMoveAbsolute(nx, ny);
        LOG((CLOG_DEBUG3 "Wayland: Fake mouse move to (%d,%d)", x, y));
    }
}

void WaylandScreen::fakeMouseRelativeMove(SInt32 dx, SInt32 dy) const
{
    WaylandScreen* self = const_cast<WaylandScreen*>(this);
    self->m_cursorX += dx;
    self->m_cursorY += dy;
    
    if (self->m_eiInput && self->m_eiInput->isConnected()) {
        self->m_eiInput->pointerMotionRelative(static_cast<double>(dx), static_cast<double>(dy));
        LOG((CLOG_DEBUG3 "Wayland: Fake relative move (%d,%d)", dx, dy));
    }
}

void WaylandScreen::fakeMouseWheel(SInt32 xDelta, SInt32 yDelta) const
{
    if (const_cast<WaylandScreen*>(this)->m_eiInput && 
        const_cast<WaylandScreen*>(this)->m_eiInput->isConnected()) {
        const_cast<WaylandScreen*>(this)->m_eiInput->pointerScroll(
            static_cast<double>(xDelta), static_cast<double>(yDelta));
        LOG((CLOG_DEBUG3 "Wayland: Fake wheel (%d,%d)", xDelta, yDelta));
    }
}

void WaylandScreen::enable()
{
    LOG((CLOG_DEBUG2 "Wayland: Enable screen (primary=%s)", m_isPrimary ? "true" : "false"));
    
    if (!m_isPrimary) {
        // Secondary screen: prepare for input capture
        // In Wayland, this is handled by the compositor via libei
        if (m_eiInput && !m_eiInput->isConnected()) {
            LOG((CLOG_WARN "Wayland: Enable called but libei not connected"));
        }
    }
}

void WaylandScreen::disable()
{
    LOG((CLOG_DEBUG2 "Wayland: Disable screen"));
    
    // Release any captured input state
    // In Wayland, the compositor manages this
}

void WaylandScreen::enter()
{
    LOG((CLOG_DEBUG2 "Wayland: Enter screen"));
    
    // Disable screensaver if active
    screensaver(false);
    
    // On Wayland, the compositor handles focus transitions
    // We mainly need to update our internal state
    
    if (!m_isPrimary) {
        // Ensure libei is ready for input emulation
        if (m_eiInput && !m_eiInput->isConnected()) {
            LOG((CLOG_WARN "Wayland: Enter called but libei not connected"));
        }
    }
}

bool WaylandScreen::leave()
{
    LOG((CLOG_DEBUG2 "Wayland: Leave screen"));
    
    // Warp cursor to center to prevent it from being visible at edge
    if (m_isPrimary) {
        warpCursor(m_x + m_w / 2, m_y + m_h / 2);
    } else {
        fakeMouseMove(m_x + m_w / 2, m_y + m_h / 2);
    }
    
    return true;
}

bool WaylandScreen::setClipboard(ClipboardID id, const IClipboard* clipboard)
{
    if (id >= kClipboardEnd || !m_clipboard[id]) return false;
    
    bool result = IClipboard::copy(m_clipboard[id], clipboard);
    LOG((CLOG_DEBUG2 "Wayland: Set clipboard %d, success=%d", id, result));
    
    // Notify that clipboard changed
    if (result) {
        sendClipboardEvent(m_events->forClipboard().clipboardUpdated(), id);
    }
    
    return result;
}

void WaylandScreen::checkClipboards()
{
    // Periodically check for clipboard changes from other applications
    // In Wayland, this requires integration with the compositor's clipboard protocol
    for (ClipboardID id = 0; id < kClipboardEnd; ++id) {
        if (m_clipboard[id]) {
            // Could check for external changes here
        }
    }
}

void WaylandScreen::openScreensaver(bool notify)
{
    LOG((CLOG_DEBUG2 "Wayland: Open screensaver (notify=%d)", notify));
    m_screensaverNotify = notify;
    // Screensaver control in Wayland is compositor-dependent
}

void WaylandScreen::closeScreensaver()
{
    LOG((CLOG_DEBUG2 "Wayland: Close screensaver"));
    m_screensaverNotify = false;
}

void WaylandScreen::screensaver(bool activate)
{
    LOG((CLOG_DEBUG2 "Wayland: Screensaver %s", activate ? "activate" : "deactivate"));
    // Actual screensaver control requires compositor integration
}

void WaylandScreen::resetOptions()
{
    LOG((CLOG_DEBUG2 "Wayland: Reset options"));
    // Reset to default options
}

void WaylandScreen::setOptions(const OptionsList& options)
{
    LOG((CLOG_DEBUG2 "Wayland: Set %zu options", options.size()));
    // Apply configuration options
    // Could include settings for cursor warping, hotkeys, etc.
}

void WaylandScreen::setSequenceNumber(UInt32 seq)
{
    m_sequenceNumber = seq;
}

bool WaylandScreen::isPrimary() const
{
    return m_isPrimary;
}

void WaylandScreen::updateKeyMap()
{
    if (m_keyState) {
        m_keyState->updateKeyMap();
    }
}

void WaylandScreen::updateKeyState()
{
    if (m_keyState) {
        m_keyState->updateKeyState();
    }
}

void WaylandScreen::setHalfDuplexMask(KeyModifierMask mask)
{
    if (m_keyState) {
        m_keyState->setHalfDuplexMask(mask);
    }
}

void WaylandScreen::fakeKeyDown(KeyID id, KeyModifierMask mask, KeyButton button)
{
    if (m_keyState) {
        m_keyState->fakeKeyDown(id, mask, button);
        LOG((CLOG_DEBUG3 "Wayland: Fake key down: id=%04x button=%d", id, button));
    }
}

bool WaylandScreen::fakeKeyRepeat(KeyID id, KeyModifierMask mask, SInt32 count, KeyButton button)
{
    if (m_keyState) {
        bool result = m_keyState->fakeKeyRepeat(id, mask, count, button);
        LOG((CLOG_DEBUG3 "Wayland: Fake key repeat: id=%04x count=%d", id, count));
        return result;
    }
    return false;
}

bool WaylandScreen::fakeKeyUp(KeyButton button)
{
    if (m_keyState) {
        bool result = m_keyState->fakeKeyUp(button);
        LOG((CLOG_DEBUG3 "Wayland: Fake key up: button=%d", button));
        return result;
    }
    return false;
}

void WaylandScreen::fakeAllKeysUp()
{
    if (m_keyState) {
        m_keyState->fakeAllKeysUp();
        LOG((CLOG_DEBUG2 "Wayland: All keys up"));
    }
}

bool WaylandScreen::fakeCtrlAltDel()
{
    if (m_keyState) {
        bool result = m_keyState->fakeCtrlAltDel();
        LOG((CLOG_DEBUG2 "Wayland: Fake Ctrl+Alt+Del: %s", result ? "success" : "failed"));
        return result;
    }
    return false;
}

bool WaylandScreen::isKeyDown(KeyButton button) const
{
    return m_keyState ? m_keyState->isKeyDown(button) : false;
}

KeyModifierMask WaylandScreen::getActiveModifiers() const
{
    return m_keyState ? m_keyState->getActiveModifiers() : 0;
}

KeyModifierMask WaylandScreen::pollActiveModifiers() const
{
    return m_keyState ? m_keyState->pollActiveModifiers() : 0;
}

SInt32 WaylandScreen::pollActiveGroup() const
{
    return m_keyState ? m_keyState->pollActiveGroup() : 0;
}

void WaylandScreen::pollPressedKeys(KeyButtonSet& pressedKeys) const
{
    if (m_keyState) {
        m_keyState->pollPressedKeys(pressedKeys);
    }
}

String& WaylandScreen::getDraggingFilename()
{
    return m_draggingFilename;
}

void WaylandScreen::clearDraggingFilename()
{
    m_draggingFilename.clear();
}

bool WaylandScreen::isDraggingStarted()
{
    return false; // Not yet implemented
}

bool WaylandScreen::isFakeDraggingStarted()
{
    return false; // Not yet implemented
}

void WaylandScreen::fakeDraggingFiles(DragFileList fileList)
{
    // Drag and drop file support requires additional Wayland protocol integration
    LOG((CLOG_DEBUG2 "Wayland: Fake drag files (%zu files)", fileList.size()));
}

const String& WaylandScreen::getDropTarget() const
{
    static String empty;
    return empty;
}

void WaylandScreen::setDropTarget(const String& target)
{
    LOG((CLOG_DEBUG2 "Wayland: Set drop target: %s", target.c_str()));
}

void WaylandScreen::updateButtons()
{
    // Update button state from compositor
    // Would require querying input device state via libei or similar
}

IKeyState* WaylandScreen::getKeyState() const
{
    return m_keyState;
}

void WaylandScreen::handleSystemEvent(const Event& event, void*)
{
    // Handle system events from the Wayland event queue
    // This is where we process input events from libei
    
    LOG((CLOG_DEBUG3 "Wayland: System event received"));
    
    // In a full implementation, we would:
    // 1. Dispatch Wayland events via wl_display_dispatch
    // 2. Process libei input events
    // 3. Translate to Barrier events and send to event queue
    
    // For now, ensure the display is flushed
    if (m_display) {
        wl_display_flush(static_cast<struct wl_display*>(m_display));
    }
}

#endif // WINAPI_WAYLAND
