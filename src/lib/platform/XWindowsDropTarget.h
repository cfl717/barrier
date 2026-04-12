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

#pragma once

#include "barrier/DragInformation.h"
#include "base/String.h"
#include <X11/Xlib.h>
#include <X11/Xatom.h>

class XWindowsScreen;

class XWindowsDropTarget {
public:
    XWindowsDropTarget(XWindowsScreen* screen, Display* display, Window window);
    ~XWindowsDropTarget();

    // XDnD event handlers
    void handleClientMessage(XClientMessageEvent& event);
    void handleSelectionRequest(XSelectionRequestEvent& event);
    void handleSelection(XSelectionEvent& event);

    // Drag and drop state management
    void setDraggingFilename(const String& filename);
    String getDraggingFilename();
    void clearDraggingFilename();
    
    bool isDraggingStarted() const;
    void setDraggingStarted(bool started);
    
    bool isFakeDraggingStarted() const;
    void setFakeDraggingStarted(bool started);
    
    void fakeDraggingFiles(DragFileList fileList);

    // Initialize XDnD support
    void initialize();
    
private:
    bool parseXdndPosition(XClientMessageEvent& event, int& x, int& y);
    bool parseXdndEnter(XClientMessageEvent& event, Window& source, int& version);
    void sendXdndStatus(Window source, bool accept);
    void sendXdndFinish(Window source, bool accepted);
    void requestXdndData(Window source, Atom type);
    void handleUriList(String data);
    String uriToFilePath(const String& uri);
    
    XWindowsScreen* m_screen;
    Display* m_display;
    Window m_window;
    
    // XDnD atoms
    Atom m_XdndAware;
    Atom m_XdndEnter;
    Atom m_XdndPosition;
    Atom m_XdndStatus;
    Atom m_XdndDrop;
    Atom m_XdndFinished;
    Atom m_XdndLeave;
    Atom m_XdndSelection;
    Atom m_XdndTypeList;
    Atom m_textPlain;
    Atom m_textUriList;
    Atom m_targetUriList;
    
    // State
    bool m_draggingStarted;
    bool m_fakeDraggingStarted;
    String m_dragFilename;
    DragFileList m_fakeDragFileList;
    Window m_dragSource;
    int m_xdndVersion;
    bool m_dropAccepted;
    
    static XWindowsDropTarget* s_instance;
};
