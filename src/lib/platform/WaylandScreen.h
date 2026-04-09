/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 *
 * This package is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * found in the file LICENSE that should have accompanied this file.
 */

#pragma once

#if WINAPI_WAYLAND

#include "barrier/PlatformScreen.h"
#include "barrier/KeyMap.h"
#include "barrier/clipboard_types.h"
#include "common/stdset.h"
#include "common/stdvector.h"

class WaylandClipboard;
class WaylandKeyState;
class WaylandEiInput;
class IEventQueue;

//! Returns true if the current session is Wayland (e.g. WAYLAND_DISPLAY is set).
bool isWaylandSession();

//! Implementation of IPlatformScreen for Wayland (libei + wayland-client).
class WaylandScreen : public PlatformScreen {
public:
    WaylandScreen(bool isPrimary, IEventQueue* events);
    virtual ~WaylandScreen();

    void*        getEventTarget() const override;
    bool        getClipboard(ClipboardID id, IClipboard*) const override;
    void        getShape(SInt32& x, SInt32& y, SInt32& width, SInt32& height) const override;
    void        getCursorPos(SInt32& x, SInt32& y) const override;

    void        reconfigure(UInt32 activeSides) override;
    void        warpCursor(SInt32 x, SInt32 y) override;
    UInt32      registerHotKey(KeyID key, KeyModifierMask mask) override;
    void        unregisterHotKey(UInt32 id) override;
    void        fakeInputBegin() override;
    void        fakeInputEnd() override;
    SInt32      getJumpZoneSize() const override;
    bool        isAnyMouseButtonDown(UInt32& buttonID) const override;
    void        getCursorCenter(SInt32& x, SInt32& y) const override;

    void        fakeMouseButton(ButtonID id, bool press) override;
    void        fakeMouseMove(SInt32 x, SInt32 y) override;
    void        fakeMouseRelativeMove(SInt32 dx, SInt32 dy) const override;
    void        fakeMouseWheel(SInt32 xDelta, SInt32 yDelta) const override;

    void        enable() override;
    void        disable() override;
    void        enter() override;
    bool        leave() override;
    bool        setClipboard(ClipboardID, const IClipboard*) override;
    void        checkClipboards() override;
    void        openScreensaver(bool notify) override;
    void        closeScreensaver() override;
    void        screensaver(bool activate) override;
    void        resetOptions() override;
    void        setOptions(const OptionsList& options) override;
    void        setSequenceNumber(UInt32) override;
    bool        isPrimary() const override;

    void        updateKeyMap() override;
    void        updateKeyState() override;
    void        setHalfDuplexMask(KeyModifierMask) override;
    void        fakeKeyDown(KeyID id, KeyModifierMask mask, KeyButton button) override;
    bool        fakeKeyRepeat(KeyID id, KeyModifierMask mask, SInt32 count, KeyButton button) override;
    bool        fakeKeyUp(KeyButton button) override;
    void        fakeAllKeysUp() override;
    bool        fakeCtrlAltDel() override;
    bool        isKeyDown(KeyButton) const override;
    KeyModifierMask getActiveModifiers() const override;
    KeyModifierMask pollActiveModifiers() const override;
    SInt32      pollActiveGroup() const override;
    void        pollPressedKeys(KeyButtonSet& pressedKeys) const override;

    String&     getDraggingFilename() override;
    void        clearDraggingFilename() override;
    bool        isDraggingStarted() override;
    bool        isFakeDraggingStarted() override;
    void        fakeDraggingFiles(DragFileList fileList) override;
    const String& getDropTarget() const override;
    void        setDropTarget(const String&) override;

protected:
    void        updateButtons() override;
    IKeyState*  getKeyState() const override;
    void        handleSystemEvent(const Event& event, void*) override;

private:
    bool                      m_isPrimary;
    SInt32                    m_x, m_y, m_w, m_h;
    SInt32                    m_cursorX, m_cursorY;
    UInt32                    m_sequenceNumber;
    String                    m_draggingFilename;
    WaylandClipboard*         m_clipboard[kClipboardEnd];
    barrier::KeyMap           m_keyMap;
    WaylandKeyState*          m_keyState;
    WaylandEiInput*           m_eiInput;
    void*                     m_display;
    void*                     m_eventQueueBuffer;
    
    // New members for enhanced Wayland support
    class WaylandOutputListener* m_outputListener;
    UInt32                    m_hotKeyCounter;
    
    // Hotkey information structure
    struct HotKeyInfo {
        UInt32 id;
        KeyID key;
        KeyModifierMask mask;
    };
    std::vector<HotKeyInfo>   m_hotKeys;
    
    // Screensaver notification flag
    bool                      m_screensaverNotify;
};

#endif // WINAPI_WAYLAND
