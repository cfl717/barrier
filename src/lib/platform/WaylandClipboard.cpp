/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#if WINAPI_WAYLAND

#include "platform/WaylandClipboard.h"
#include <cstring>

WaylandClipboard::WaylandClipboard(ClipboardID id)
    : m_id(id),
      m_time(0)
{
    for (int i = 0; i < kNumFormats; ++i)
        m_data[i].clear();
}

WaylandClipboard::~WaylandClipboard()
{
}

bool WaylandClipboard::empty()
{
    for (int i = 0; i < kNumFormats; ++i)
        m_data[i].clear();
    return true;
}

void WaylandClipboard::add(EFormat format, const String& data)
{
    if (format >= 0 && format < kNumFormats)
        m_data[format] = data;
}

bool WaylandClipboard::open(Time time) const
{
    m_time = time;
    return true;
}

void WaylandClipboard::close() const
{
}

IClipboard::Time WaylandClipboard::getTime() const
{
    return m_time;
}

bool WaylandClipboard::has(EFormat format) const
{
    return (format >= 0 && format < kNumFormats && !m_data[format].empty());
}

String WaylandClipboard::get(EFormat format) const
{
    if (format >= 0 && format < kNumFormats)
        return m_data[format];
    return String();
}

#endif // WINAPI_WAYLAND
