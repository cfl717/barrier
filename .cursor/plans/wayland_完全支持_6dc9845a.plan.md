---
name: Wayland 完全支持
overview: 在 Linux 上为 Barrier 增加原生 Wayland 支持：通过 CMake 可选编译 Wayland + libei 后端，运行时与 X11 自动/手动切换；先实现“客户端（secondary）在 Wayland”的完整功能（输入注入、剪贴板、几何），主屏（server）在 Wayland 上的输入捕获作为后续阶段并依赖 compositor 协议支持。
todos: []
isProject: false
---

# 添加对 Wayland 的完全支持

## 架构与约束

- 现有 Linux 仅编译 X11 后端：CMake 在 `UNIX && !APPLE` 时设 `WINAPI_XWINDOWS=1`，`[ClientApp::createScreen()](src/lib/barrier/ClientApp.cpp)` / `[ServerApp::createScreen()](src/lib/barrier/ServerApp.cpp)` 只实例化 `XWindowsScreen`。
- Wayland 下**不能**像 X11 的 XTest 那样任意注入输入，需用 **libei (Emulated Input)**；主屏（server）要**捕获**本地键鼠，Wayland 尚无统一“全局抓取”协议，需依赖 compositor 扩展或后续标准（如 keyboard-grab 等）。

因此实现分两阶段：

- **阶段一（本计划主体）**：**客户端（secondary）在 Wayland 上完全可用**——用 libei 注入键鼠、Wayland 剪贴板、wl_output 几何、事件循环；**服务端（primary）在 Wayland** 可先做框架，输入捕获依赖后续协议或文档说明“当前建议在 X11/XWayland 下当 server”。
- **阶段二（后续）**：当 compositor 普遍支持输入捕获/键盘抓取协议后，补全 primary 在 Wayland 上的本地输入捕获。

```mermaid
flowchart LR
  subgraph LinuxBuild [Linux 构建]
    X11[WINAPI_XWINDOWS]
    Wayland[WINAPI_WAYLAND]
  end
  subgraph Runtime [运行时选择]
    CheckEnv{WAYLAND_DISPLAY 或 --wayland?}
    XScreen[XWindowsScreen]
    WScreen[WaylandScreen]
  end
  CheckEnv -->|是| WScreen
  CheckEnv -->|否| XScreen
  LinuxBuild --> Runtime
```



---

## 1. 构建系统

**1.1 根 CMakeLists.txt（UNIX 分支）**

- 在 `else()`（即非 APPLE 的 UNIX，约 283–285 行）中，在现有 `add_definitions(-DWINAPI_XWINDOWS=1)` 之后增加：
  - `option(BARRIER_USE_WAYLAND "Build Wayland backend on Linux" ON)`
  - 若 `BARRIER_USE_WAYLAND` 为 ON：用 `pkg_check_modules` 查找 `wayland-client`、`wayland-cursor`、`libei`（及可选 `wayland-protocols`、`xkbcommon` 若尚未通过 X11 引入）。
  - 若全部找到：`add_definitions(-DWINAPI_WAYLAND=1)`，并 `set(WAYLAND_FOUND 1)` 供 platform 使用；若未找到则关闭 Wayland 并可选 `message(STATUS "Wayland backend disabled: missing wayland-client/libei")`。
- **保持** `WINAPI_XWINDOWS=1` 不变，以便同一二进制内同时包含 X11 与 Wayland 后端，运行时再选。

**1.2 [src/lib/platform/CMakeLists.txt](src/lib/platform/CMakeLists.txt)**

- 在 `elseif (UNIX)` 分支中：
  - 保持现有 `file(GLOB ... XWindows*.cpp)`。
  - 若 `BARRIER_USE_WAYLAND` 与 `WAYLAND_FOUND` 为真：再 `list(APPEND sources ...)` 加入 `WaylandScreen.cpp`、`WaylandEventQueueBuffer.cpp`、`WaylandClipboard.cpp`（以及后续的 `WaylandKeyState.cpp` 等）；`include_directories(${WAYLAND_CLIENT_INCLUDE_DIRS})` 等；`target_link_libraries(platform ... wayland-client wayland-cursor ei)`。

---

## 2. 运行时后端选择

- **检测函数**：在 barrier 或 platform 中新增（例如 `src/lib/platform/WaylandDetect.cpp` 或放在 `WaylandScreen.cpp` 内）：  
`bool isWaylandSession()`：当 `WINAPI_WAYLAND` 已定义时，实现为 `getenv("WAYLAND_DISPLAY") != nullptr`（或尝试 `wl_display_connect(nullptr)` 成功即关闭并返回 true）；否则返回 false。
- **参数**：在 [ArgsBase](src/lib/barrier/ArgsBase.h) 中 `#if WINAPI_WAYLAND` 增加 `bool m_forceWayland`（或 `m_wayland`）；在 [ArgParser](src/lib/barrier/ArgParser.cpp) 中解析 `--wayland` 并设置该标志。
- **createScreen()**：在 [ClientApp::createScreen()](src/lib/barrier/ClientApp.cpp) 与 [ServerApp::createScreen()](src/lib/barrier/ServerApp.cpp) 中：
  - `#if WINAPI_WAYLAND` 分支优先：若 `args().m_forceWayland || isWaylandSession()`，则 `return new barrier::Screen(new WaylandScreen(...), m_events)`。
  - `#elif WINAPI_XWINDOWS` 保持：`return new barrier::Screen(new XWindowsScreen(...), m_events)`。
