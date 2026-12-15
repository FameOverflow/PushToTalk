# PushToTalk

一个轻量的 Windows 按键发言（Push-to-Talk）工具。按下并按住绑定按键时取消麦克风静音，松开后恢复静音，让你在开黑、语音时不用手动点静音，也能避免把室友的声音录进去。

它直接通过 Windows Core Audio 切换**系统默认录音设备**的静音状态，而不是向某个软件模拟快捷键，因此可以配合 **QQ 语音** 这类无法自定义按键映射、也没有开放接口的软件使用。程序使用全局低级钩子（Low-Level Hook）监听按键，不受窗口焦点、全屏游戏和中文输入法状态影响。

## 为什么做这个项目

- 和朋友联机语音时，希望只在说话时开麦，避免把室友的声音录进语音。
- 习惯用鼠标侧键作为发言键，但 QQ 语音不支持改键。
- 当时的开源方案存在全屏 / 中文输入法下识别失灵、无法绑定鼠标侧键等问题，所以自己写了这个小工具。

## 功能

- **按住发言**：首次运行默认绑定鼠标侧键 `XBUTTON1`（鼠标“后退”侧键），之后使用上次保存的绑定。按下取消静音，松开恢复静音。
- **全局生效**：低级鼠标 / 键盘钩子，主窗口被遮挡、游戏全屏或输入法处于中文状态时都能识别按键。
- **改绑按键**：点击「改绑」后直接按下目标键，再点击「确认」生效。改绑期间不响应发言键，捕获到的键盘和鼠标按键也不会传给其他程序。
- **记住设置**：确认改绑后自动保存绑定，切换发言模式后也会保存，下次启动自动恢复。
- **鼠标按键**：可分别绑定 `XBUTTON1`、`XBUTTON2` 和鼠标中键（显示为 `MBUTTON`），互不误触发。
- **键盘组合键**：支持普通按键、功能键（F1–F24）、方向键、小键盘、编辑键等，并支持 `Ctrl` / `Alt` / `Shift` / `Win` 修饰键组合（修饰键必须完全匹配）；也支持单独绑定一个修饰键（如 `Left Ctrl`）。
- **切换模式**：点击按钮在“按住发言”和“按一下切换静音”之间切换，按钮文字显示当前模式。
- **紧凑的置顶监控条**：点击「监控」显示 / 隐藏一个小型悬浮条，实时显示默认麦克风的静音状态、图标和分段电平；可拖动，右上角 × 也可关闭，不再需要 DeskPins 之类的置顶工具。
- **最小化到托盘**：最小化主窗口时隐藏到系统托盘，单击托盘图标可恢复显示；关闭主窗口则退出程序。
- **启动自动静音并在退出时恢复**：程序启动时先记住默认麦克风当时的静音状态，然后自动静音；正常退出时恢复成打开程序前的状态。
- **现代化界面**：主窗口采用浅色扁平风格、微软雅黑 UI 字体、圆角卡片和系统主题按钮。

## 工作原理

```
按键事件 ──► WH_MOUSE_LL / WH_KEYBOARD_LL 全局钩子
                 │
                 ▼
           SetMicrophoneMute(true / false)
                 │
                 ▼
   Core Audio: IAudioEndpointVolume::SetMute()
                 │
                 ▼
        系统默认录音设备（所有语音软件共享）
```

