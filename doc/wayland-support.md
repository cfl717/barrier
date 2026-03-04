# Wayland 支持说明 / Wayland Support

## 当前状态 (Current status)

**Barrier 支持 Wayland 后端**（当使用 `-DBARRIER_USE_WAYLAND=ON` 且系统已安装 wayland-client 与 libei 时）。

- **阶段一（已实现）**：在 Wayland 会话下，Barrier 客户端（client）与服务端（server）均可使用 Wayland 后端；键鼠注入通过 **libei (Emulated Input)** 实现，剪贴板与事件循环已接入。
- **自动选择**：若环境变量 `WAYLAND_DISPLAY` 已设置，Barrier 会自动使用 Wayland 后端；也可使用 `--wayland` 强制使用 Wayland。
- **服务端（主屏）**：在 Wayland 上作为 server 时，本地键鼠捕获仍依赖 compositor 的输入捕获协议支持；若不可用，建议在 X11 会话下运行 server，或参见下方“目标”中的阶段二。
- 若无 Wayland 支持或未安装 libei，请使用 X11 会话或在 XWayland 下运行 barrierc/barriers。

## 目标：原生 Wayland 支持

要实现 Linux 下原生的 Wayland 模式界面与键鼠共享，需要新增一套与现有 `XWindowsScreen` 平行的 Wayland 平台实现。

### 1. 输入注入 (Input injection)

Wayland 下无法像 X11 的 XTest 那样由任意应用直接注入输入，需使用标准化的“模拟输入”机制：

- **推荐：libei (Emulated Input)**  
  - 协议与库：<https://libinput.pages.freedesktop.org/libei/>  
  - 提供虚拟指针、键盘、滚轮等事件，由 compositor 集成 libeis 后统一处理。  
  - 主流 Wayland  compositor 正在或已支持（如 GNOME、KDE、wlroots 等）。
- 依赖：`libei`、`libei-devel`（或发行版等价包），compositor 需支持 EI 服务端。

### 2. 需要实现的组件

| 组件 | 说明 |
|------|------|
| **WaylandScreen** | 实现 `IPlatformScreen`，类似 `XWindowsScreen`，但基于 Wayland + libei |
| **显示与几何** | 通过 `wl_output` / `wlr_output_layout` 等获取屏幕位置与尺寸（Wayland 无全局坐标，需按 compositor 约定获取） |
| **剪贴板** | 使用 `wl_data_device_manager`、`wl_data_source`、`wl_data_offer` 等标准 Wayland 剪贴板协议 |
| **事件循环** | 将 Wayland 的 `wl_display` 与现有 `IEventQueue` 集成（或使用 `wl_display_dispatch` 等与现有事件循环融合） |
| **构建与运行时** | CMake 中增加 Wayland + libei 的检测与可选编译；运行时根据 `WAYLAND_DISPLAY` 或环境选择 Wayland 后端 |

### 3. 与现有代码的集成

- **创建 Screen 的入口**（`ClientApp::createScreen()`、`ServerApp::createScreen()`）：  
  在 Linux 上增加分支：若检测到 Wayland 会话则创建 `WaylandScreen`，否则继续使用 `XWindowsScreen`。
- **编译条件**：例如 `WINAPI_WAYLAND` 与现有 `WINAPI_XWINDOWS`、`WINAPI_MSWINDOWS`、`WINAPI_CARBON` 并列，仅在 Linux/BSD 且启用 Wayland 时使用。
- **命令行参数**：可保留 `--display` 用于 X11；Wayland 下可考虑 `--wayland` 或自动检测。

### 4. GUI 在 Wayland 下的注意事项

- Qt 在 Wayland 上使用 QPA plugin `wayland`；系统托盘依赖 StatusNotifierItem / XDG 等，部分 compositor 支持有限。
- 若托盘不可用，当前逻辑会禁用“自动隐藏”并提示；GUI 仍可正常使用。

### 5. 参考

- libei API：<https://libinput.pages.freedesktop.org/libei/api/>  
- Wayland 协议：<https://wayland.freedesktop.org/docs/html/>  
- 项目内相关讨论：GitHub issues [#109](https://github.com/debauchee/barrier/issues/109)、[#1251](https://github.com/debauchee/barrier/issues/1251)

---

*本文档描述 Wayland 支持的规划与实现要点，随实现进展可更新。*