- 这样：未加 `--wayland` 时在 Wayland 会话下自动用 Wayland，在 X11 下用 X11；加 `--wayland` 可强制 Wayland（便于调试或混合环境）。

---

## 3. Wayland 平台实现（阶段一：侧重 secondary）

需实现与 [IPlatformScreen](src/lib/barrier/IPlatformScreen.h) 及现有 [XWindowsScreen](src/lib/platform/XWindowsScreen.h) 行为对齐的接口，并接入 [IEventQueueBuffer](src/lib/base/IEventQueueBuffer.h)。

**3.1 事件循环**

- **WaylandEventQueueBuffer**：实现 `IEventQueueBuffer`。
  - `waitForEvent(double timeout)`：用 `poll()` 监听 `wl_display_get_fd(m_display)` 与一 pipe（用户事件），同 [XWindowsEventQueueBuffer](src/lib/platform/XWindowsEventQueueBuffer.cpp) 的 pipe 用法；超时换算为 ms。
  - 有 Wayland 可读时调用 `wl_display_dispatch()` 或 `wl_display_roundtrip()`（按需），再将“已处理的 Wayland 事件”以某种形式交给事件队列（例如把 `wl_event` 或自定义结构作为 kSystem 事件传入，由 WaylandScreen 的 `handleSystemEvent` 处理）。
  - `getEvent()`：若为 Wayland 触发的系统事件，返回 kSystem 并填充 event；否则 kUser + dataID。
  - `newTimer` / `deleteTimer`：可用与 X11 相同的简单实现（基于 pipe + 定时器列表或复用 base 层已有定时器能力）。
- 在 `WaylandScreen` 构造中：`m_events->adoptBuffer(new WaylandEventQueueBuffer(m_display, m_events))`，并 `adoptHandler(Event::kSystem, ..., handleSystemEvent)`。

**3.2 显示与几何**

- 连接 `wl_display`，通过 `wl_registry` 绑定 `wl_output`（及可选 `zxdg_output_manager_v1` 若使用 wayland-protocols），收集所有 output 的 logical position/size，合并为一块“虚拟桌面”的 shape（或与 Barrier 的“单屏”模型一致：主 output 或首 output 的几何）。
- `getShape()`/`getCursorCenter()`/`getCursorPos()`：从该几何与当前 pointer 位置（若 compositor 通过 libei 或 seat 提供）计算；cursor 位置在 pure Wayland 下可能需从 libei 或后续输入捕获协议获得，初期可用几何中心或 last-known 位置。

**3.3 输入注入（secondary，libei）**

- 在 Wayland 上 Barrier **client** 需要“模拟”键鼠：使用 **libei** 的 sender API 创建 EI context，连接 compositor 的 EI 服务端，获取 pointer 与 keyboard 的 sender 对象，实现：
  - `fakeMouseButton` / `fakeMouseMove` / `fakeMouseRelativeMove` / `fakeMouseWheel`
  - `fakeKeyDown` / `fakeKeyRepeat` / `fakeKeyUp` / `fakeAllKeysUp` / `fakeCtrlAltDel` / `fakeMediaKey`
- 键码映射：使用 xkbcommon（与 X11 的 KeyMap 对齐）将 Barrier 的 KeyID/KeyButton 转为 libei 需要的 key codes。
- **Primary（server）**：阶段一可在 Wayland 上创建 `WaylandScreen(isPrimary=true)`，但 `enable()` 时若为 primary 且 compositor 无输入捕获能力，可记录“input capture not available”并仅实现几何/剪贴板，或直接文档说明“Server 建议在 X11 下运行”；后续阶段二再接入 keyboard-grab 等协议。

**3.4 剪贴板**

- **WaylandClipboard**：实现 [IClipboard](src/lib/barrier/IClipboard.cpp)（或项目内等价接口）。
  - 通过 `wl_data_device_manager` 获取 `wl_data_device`（从 `wl_seat`），实现“当前选择”的读写。
  - Barrier 使用 ClipboardID 与多种格式（文本、HTML 等）：用 `wl_data_source` / `wl_data_offer` 的 MIME 类型与 Barrier 的 clipboard_types 对应；至少实现 text/plain（及可选 text/html）。
  - “剪贴板所有权变化”通过 `wl_data_device` 的 listener（offer、selection 等）通知，并调用 Barrier 的 `checkClipboards()`/发送相应 Event。

