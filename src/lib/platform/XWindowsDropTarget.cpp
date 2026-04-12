/*
 * barrier -- mouse and keyboard sharing utility
 * Copyright (C) 2014-2016 Symless Ltd.
 *
 * This package is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * found in the file LICENSE that should have accompanied this file.
 *
 * This package is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "platform/XWindowsDropTarget.h"
#include "platform/XWindowsScreen.h"
#include "barrier/DropHelper.h"
#include "base/Log.h"
#include "base/IEventQueue.h"
#include "base/TMethodEventJob.h"

#include <cstdlib>
#include <cstring>
#include <algorithm>

XWindowsDropTarget* XWindowsDropTarget::s_instance = NULL;

XWindowsDropTarget::XWindowsDropTarget(XWindowsScreen* screen, Display* display, Window window) :
    m_screen(screen),
    m_display(display),
    m_window(window),
    m_draggingStarted(false),
    m_fakeDraggingStarted(false),
    m_dragSource(None),
    m_xdndVersion(0),
    m_dropAccepted(false)
{
    // Initialize XDnD atoms
    m_XdndAware = XInternAtom(m_display, "XdndAware", False);
    m_XdndEnter = XInternAtom(m_display, "XdndEnter", False);
    m_XdndPosition = XInternAtom(m_display, "XdndPosition", False);
    m_XdndStatus = XInternAtom(m_display, "XdndStatus", False);
    m_XdndDrop = XInternAtom(m_display, "XdndDrop", False);
    m_XdndFinished = XInternAtom(m_display, "XdndFinished", False);
    m_XdndLeave = XInternAtom(m_display, "XdndLeave", False);
    m_XdndSelection = XInternAtom(m_display, "XdndSelection", False);
    m_XdndTypeList = XInternAtom(m_display, "XdndTypeList", False);
    m_textPlain = XInternAtom(m_display, "text/plain", False);
    m_textUriList = XInternAtom(m_display, "text/uri-list", False);
    m_targetUriList = XInternAtom(m_display, "URI_LIST", False);
    
    s_instance = this;
}

XWindowsDropTarget::~XWindowsDropTarget()
{
    s_instance = NULL;
}

void
XWindowsDropTarget::initialize()
{
    // Advertise XDnD version support (version 3 is widely compatible)
    const int version = 3;
    XChangeProperty(m_display, m_window, m_XdndAware, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char*>(&version), 1);
    
    LOG((CLOG_DEBUG "XDnD initialized on window %lx", m_window));
}

void
XWindowsDropTarget::handleClientMessage(XClientMessageEvent& event)
{
    if (event.message_type == m_XdndEnter) {
        Window source;
        int version;
        if (parseXdndEnter(event, source, version)) {
            m_dragSource = source;
            m_xdndVersion = std::min(version, 3);
            LOG((CLOG_DEBUG "XdndEnter from window %lx, version %d", source, version));
            
            // Check if the source supports text/uri-list
            // For now, we accept all drops and filter later
            sendXdndStatus(source, true);
        }
    }
    else if (event.message_type == m_XdndPosition) {
        int x, y;
        if (parseXdndPosition(event, x, y)) {
            LOG((CLOG_DEBUG "XdndPosition at (%d, %d)", x, y));
            
            // Always accept the drop position for now
            sendXdndStatus(m_dragSource, true);
        }
    }
    else if (event.message_type == m_XdndDrop) {
        LOG((CLOG_DEBUG "XdndDrop received"));
        
        // Request the data from the source
        requestXdndData(m_dragSource, m_textUriList);
        
        // Send finish message
        sendXdndFinish(m_dragSource, true);
    }
    else if (event.message_type == m_XdndLeave) {
        LOG((CLOG_DEBUG "XdndLeave received"));
        clearDraggingFilename();
        m_dragSource = None;
        m_dropAccepted = false;
    }
}

void
XWindowsDropTarget::handleSelectionRequest(XSelectionRequestEvent& event)
{
    // Handle selection requests if we're the drag source
    if (event.selection == m_XdndSelection && event.target == m_textUriList) {
        // We're providing data, not receiving
        LOG((CLOG_DEBUG "SelectionRequest for URI_LIST as source"));
    }
}

void
XWindowsDropTarget::handleSelection(XSelectionEvent& event)
{
    if (event.property == None) {
        LOG((CLOG_WARN "Selection request failed"));
        return;
    }
    
    // Read the dropped data
    Atom actualType;
    int actualFormat;
    unsigned long nitems;
    unsigned long bytesAfter;
    unsigned char* data = nullptr;
    
    if (XGetWindowProperty(m_display, m_window, event.property, 0, ~0L,
                           False, AnyPropertyType, &actualType, &actualFormat,
                           &nitems, &bytesAfter, &data) != Success) {
        LOG((CLOG_WARN "Failed to read selection property"));
        return;
    }
    
    if (data != nullptr && nitems > 0) {
        String uriData(reinterpret_cast<char*>(data), nitems);
        XFree(data);
        
        LOG((CLOG_DEBUG "Received URI data: %s", uriData.c_str()));
        handleUriList(uriData);
    }
    
    // Delete the property
    XDeleteProperty(m_display, m_window, event.property);
}

bool
XWindowsDropTarget::parseXdndEnter(XClientMessageEvent& event, Window& source, int& version)
{
    source = static_cast<Window>(event.data.l[0]);
    version = (event.data.l[1] >> 24) & 0xFF;
    
    // Check if more than 3 types are specified (requires type list)
    bool moreTypes = (event.data.l[1] & 0x1) != 0;
    
    if (moreTypes) {
        // Need to fetch the type list from the source window
        // For simplicity, we'll accept anyway and filter on drop
        LOG((CLOG_DEBUG "XdndEnter with extended type list"));
    }
    
    return true;
}

bool
XWindowsDropTarget::parseXdndPosition(XClientMessageEvent& event, int& x, int& y)
{
    x = static_cast<int>(event.data.l[2] >> 16) & 0xFFFF;
    y = static_cast<int>(event.data.l[2] & 0xFFFF);
    return true;
}

void
XWindowsDropTarget::sendXdndStatus(Window source, bool accept)
{
    XClientMessageEvent event;
    memset(&event, 0, sizeof(event));
    event.type = ClientMessage;
    event.display = m_display;
    event.window = source;
    event.message_type = m_XdndStatus;
    event.format = 32;
    event.data.l[0] = static_cast<long>(m_window);
    event.data.l[1] = accept ? 1 : 0;
    
    // Set accepted rectangle (0,0,0,0 means entire window)
    event.data.l[2] = 0;
    event.data.l[3] = 0;
    event.data.l[4] = 0;
    event.data.l[5] = 0;
    
    XSendEvent(m_display, source, False, NoEventMask, reinterpret_cast<XEvent*>(&event));
    XFlush(m_display);
}

void
XWindowsDropTarget::sendXdndFinish(Window source, bool accepted)
{
    XClientMessageEvent event;
    memset(&event, 0, sizeof(event));
    event.type = ClientMessage;
    event.display = m_display;
    event.window = source;
    event.message_type = m_XdndFinished;
    event.format = 32;
    event.data.l[0] = static_cast<long>(m_window);
    event.data.l[1] = accepted ? 1 : 0;
    event.data.l[2] = 0; // No specific action
    
    XSendEvent(m_display, source, False, NoEventMask, reinterpret_cast<XEvent*>(&event));
    XFlush(m_display);
}

void
XWindowsDropTarget::requestXdndData(Window source, Atom type)
{
    XConvertSelection(m_display, m_XdndSelection, type, m_XdndSelection, m_window, CurrentTime);
    XFlush(m_display);
}

void
XWindowsDropTarget::handleUriList(String data)
{
    DragFileList fileList;
    
    // Parse the URI list (one URI per line, # comments allowed)
    size_t pos = 0;
    while (pos < data.size()) {
        // Find end of line
        size_t endPos = data.find('\n', pos);
        if (endPos == String::npos) {
            endPos = data.size();
        }
        
        // Extract line and trim whitespace
        String line = data.substr(pos, endPos - pos);
        
        // Remove carriage return if present
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        
        // Skip empty lines and comments
        if (!line.empty() && line[0] != '#') {
            String filePath = uriToFilePath(line);
            if (!filePath.empty()) {
                DragInformation info;
                info.setFilename(filePath);
                
                // Get file size
                try {
                    struct stat st;
                    if (stat(filePath.c_str(), &st) == 0) {
                        info.setFilesize(st.st_size);
                    } else {
                        info.setFilesize(0);
                    }
                } catch (...) {
                    info.setFilesize(0);
                }
                
                fileList.push_back(info);
                LOG((CLOG_DEBUG "Parsed file: %s (size: %zu)", filePath.c_str(), info.getFilesize()));
            }
        }
        
        pos = endPos + 1;
    }
    
    if (!fileList.empty()) {
        // Store the first filename for compatibility
        setDraggingFilename(fileList[0].getFilename());
        setDraggingStarted(true);
        
        // Create serialized data for transfer
        String serializedData;
        DragInformation::setupDragInfo(fileList, serializedData);
        
        // Write files to drop directory
        String dropDir = m_screen->getDropTarget();
        if (!dropDir.empty()) {
            DropHelper::writeToDir(dropDir, fileList, serializedData);
            LOG((CLOG_INFO "Dropped %zu files to %s", fileList.size(), dropDir.c_str()));
        }
        
        // Clear dragging state after processing
        clearDraggingFilename();
        setDraggingStarted(false);
    } else {
        LOG((CLOG_WARN "No valid files in URI list"));
    }
}

String
XWindowsDropTarget::uriToFilePath(const String& uri)
{
    // Handle file:// URIs
    const String filePrefix = "file://";
    if (uri.compare(0, filePrefix.size(), filePrefix) != 0) {
        // Not a file URI, return as-is (might be a relative path)
        return uri;
    }
    
    String filePath = uri.substr(filePrefix.size());
    
    // Handle localhost variant: file://localhost/path
    const String localhostPrefix = "localhost";
    if (filePath.compare(0, localhostPrefix.size(), localhostPrefix) == 0) {
        filePath = filePath.substr(localhostPrefix.size());
    }
    
    // Decode percent-encoded characters
    String decoded;
    decoded.reserve(filePath.size());
    for (size_t i = 0; i < filePath.size(); ++i) {
        if (filePath[i] == '%' && i + 2 < filePath.size()) {
            // Decode hex value
            char hex[3] = { filePath[i+1], filePath[i+2], 0 };
            char ch = static_cast<char>(strtol(hex, nullptr, 16));
            decoded += ch;
            i += 2;
        } else {
            decoded += filePath[i];
        }
    }
    
    return decoded;
}

void
XWindowsDropTarget::setDraggingFilename(const String& filename)
{
    m_dragFilename = filename;
}

String
XWindowsDropTarget::getDraggingFilename()
{
    return m_dragFilename;
}

void
XWindowsDropTarget::clearDraggingFilename()
{
    m_dragFilename.clear();
}

bool
XWindowsDropTarget::isDraggingStarted() const
{
    return m_draggingStarted;
}

void
XWindowsDropTarget::setDraggingStarted(bool started)
{
    m_draggingStarted = started;
}

bool
XWindowsDropTarget::isFakeDraggingStarted() const
{
    return m_fakeDraggingStarted;
}

void
XWindowsDropTarget::setFakeDraggingStarted(bool started)
{
    m_fakeDraggingStarted = started;
}

void
XWindowsDropTarget::fakeDraggingFiles(DragFileList fileList)
{
    m_fakeDragFileList = fileList;
    m_fakeDraggingStarted = true;
    LOG((CLOG_DEBUG "Fake dragging %zu files", fileList.size()));
}
