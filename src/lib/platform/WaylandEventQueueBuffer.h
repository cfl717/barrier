/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#pragma once

#if WINAPI_WAYLAND

#include "mt/Mutex.h"
#include "base/IEventQueueBuffer.h"
#include "common/stdvector.h"

struct wl_display;
class IEventQueue;

class WaylandEventQueueBuffer : public IEventQueueBuffer {
public:
    WaylandEventQueueBuffer(struct wl_display* display, IEventQueue* events);
    virtual ~WaylandEventQueueBuffer();

    void        init() override;
    void        waitForEvent(double timeout) override;
    Type        getEvent(Event& event, UInt32& dataID) override;
    bool        addEvent(UInt32 dataID) override;
    bool        isEmpty() const override;
    EventQueueTimer* newTimer(double duration, bool oneShot) const override;
    void        deleteTimer(EventQueueTimer*) const override;

private:
    struct wl_display* m_display;
    IEventQueue*       m_events;
    Mutex              m_mutex;
    std::vector<UInt32> m_postedEvents;
    int                m_pipefd[2];
};

#endif // WINAPI_WAYLAND