- 钩子通过 `SetWindowsHookEx(WH_MOUSE_LL / WH_KEYBOARD_LL, ...)` 安装，所以即使游戏全屏、QQ 在后台，只要程序在运行，按键都能被捕获。
- 静音控制使用 `IMMDeviceEnumerator::GetDefaultAudioEndpoint(eCapture, eConsole)` 获取默认麦克风，再调用 `IAudioEndpointVolume::SetMute`。这是系统级静音，QQ、游戏内语音、YY 等使用同一默认录音设备的软件都会生效。程序复用已创建的 Core Audio 对象，并通过 `IMMNotificationClient` 跟踪默认录音设备的变化，避免每次按键都重新初始化 COM。
- 鼠标按键通过 `WM_XBUTTONDOWN` / `WM_XBUTTONUP` 区分按下和松开，侧键编号取自低级鼠标钩子 `MSLLHOOKSTRUCT::mouseData` 的高字（`HIWORD(mouseData)` 为 1 或 2）。注意 `WH_MOUSE_LL` 的 `lParam` 是 `MSLLHOOKSTRUCT` 而不是 `WH_MOUSE` 的 `MOUSEHOOKSTRUCTEX`，回调里的 `wParam` 也只是 `WM_XBUTTONDOWN` 消息号，不能直接用 `GET_XBUTTON_WPARAM(wParam)` 取侧键。
- 鼠标中键通过 `WM_MBUTTONDOWN` / `WM_MBUTTONUP` 判断。键盘按键通过低级钩子的 `vkCode`（虚拟键码）判断主键，程序自己记录 `Ctrl` / `Alt` / `Shift` / `Win`（含左右键）的按下状态来判断组合键、过滤按住不放产生的自动重复，不依赖输入法当前是否处于中文状态。
- 监控条通过 `IAudioMeterInformation::GetPeakValue` 读取默认录音设备的实时峰值，每 50ms 刷新一次；静音 / 非静音图标来自资源中的 `micOff.ico` / `micOn.ico`。监控条是无边框、始终置顶的悬浮窗，可以拖动，右上角 × 可以关闭。
- 钩子不会拦截按键（回调中调用 `CallNextHookEx`），鼠标侧键原本的“后退”等功能仍然会被触发。

## 环境与构建

- 操作系统：Windows 10 / 11
- 编译环境：Visual Studio 2022（工具集 v143），Windows 10 SDK（项目中的 `WindowsTargetPlatformVersion` 为 `10.0`）
- 语言 / 框架：C++，Win32 API + Core Audio（`MMDeviceAPI`、`EndpointVolume`）

使用 Visual Studio 打开 [PushToTalk.sln](PushToTalk.sln)，选择 `Release` 与 `x64`（或 `x86`）后生成即可。项目没有额外第三方依赖，首次编译前无需安装包管理器。

也可以在开发者命令行中使用 MSBuild 构建：

```powershell
msbuild PushToTalk.sln /p:Configuration=Release /p:Platform=x64
```

> 仓库根目录下的 `PTT1.exe`、`PushToTalk.exe`、`Test.exe` 是开发过程中的本地可执行文件，未被 Git 跟踪，不保证与当前源码一致，请以自行构建的结果为准。

### 为什么有时会弹出“发布者未知 / 打开文件 - 安全警告”

如果工程目录被某些代理或沙箱工具（例如 DeepSeek Harness 的 Windows 工作区）标记为**低完整性级别（Low Mandatory Level）**，在其中生成的 `.exe` 会继承这个标签，Windows 会把它当作来自 Internet 的文件，首次运行时弹出“打开文件 - 安全警告”或“发布者未知”的确认窗口。旧的可执行文件放在普通桌面目录（非低完整性）时不会出现这个窗口，即使两者没有数字签名且清单都使用 `asInvoker`。

工程已在构建后自动尝试把生成的 exe 授予当前用户完全控制并设为 Medium 完整性级别（`SetExecutableIntegrityMedium` 目标，测试脚本也会处理测试 exe）。如果通过某个会重新标记工作区的沙箱构建后又出现提示，可在普通 PowerShell 中对该 exe 执行：

```powershell
icacls "D:\Code\C++\PushToTalk\Release\PushToTalk.exe" /grant "$($env:USERDOMAIN)\$($env:USERNAME):(F)"
icacls "D:\Code\C++\PushToTalk\Release\PushToTalk.exe" /setintegritylevel Medium
```

这不是代码签名问题；任何未签名程序若从 Internet 下载仍可能触发 SmartScreen 的同类提示，需要数字签名或用户手动信任。

## 使用说明

