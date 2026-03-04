# barrier -- mouse and keyboard sharing utility
# Copyright (C) 2012-2016 Symless Ltd.
# Copyright (C) 2009 Nick Bolton
#
# This package is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# found in the file LICENSE that should have accompanied this file.
#
# This package is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

if (WIN32)
    file(GLOB headers "MSWindows*.h" "ImmuneKeysReader.h" "synwinhk.h")
    file(GLOB sources "MSWindows*.cpp" "ImmuneKeysReader.cpp")
elseif (APPLE)
    file(GLOB headers "OSX*.h" "IOSX*.h")
    file(GLOB sources "OSX*.cpp" "IOSX*.cpp" "OSX*.m" "OSX*.mm")
elseif (UNIX)
    file(GLOB headers "XWindows*.h")
    file(GLOB sources "XWindows*.cpp")
    if (WAYLAND_FOUND)
        list(APPEND headers "WaylandScreen.h" "WaylandEventQueueBuffer.h" "WaylandClipboard.h" "WaylandKeyState.h" "WaylandEiInput.h")
        list(APPEND sources "WaylandScreen.cpp" "WaylandEventQueueBuffer.cpp" "WaylandClipboard.cpp" "WaylandKeyState.cpp" "WaylandEiInput.cpp")
    endif()
endif()

if (BARRIER_ADD_HEADERS)
    list(APPEND sources ${headers})
endif()

if (APPLE)
    list(APPEND inc
        /System/Library/Frameworks
    )
endif()

include_directories(${inc})
if (WAYLAND_FOUND)
    include_directories(${WAYLAND_CLIENT_INCLUDE_DIRS} ${LIBEI_INCLUDE_DIRS})
endif()
add_library(platform STATIC ${sources})
target_link_libraries(platform client ${libs})

if (UNIX)
    target_link_libraries(platform io net ipc synlib client ${libs})
    if (WAYLAND_FOUND)
        target_link_libraries(platform ${WAYLAND_CLIENT_LIBRARIES} ${LIBEI_LIBRARIES})
    endif()
endif()

if (APPLE)
    find_library(COCOA_LIBRARY Cocoa)
    target_link_libraries(platform ${COCOA_LIBRARY})
endif()
