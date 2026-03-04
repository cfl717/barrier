/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#if WINAPI_WAYLAND

#include "platform/WaylandKeyState.h"
#include "platform/WaylandEiInput.h"

WaylandKeyState::WaylandKeyState(IEventQueue* events, barrier::KeyMap& keyMap, WaylandEiInput* eiInput)
    : IKeyState(events),
      m_keyMap(&keyMap),
      m_eiInput(eiInput),
      m_activeModifiers(0)
{
}

WaylandKeyState::~WaylandKeyState()
{
}

void WaylandKeyState::updateKeyMap()
{
}

void WaylandKeyState::updateKeyState()
{
}

void WaylandKeyState::setHalfDuplexMask(KeyModifierMask)
{
}

void WaylandKeyState::fakeKeyDown(KeyID, KeyModifierMask mask, KeyButton button)
{
    m_activeModifiers = mask;
    m_pressedKeys.insert(button);
    if (m_eiInput && m_eiInput->isConnected())
        m_eiInput->keyboardKey(static_cast<unsigned int>(button), true);
}

bool WaylandKeyState::fakeKeyRepeat(KeyID, KeyModifierMask, SInt32, KeyButton)
{
    return true;
}

bool WaylandKeyState::fakeKeyUp(KeyButton button)
{
    m_pressedKeys.erase(button);
    if (m_eiInput && m_eiInput->isConnected())
        m_eiInput->keyboardKey(static_cast<unsigned int>(button), false);
    return true;
}

void WaylandKeyState::fakeAllKeysUp()
{
    m_pressedKeys.clear();
    m_activeModifiers = 0;
}

bool WaylandKeyState::fakeCtrlAltDel()
{
    return false;
}

bool WaylandKeyState::fakeMediaKey(KeyID)
{
    return false;
}

bool WaylandKeyState::isKeyDown(KeyButton button) const
{
    return m_pressedKeys.find(button) != m_pressedKeys.end();
}

KeyModifierMask WaylandKeyState::getActiveModifiers() const
{
    return m_activeModifiers;
}

KeyModifierMask WaylandKeyState::pollActiveModifiers() const
{
    return m_activeModifiers;
}

SInt32 WaylandKeyState::pollActiveGroup() const
{
    return 0;
}

void WaylandKeyState::pollPressedKeys(KeyButtonSet& pressedKeys) const
{
    for (KeyButton b : m_pressedKeys)
        pressedKeys.insert(b);
}

#endif // WINAPI_WAYLAND