1. 运行编译出的 `PushToTalk.exe`，主窗口中有「改绑」「模式: 按住 / 切换」「监控」三个按钮。
2. 首次运行时默认绑定的发言键是鼠标侧键 `XBUTTON1`，之后会读取上次保存的绑定和模式。按住该侧键时取消静音，松开时恢复静音。
3. 如需改键：点击「改绑」，此时编辑框和「确认」按钮出现，编辑框显示当前绑定；直接按下目标键（鼠标可绑定 `XBUTTON1` / `XBUTTON2` / 中键，键盘可以同时按住 `Ctrl` / `Alt` / `Shift` / `Win` 再按主键，例如 `Ctrl+Shift+F1`，也可以单独按下并松开一个修饰键），然后点击「确认」。确认后绑定会自动保存。
4. 点击「监控」可开关置顶监控条；监控条可以用鼠标拖动，点击右上角 × 也可以关闭。点击「模式: 按住」/「模式: 切换」按钮切换发言模式，模式会保存。
5. 单击托盘图标可恢复主窗口；关闭主窗口即退出程序。

### 需要注意的行为

- 程序启动时会读取并记住当前默认麦克风的静音状态，然后自动把它设为静音；关闭主窗口正常退出时恢复成启动前的状态。运行期间如果在系统或 QQ 中手动改过静音，退出时仍会按启动前记录的状态恢复。
- 切换模式下每次触发都会先读取麦克风当前的实际静音状态再取反，所以在系统或 QQ 中手动改过静音后也能正确切换；按住模式仍会按按键逻辑设置静音。
- 如果程序在运行中被异常结束（例如任务管理器结束进程），退出恢复逻辑不会执行，麦克风可能停留在静音或非静音状态，需要手动在系统音量中检查。

## 配置文件与数据

发言键绑定会保存到：

```
%APPDATA%\PushToTalk\config.ini
```

通常是 `C:\Users\<用户名>\AppData\Roaming\PushToTalk\config.ini`。修改绑定或模式后写入，程序启动时自动读取。配置内容示例：

```ini
[Binding]
Device=mouse
MouseButton=xbutton1
VirtualKey=0x00
Modifiers=0x00
[Settings]
ToggleMode=0
```

鼠标中键的 `MouseButton` 写为 `middle`。键盘绑定会把 `Device` 写成 `keyboard`，并通过 `VirtualKey`（虚拟键码）和 `Modifiers`（`Ctrl=0x2`、`Alt=0x1`、`Shift=0x4`、`Win=0x8` 的组合）保存；单独绑定修饰键时 `Modifiers` 为 0。`ToggleMode=0` 表示按住发言，`1` 表示按一下切换静音。文件不存在或内容无效时会退回默认绑定与按住模式；删除该文件即可恢复默认设置。

发言键绑定和发言模式会被保存；窗口位置、监控窗口位置等设置不会持久化。

## 项目结构

| 文件 | 说明 |
| --- | --- |
| `PushToTalk.cpp` | 全部业务逻辑：钩子回调、麦克风静音控制、启动自动静音与退出恢复、现代主窗口与置顶监控条、托盘消息处理 |
| `KeyBinding.h` / `KeyBinding.cpp` | 绑定数据模型、鼠标侧键解析、修饰键状态与匹配、按键显示名称 |
| `BindingStorage.h` / `BindingStorage.cpp` | 绑定与模式的 INI 持久化：默认路径、读取与校验、保存 |
| `AudioManager.h` / `AudioManager.cpp` | Core Audio 对象缓存、默认录音设备跟踪、静音与电平读取 |
| `PushToTalk.h` | 引入 `resource.h` |
| `framework.h` / `targetver.h` | 预编译头与目标 Windows 版本 |
| `PushToTalk.rc` / `resource.h` | 资源脚本与资源 ID：图标、位图、字符串表、关于对话框 |
| `PushToTalk.sln` / `PushToTalk.vcxproj` | Visual Studio 解决方案与项目文件 |
| `mic.ico` | 程序 / 托盘 / 窗口图标 |
| `micOn.ico` / `micOff.ico` | 监控条使用的麦克风状态图标（由同目录的 `micOn.bmp` / `micOff.bmp` 转换而来） |
| `tests/` | 单元测试、低级钩子探测与应用端到端测试（见“测试”节） |
| `LICENSE.txt` | Apache License 2.0 |