**3.5 KeyState（primary 与 secondary 共用接口）**

- **WaylandKeyState**（或内联到 WaylandScreen）：实现 [IKeyState](src/lib/barrier/IKeyState.cpp) 的查询与注入侧。
  - **Secondary**：注入已由 libei 完成；`updateKeyMap`/`updateKeyState` 可用 xkbcommon 加载 keymap；`isKeyDown`/`pollActiveModifiers`/`pollPressedKeys` 在无全局抓取时可由 WaylandScreen 维护一个“当前按下”的集合（仅对通过本屏注入的键有效，或先返回空/默认）。
  - **Primary**：需要接收本地键鼠事件。阶段一若无输入捕获协议，可留空实现或返回默认值；阶段二用 compositor 的 keyboard/pointer grab 协议填充。

**3.6 屏保 / 其他**

- `openScreensaver`/`closeScreensaver`/`screensaver()`：Wayland 无统一 API，可先 stub（无操作或仅记录日志）。
- `reconfigure`/`registerHotKey`/`unregisterHotKey`/`getJumpZoneSize`/`isAnyMouseButtonDown`：按接口实现或做最小实现（如 hotkey 依赖 primary 输入捕获，阶段一可暂不实现）。

**3.7 文件清单**


| 文件                                                                | 职责                                                                                                                                                |
| ----------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| `src/lib/platform/WaylandScreen.h` / `.cpp`                       | IPlatformScreen 实现；持有 wl_display、output、seat、WaylandClipboard、WaylandKeyState、libei 上下文；handleSystemEvent；调用 adoptBuffer(WaylandEventQueueBuffer) |
| `src/lib/platform/WaylandEventQueueBuffer.h` / `.cpp`             | IEventQueueBuffer；wl_display fd + pipe；dispatch → kSystem                                                                                         |
| `src/lib/platform/WaylandClipboard.h` / `.cpp`                    | IClipboard；wl_data_device_manager / wl_data_source / wl_data_offer；MIME ↔ Barrier 格式                                                              |
| `src/lib/platform/WaylandKeyState.h` / `.cpp`（或合并进 WaylandScreen） | IKeyState；xkbcommon keymap；libei 注入封装；primary 状态暂 stub/最小                                                                                         |


---

## 4. 依赖与编译条件

- **依赖**：wayland-client、wayland-cursor、libei；可选 wayland-protocols（xdg_output 等）、xkbcommon（若 X11 未统一使用则可在此引入）。
- **编译条件**：所有 Wayland 新代码用 `#if WINAPI_WAYLAND` 包裹；引用 `WaylandScreen`/`isWaylandSession` 的 [ClientApp](src/lib/barrier/ClientApp.cpp)/[ServerApp](src/lib/barrier/ServerApp.cpp) 处用 `#if WINAPI_WAYLAND` 分支，避免非 Linux 或未开启 Wayland 时编译错误。

---

## 5. GUI 与文档

- **GUI**：[src/gui/src/main.cpp](src/gui/src/main.cpp) 中，当 `QGuiApplication::platformName() == "wayland"` 时：若已定义 `WINAPI_WAYLAND`，则去掉“Barrier 不支持 Wayland”的警告（或改为“Wayland 已支持”的提示）；若未定义则保留当前“不支持”提示。
- **文档**：更新 [doc/wayland-support.md](doc/wayland-support.md)：写明“阶段一：客户端在 Wayland 完全支持；服务端在 Wayland 的输入捕获为阶段二”；并更新 [README.md](README.md) FAQ 中 Wayland 一条为“支持 Wayland（客户端完整支持；服务端建议 X11）”。

---

## 6. 测试与兼容性

- 单元/集成：若有条件，为 Wayland 路径增加构建与最小运行测试（例如仅连接 display 与创建 WaylandScreen 即退出）。
- 兼容性：保持与现有 X11 行为一致（协议层不变）；同一二进制在 X11 下行为与当前一致，在 Wayland 下自动或 `--wayland` 使用新后端。

---

## 实现顺序建议

1. CMake：选项、pkg-config、WINAPI_WAYLAND、platform 源与链接。
2. WaylandDetect + ArgsBase/ArgParser + createScreen() 分支。
3. WaylandEventQueueBuffer + wl_display 连接与事件循环。
4. WaylandScreen 骨架（构造、enable/disable、getShape、getEventTarget、handleSystemEvent stub）。
5. libei 集成：fakeMouse* / fakeKey*（secondary）。
6. WaylandClipboard。
7. WaylandKeyState + xkbcommon。
8. 屏保/热键等 stub 或最小实现。
9. GUI 与文档更新。

按此顺序可先得到“Wayland 客户端可用”的完整闭环，再在阶段二补全 primary 输入捕获。