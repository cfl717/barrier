/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2018 Debauchee Open Source Group
 */

#if WINAPI_WAYLAND

#include "platform/WaylandEventQueueBuffer.h"
#include "base/Event.h"
#include "mt/Lock.h"
#include "mt/Thread.h"

#include <wayland-client.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <cstring>

class EventQueueTimer { };

WaylandEventQueueBuffer::WaylandEventQueueBuffer(struct wl_display* display, IEventQueue* events)
    : m_display(display),
      m_events(events)
{
    if (pipe(m_pipefd) != 0) {
        m_pipefd[0] = m_pipefd[1] = -1;
    } else {
        int flags = fcntl(m_pipefd[0], F_GETFL);
        if (flags >= 0)
            fcntl(m_pipefd[0], F_SETFL, flags | O_NONBLOCK);
        flags = fcntl(m_pipefd[1], F_GETFL);
        if (flags >= 0)
            fcntl(m_pipefd[1], F_SETFL, flags | O_NONBLOCK);
    }
}

WaylandEventQueueBuffer::~WaylandEventQueueBuffer()
{
    if (m_pipefd[0] >= 0) close(m_pipefd[0]);
    if (m_pipefd[1] >= 0) close(m_pipefd[1]);
}

void WaylandEventQueueBuffer::init()
{
}

void WaylandEventQueueBuffer::waitForEvent(double timeout)
{
    Thread::testCancel();
    if (m_pipefd[0] >= 0) {
        char buf[16];
        while (read(m_pipefd[0], buf, sizeof(buf)) > 0) { }
    }
    {
        Lock lock(&m_mutex);
        if (!m_postedEvents.empty())
            return;
    }
    int wl_fd = wl_display_get_fd(m_display);
    struct pollfd pfds[2];
    pfds[0].fd = wl_fd;
    pfds[0].events = POLLIN;
    pfds[1].fd = m_pipefd[0] >= 0 ? m_pipefd[0] : -1;
    pfds[1].events = POLLIN;
    int timeoutMs = (timeout < 0.0) ? -1 : static_cast<int>(1000.0 * timeout);
    poll(pfds, (m_pipefd[0] >= 0) ? 2 : 1, timeoutMs > 0 ? timeoutMs : 50);
    if (pfds[0].revents & POLLIN)
        wl_display_dispatch(m_display);
}

IEventQueueBuffer::Type WaylandEventQueueBuffer::getEvent(Event& event, UInt32& dataID)
{
    Lock lock(&m_mutex);
    if (!m_postedEvents.empty()) {
        dataID = m_postedEvents.front();
        m_postedEvents.erase(m_postedEvents.begin());
        return kUser;
    }
    return kNone;
}

bool WaylandEventQueueBuffer::addEvent(UInt32 dataID)
{
    Lock lock(&m_mutex);
    m_postedEvents.push_back(dataID);
    if (m_pipefd[1] >= 0) {
        char c = 0;
        write(m_pipefd[1], &c, 1);
    }
    return true;
}

bool WaylandEventQueueBuffer::isEmpty() const
{
    Lock lock(&m_mutex);
    return m_postedEvents.empty();
}

EventQueueTimer* WaylandEventQueueBuffer::newTimer(double duration, bool oneShot) const
{
    return new EventQueueTimer();
}

void WaylandEventQueueBuffer::deleteTimer(EventQueueTimer* timer) const
{
    delete timer;
}

#endif // WINAPI_WAYLAND