## 已知问题与待完善

- **鼠标滚轮和额外按键不支持绑定**：目前支持 `XBUTTON1`、`XBUTTON2` 和鼠标中键；滚轮没有按下 / 松开状态，左右键会干扰正常点击，其他额外侧键通常由鼠标驱动映射为键盘按键或不在标准低级钩子的范围内。
- **纯修饰键组合不能直接绑定**：可以单独绑定一个修饰键（如 `Left Ctrl`），但 `Ctrl+Shift` 这类不搭配主键的组合仍需要一个非修饰键作为主键。
- **键盘组合要求完全匹配**：绑定 `Ctrl+Shift+F1` 时，只按 `F1` 或额外多按一个 `Alt` 都不会触发，这是为了避免误触发而有意保留的行为。
- **只使用默认录音设备**：不支持在界面中选择其他麦克风；默认录音设备切换后程序会自动跟随新设备。
- **无开机自启、无多键位 / 多配置支持**；绑定和发言模式已持久化，窗口位置等设置不保存。
- **界面与资源**：主窗口已重做为现代风格，但仍是固定像素布局，未做高 DPI 适配；主窗口最小化后通过托盘图标恢复，监控条位置不会保存。

## 测试

仓库自带测试，在项目根目录运行：

```powershell
.\tests\run-tests.cmd        # 编译 Release，并运行单元测试和低级钩子测试
.\tests\run-tests.cmd e2e    # 额外运行应用端到端测试
```

| 测试 | 覆盖内容 |
| --- | --- |
| `KeyBindingTests` | 鼠标侧键 / 中键解析、左右修饰键与组合状态、键盘绑定精确匹配、单个修饰键绑定、显示文本，共 48 项检查 |
| `BindingStorageTests` | 配置目录自动创建、鼠标 / 键盘 / 单修饰键绑定的保存与读取往返、模式和绑定的持久化、缺失文件和各类无效内容的回退，共 34 项检查 |
| `HookProbe` | 安装真实的 `WH_MOUSE_LL` / `WH_KEYBOARD_LL`，注入 `XBUTTON1` / `XBUTTON2` / 中键与 `Ctrl+Shift+F1` 事件，验证系统确实区分这些按键、键盘组合能被正确匹配，共 13 项检查 |
| `AppEndToEndProbe` | 在隔离的临时 `APPDATA` 中三次启动真实的 `PushToTalk.exe`，注入键鼠并读取系统默认麦克风静音状态：验证默认 `XBUTTON1`、`XBUTTON2` 不误触发、改绑到 `XBUTTON2` / 中键 / `Ctrl+Shift+F1` / `Left Ctrl`、绑定和模式重启恢复、监控条置顶与开关、按住与切换两种模式、启动时自动静音以及退出时恢复启动前状态，共 75 项检查 |

合计 170 项检查。

`run-tests.cmd` 通过 `vswhere.exe` 查找 Visual Studio 的 MSVC 工具，需要已安装 Visual Studio 2022 的 C++ 工具链。端到端测试需要可用的默认录音设备；它不会读写用户真实的配置文件（使用临时 `APPDATA` 并在结束后删除），但会在运行期间短暂修改系统默认麦克风的静音状态并在结束时恢复，还会在光标位置创建一个临时的置顶窗口（用于接收注入的输入、避免被 Windows 的 UIPI 拦截），并在必要时短暂抢占前台焦点，请勿在语音通话或专心操作时运行。如果检测到已有 `PushToTalk.exe` 在运行，端到端测试会直接失败并提示先关闭它，避免测试操作到已有实例。`HookProbe` 和 `AppEndToEndProbe` 需要能获得前台窗口，在低完整性沙箱或远程/锁屏会话中可能因 UIPI 或 Windows 前台锁定而无法进行，建议从普通桌面终端运行。

## 许可证

本项目基于 [Apache License 2.0](LICENSE.txt) 开源。
