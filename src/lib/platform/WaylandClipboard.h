/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#pragma once

#if WINAPI_WAYLAND

#include "barrier/clipboard_types.h"
#include "barrier/IClipboard.h"

class WaylandClipboard : public IClipboard {
public:
    WaylandClipboard(ClipboardID id);
    virtual ~WaylandClipboard();

    bool        empty() override;
    void        add(EFormat, const String& data) override;
    bool        open(Time time) const override;
    void        close() const override;
    Time        getTime() const override;
    bool        has(EFormat) const override;
    String      get(EFormat) const override;

private:
    ClipboardID m_id;
    mutable Time m_time;
    mutable String m_data[kNumFormats];
};

#endif // WINAPI_WAYLAND
