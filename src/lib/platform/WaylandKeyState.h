/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#pragma once

#if WINAPI_WAYLAND

#include "barrier/IKeyState.h"
#include "barrier/KeyMap.h"
#include "common/stdset.h"

class WaylandEiInput;

class WaylandKeyState : public IKeyState {
public:
    WaylandKeyState(IEventQueue* events, barrier::KeyMap& keyMap, WaylandEiInput* eiInput);
    virtual ~WaylandKeyState();

    void setEiInput(WaylandEiInput* eiInput) { m_eiInput = eiInput; }

    void        updateKeyMap() override;
    void        updateKeyState() override;
    void        setHalfDuplexMask(KeyModifierMask) override;
    void        fakeKeyDown(KeyID id, KeyModifierMask mask, KeyButton button) override;
    bool        fakeKeyRepeat(KeyID id, KeyModifierMask mask, SInt32 count, KeyButton button) override;
    bool        fakeKeyUp(KeyButton button) override;
    void        fakeAllKeysUp() override;
    bool        fakeCtrlAltDel() override;
    bool        fakeMediaKey(KeyID id) override;
    bool        isKeyDown(KeyButton) const override;
    KeyModifierMask getActiveModifiers() const override;
    KeyModifierMask pollActiveModifiers() const override;
    SInt32      pollActiveGroup() const override;
    void        pollPressedKeys(KeyButtonSet& pressedKeys) const override;

private:
    barrier::KeyMap* m_keyMap;
    WaylandEiInput*  m_eiInput;
    KeyModifierMask  m_activeModifiers;
    std::set<KeyButton> m_pressedKeys;
};

#endif // WINAPI_WAYLAND
