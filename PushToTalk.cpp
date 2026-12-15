// PushToTalk.cpp : 定义应用程序的入口点。
//

#include "framework.h"
#include "PushToTalk.h"
#include "KeyBinding.h"
#include "BindingStorage.h"
#include "AudioManager.h"
#include "Windows.h"
#include "shellapi.h"
#include "commctrl.h"
#include "dwmapi.h"
#include <stdio.h>
#include <stdarg.h>
#include <winuser.h>
#include <windowsx.h>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using namespace std;
#define MAX_LOADSTRING 100

// 用于输出调试信息
#define IS_USE_OUTPUT_DEBUG_PRINT 1
#if IS_USE_OUTPUT_DEBUG_PRINT
#define OUTPUT_DEBUG_PRINTF(str) OutputDebugPrintf(str)
void OutputDebugPrintf(const char* strOutputString, ...)
{
#define PUT_PUT_DEBUG_BUF_LEN 1024
    char strBuffer[PUT_PUT_DEBUG_BUF_LEN] = { 0 };
    va_list vlArgs;
    va_start(vlArgs, strOutputString);
    _vsnprintf_s(strBuffer, sizeof(strBuffer) - 1, strOutputString, vlArgs);
    // vsprintf(strBuffer,strOutputString,vlArgs);
    va_end(vlArgs);
    OutputDebugStringA(strBuffer); // OutputDebugString    // OutputDebugStringW
}
#else
#define OUTPUT_DEBUG_PRINTF(str)
#endif

NOTIFYICONDATA nid; // 通知区域图标的数据结构
// 全局变量:
HINSTANCE hInst;                                  // 当前实例
WCHAR szTitle[MAX_LOADSTRING];                    // 标题栏文本
WCHAR szWindowClass[MAX_LOADSTRING];              // 主窗口类名
WCHAR monitorWindowClass[MAX_LOADSTRING];         // 监控窗口类名
KeyBinding g_binding = MakeMouseBinding(MouseButton::X1);         // 当前生效的绑定，默认鼠标侧键 XBUTTON1
KeyBinding g_pendingBinding = MakeMouseBinding(MouseButton::X1);  // 改绑过程中暂存、等待确认的绑定
bool g_isCapturing = false;                       // 是否正在改绑（期间不响应发言键）
bool g_holdActive = false;                        // 按住模式下发言键当前是否处于按下状态
bool g_keyDown[kVkCount] = {};                    // 当前按下的键，用于修饰键判断和过滤自动重复
bool g_isMuted = false;                           // 麦克风静音状态
bool g_toggleMode = false;                        // 发言模式：false=按住发言，true=按一下切换静音
bool is_Monitor_Showed = false;                   // 监控窗口是否显示
bool g_initialMuteState = false;                  // 程序启动前的麦克风静音状态
bool g_hasInitialMuteState = false;               // 是否成功读取到启动前状态
std::wstring g_bindingText;                       // 主窗口卡片显示的当前绑定文本
HFONT g_fontTitle = nullptr;                      // 标题字体
HFONT g_fontSubtitle = nullptr;                   // 副标题字体
HFONT g_fontBody = nullptr;                       // 正文字体
HFONT g_fontSmall = nullptr;                      // 小号说明字体
HFONT g_fontBinding = nullptr;                    // 绑定文本字体
HFONT g_fontButton = nullptr;                     // 按钮字体
HWND hWnd;                                        // 主窗口
HWND hwndEdit;                                    // 更改绑定的按键编辑框
HWND hwndChangeButton;                            // 更改绑定的按键按钮
HWND hwndConfirmButton;                           // 确认更改按钮
HWND hwndSwiftButton;                             // 切换按钮
HWND hwndMonitorButton;                           // 监控按钮
HWND MonitorWindow;                               // 监控窗口
HWND micMonitor;                                  // 麦克风监控
HHOOK hHook;                                      // 主钩子，监测发言键
HHOOK hKeyboardCaptureHook;                       // 改绑时捕获键盘按键的钩子
HHOOK hMouseCaptureHook;                          // 改绑时捕获鼠标侧键的钩子
#define ID_BUTTON_CHANGEKEY 130                   // 更改绑定的按键按钮的标识符
#define ID_EDIT_KEY 131                           // 更改绑定的按键编辑框的标识符
#define ID_BUTTON_CONFIRM 133                     // 确认更改按钮的标识符
#define ID_BUTTON_SWIFT 134                       // 切换按钮的标识符
#define ID_BUTTON_MONITOR 135                     // 监控按钮的标识符
#define ID_WINDOW_MONITOR 136                     // 监控窗口的标识符
#define ID_MIC_MONITOR 140                        // 麦克风监控的标识符
int screenWidth = GetSystemMetrics(SM_CXSCREEN);  // 屏幕宽度
int screenHeight = GetSystemMetrics(SM_CYSCREEN); // 屏幕高度
int windowWidth = 440;                            // 窗口的宽度
int windowHeight = 300;                           // 窗口的高度
int windowX = (screenWidth - windowWidth) / 2;    // 窗口的x坐标
int windowY = (screenHeight - windowHeight) / 2;  // 窗口的y坐标

// 此代码模块中包含的函数的前向声明:
ATOM MyRegisterClass(HINSTANCE hInstance);      // 注册主窗口类
ATOM MyRegisterMonitorClass(HINSTANCE h);       // 注册监控窗口类
BOOL InitInstance(HINSTANCE, int);              // 创建主窗口
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);       // 主窗口的消息处理程序
LRESULT CALLBACK MouseProc(int, WPARAM, LPARAM);            // 鼠标钩子处理程序
LRESULT CALLBACK MouseSwiftProc(int, WPARAM, LPARAM);       // 鼠标切换模式钩子处理程序
LRESULT CALLBACK MouseCaptureProc(int, WPARAM, LPARAM);     // 鼠标改绑钩子处理程序

LRESULT CALLBACK KeyboardProc(int, WPARAM, LPARAM);         // 键盘钩子处理程序
LRESULT CALLBACK KeyboardSwiftProc(int, WPARAM, LPARAM);    // 键盘切换模式钩子处理程序
LRESULT CALLBACK KeyboardCaptureProc(int, WPARAM, LPARAM);  // 键盘改绑钩子处理程序

LRESULT CALLBACK MonitorProc(HWND, UINT, WPARAM, LPARAM);       // 监控窗口消息处理程序
void SetMicrophoneMute(bool mute);                 // 设置麦克风静音状态
void ToggleMicrophoneMute();                       // 切换麦克风静音状态
static void UpdateBindingDisplay(const KeyBinding& binding); // 在编辑框中显示绑定
static void UpdateModeButtonText();                // 更新模式按钮文字
static void CreateAppFonts();                      // 创建界面字体
static void DestroyAppFonts();                     // 释放界面字体
static void ApplyFont(HWND control, HFONT font);   // 给控件设置字体
static void UninstallMainHook();                  // 卸载发言键钩子
static void InstallMainHook(bool toggleMode);     // 按当前绑定安装发言键钩子
static void BeginRebind();                        // 进入改绑状态
static void ConfirmRebind();                      // 确认改绑结果


void SetMicrophoneMute(bool mute)
{
    if (AudioManager::Instance().SetMute(mute))
    {
        g_isMuted = mute;
    }
    else
    {
        OutputDebugPrintf("SetMute failed\n");
    }
}

void ToggleMicrophoneMute()
{
    bool muted = false;
    if (AudioManager::Instance().GetMuted(muted))
    {
        g_isMuted = muted;
        SetMicrophoneMute(!muted);
    }
    else
    {
        SetMicrophoneMute(!g_isMuted);
    }
}

static void UpdateModeButtonText()
{
    SetWindowTextW(hwndSwiftButton, g_toggleMode ? L"模式: 切换" : L"模式: 按住");
}

static HFONT CreateUiFont(int pixelHeight, int weight)
{
    return CreateFontW(-pixelHeight, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
}

static void CreateAppFonts()
{
    HDC screen = GetDC(nullptr);
    const int dpi = screen != nullptr ? GetDeviceCaps(screen, LOGPIXELSY) : 96;
    if (screen != nullptr)
    {
        ReleaseDC(nullptr, screen);
    }

    g_fontTitle = CreateUiFont(MulDiv(22, dpi, 72), FW_SEMIBOLD);
    g_fontSubtitle = CreateUiFont(MulDiv(10, dpi, 72), FW_NORMAL);
    g_fontBody = CreateUiFont(MulDiv(10, dpi, 72), FW_NORMAL);
    g_fontSmall = CreateUiFont(MulDiv(9, dpi, 72), FW_NORMAL);
    g_fontBinding = CreateUiFont(MulDiv(17, dpi, 72), FW_SEMIBOLD);
    g_fontButton = CreateUiFont(MulDiv(10, dpi, 72), FW_SEMIBOLD);
}

static void DestroyAppFonts()
{
    HFONT* fonts[] = { &g_fontTitle, &g_fontSubtitle, &g_fontBody, &g_fontSmall, &g_fontBinding, &g_fontButton };
    for (HFONT* font : fonts)
    {
        if (*font != nullptr)
        {
            DeleteObject(*font);
            *font = nullptr;
        }
    }
}

static void ApplyFont(HWND control, HFONT font)
{
    if (control != nullptr && font != nullptr)
    {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

static void SetRoundedWindowCorners(HWND window)
{
    const DWM_WINDOW_CORNER_PREFERENCE preference = DWMWCP_ROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference));
}

static void UpdateBindingDisplay(const KeyBinding& binding)
{
    const std::wstring text = DescribeBinding(binding);
    g_bindingText = text;
    SetWindowTextW(hwndEdit, text.c_str());
    if (hWnd != nullptr)
    {
        InvalidateRect(hWnd, nullptr, FALSE);
    }
}

static void UninstallMainHook()
{
    if (hHook != NULL)
    {
        UnhookWindowsHookEx(hHook);
        hHook = NULL;
    }
}

static void InstallMainHook(bool toggleMode)
{
    UninstallMainHook();
    if (g_binding.device == BindingDevice::Mouse)
    {
        hHook = SetWindowsHookExW(WH_MOUSE_LL, toggleMode ? MouseSwiftProc : MouseProc, hInst, 0);
    }
    else
    {
        hHook = SetWindowsHookExW(WH_KEYBOARD_LL, toggleMode ? KeyboardSwiftProc : KeyboardProc, hInst, 0);
    }
    if (hHook == NULL)
    {
        OutputDebugPrintf("SetWindowsHookEx failed: %lu\n", GetLastError());
    }
}

// 用系统当前的按键状态刷新修饰键记录。
// 当主钩子是鼠标钩子时键盘钩子并未安装，按键状态不会被持续跟踪，
// 进入改绑前需要重新查询一次，避免已经按住的 Ctrl / Alt / Shift / Win 丢失。
static void RefreshModifierState()
{
    g_keyDown[VK_CONTROL] = false;
    g_keyDown[VK_MENU] = false;
    g_keyDown[VK_SHIFT] = false;

    const UINT modifierKeys[] = {
        VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU,
        VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN,
    };
    for (UINT vk : modifierKeys)
    {
        g_keyDown[vk] = (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0;
    }
}

static void BeginRebind()
{
    if (g_isCapturing)
    {
        return;
    }

    // 进入改绑时结束正在进行的按住发言，避免麦克风停留在非静音状态
    if (g_holdActive)
    {
        SetMicrophoneMute(true);
        g_holdActive = false;
    }

    g_pendingBinding = g_binding;
    g_isCapturing = true;
    UpdateBindingDisplay(g_pendingBinding);
    ShowWindow(hwndEdit, SW_SHOW);
    ShowWindow(hwndConfirmButton, SW_SHOW);

    UninstallMainHook();
    RefreshModifierState();
    hKeyboardCaptureHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardCaptureProc, hInst, 0);
    hMouseCaptureHook = SetWindowsHookExW(WH_MOUSE_LL, MouseCaptureProc, hInst, 0);
    if (hKeyboardCaptureHook == NULL || hMouseCaptureHook == NULL)
    {
        if (hKeyboardCaptureHook != NULL)
        {
            UnhookWindowsHookEx(hKeyboardCaptureHook);
            hKeyboardCaptureHook = NULL;
        }
        if (hMouseCaptureHook != NULL)
        {
            UnhookWindowsHookEx(hMouseCaptureHook);
            hMouseCaptureHook = NULL;
        }
        g_isCapturing = false;
        ShowWindow(hwndEdit, SW_HIDE);
        ShowWindow(hwndConfirmButton, SW_HIDE);
        UpdateBindingDisplay(g_binding);
        InstallMainHook(g_toggleMode);
        MessageBoxW(hWnd, L"无法安装按键捕获钩子，改绑失败。", L"PushToTalk", MB_OK | MB_ICONERROR);
    }
}

static void ConfirmRebind()
{
    if (!g_isCapturing)
    {
        return;
    }

    if (hKeyboardCaptureHook != NULL)
    {
        UnhookWindowsHookEx(hKeyboardCaptureHook);
        hKeyboardCaptureHook = NULL;
    }
    if (hMouseCaptureHook != NULL)
    {
        UnhookWindowsHookEx(hMouseCaptureHook);
        hMouseCaptureHook = NULL;
    }

    g_isCapturing = false;
    g_binding = g_pendingBinding;
    g_holdActive = false;

    ShowWindow(hwndEdit, SW_HIDE);
    ShowWindow(hwndConfirmButton, SW_HIDE);

    InstallMainHook(g_toggleMode);

    UpdateBindingDisplay(g_binding);

    const bool saved = SaveBinding(GetBindingConfigPath(), g_binding);
    if (!saved)
    {
        MessageBoxW(hWnd,
            L"绑定已生效，但保存设置失败，下次启动时会恢复为默认按键。",
            L"PushToTalk", MB_OK | MB_ICONWARNING);
    }
}

LRESULT CALLBACK MouseProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION && g_binding.device == BindingDevice::Mouse)
    {
        const MSLLHOOKSTRUCT* mouse = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (MouseButtonFromMessage(wParam, mouse->mouseData) == g_binding.mouseButton)
        {
            if (IsMouseButtonDownMessage(wParam))
            {
                if (!g_holdActive)
                {
                    SetMicrophoneMute(false);
                    g_holdActive = true;
                }
            }
            else if (IsMouseButtonUpMessage(wParam))
            {
                if (g_holdActive)
                {
                    SetMicrophoneMute(true);
                    g_holdActive = false;
                }
            }
        }
    }
    return CallNextHookEx(hHook, nCode, wParam, lParam);
} // 初始模式按住按键发言
LRESULT CALLBACK MouseSwiftProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION && g_binding.device == BindingDevice::Mouse
        && IsMouseButtonDownMessage(wParam))
    {
        const MSLLHOOKSTRUCT* mouse = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (MouseButtonFromMessage(wParam, mouse->mouseData) == g_binding.mouseButton)
        {
            ToggleMicrophoneMute();
        }
    }
    return CallNextHookEx(hHook, nCode, wParam, lParam);
} // 切换模式为按下按键切换是否静音
LRESULT CALLBACK MouseCaptureProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION && g_isCapturing)
    {
        const MSLLHOOKSTRUCT* mouse = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        const MouseButton button = MouseButtonFromMessage(wParam, mouse->mouseData);
        if (button != MouseButton::None
            && (IsMouseButtonDownMessage(wParam) || IsMouseButtonUpMessage(wParam)))
        {
            if (IsMouseButtonDownMessage(wParam))
            {
                g_pendingBinding = MakeMouseBinding(button);
                UpdateBindingDisplay(g_pendingBinding);
            }
            // 改绑期间吞掉被捕获的鼠标按键，避免触发浏览器后退、中键粘贴等原有功能
            return 1;
        }
    }
    return CallNextHookEx(hMouseCaptureHook, nCode, wParam, lParam);
} // 改绑：捕获鼠标侧键与中键

static bool IsKeyDownMessage(WPARAM wParam)
{
    return wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
}

static bool IsKeyUpMessage(WPARAM wParam)
{
    return wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
}

LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* keyboard = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        const UINT vk = keyboard->vkCode;
        const bool isDown = IsKeyDownMessage(wParam);
        const bool isUp = IsKeyUpMessage(wParam);

        bool wasDown = false;
        if (vk < kVkCount)
        {
            wasDown = g_keyDown[vk];
            if (isDown)
            {
                g_keyDown[vk] = true;
            }
            else if (isUp)
            {
                g_keyDown[vk] = false;
            }
        }

        if (g_binding.device == BindingDevice::Keyboard)
        {
            // 只有主键从松开变为按下且修饰键完全匹配时才触发言；
            // wasDown 过滤按住不放时的自动重复
            if (isDown && !wasDown
                && KeyboardBindingMatches(g_binding, vk, ModifiersFromKeyState(g_keyDown)))
            {
                if (!g_holdActive)
                {
                    SetMicrophoneMute(false);
                    g_holdActive = true;
                }
            }
            else if (isUp && vk == g_binding.vk && g_holdActive)
            {
                // 松开主键就恢复静音，即使修饰键已经先松开
                SetMicrophoneMute(true);
                g_holdActive = false;
            }
        }
    }
    return CallNextHookEx(hHook, nCode, wParam, lParam);
} // 按住键盘按键发言
LRESULT CALLBACK KeyboardSwiftProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* keyboard = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        const UINT vk = keyboard->vkCode;
        const bool isDown = IsKeyDownMessage(wParam);
        const bool isUp = IsKeyUpMessage(wParam);

        bool wasDown = false;
        if (vk < kVkCount)
        {
            wasDown = g_keyDown[vk];
            if (isDown)
            {
                g_keyDown[vk] = true;
            }
            else if (isUp)
            {
                g_keyDown[vk] = false;
            }
        }

        if (g_binding.device == BindingDevice::Keyboard && isDown && !wasDown
            && KeyboardBindingMatches(g_binding, vk, ModifiersFromKeyState(g_keyDown)))
        {
            ToggleMicrophoneMute();
        }
    }
    return CallNextHookEx(hHook, nCode, wParam, lParam);
} // 切换模式为按下按键切换是否静音
LRESULT CALLBACK KeyboardCaptureProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* keyboard = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        const UINT vk = keyboard->vkCode;
        const bool isDown = IsKeyDownMessage(wParam);
        const bool isUp = IsKeyUpMessage(wParam);

        bool wasDown = false;
        if (vk < kVkCount)
        {
            wasDown = g_keyDown[vk];
            if (isDown)
            {
                g_keyDown[vk] = true;
            }
            else if (isUp)
            {
                g_keyDown[vk] = false;
            }
        }

        if (g_isCapturing && isDown && !wasDown)
        {
            if (!IsModifierKey(vk))
            {
                // 普通主键：与当前按住的修饰键一起组成绑定
                g_pendingBinding = MakeKeyboardBinding(vk, ModifiersFromKeyState(g_keyDown));
                UpdateBindingDisplay(g_pendingBinding);
            }
            else if (ModifiersFromKeyState(g_keyDown) == ModifierFlagFromVk(vk))
            {
                // 单独的修饰键：仅在没有其他修饰键时作为发言键，例如 Left Ctrl
                g_pendingBinding = MakeKeyboardBinding(vk, 0);
                UpdateBindingDisplay(g_pendingBinding);
            }
        }

        // 改绑期间吞掉键盘事件，避免触发其他程序的快捷键
        if (g_isCapturing && (isDown || isUp))
        {
            return 1;
        }
    }
    return CallNextHookEx(hKeyboardCaptureHook, nCode, wParam, lParam);
} // 改绑：捕获键盘主键、修饰键组合与单个修饰键
//
//  函数: MyRegisterClass()
//
//  目标: 注册窗口类。
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1));
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = nullptr;
    wcex.lpszMenuName = nullptr;
    wcex.lpszClassName = szWindowClass;
    wcex.hIconSm = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_ICON1));

    return RegisterClassExW(&wcex);
}

ATOM MyRegisterMonitorClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = MonitorProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON1));
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = nullptr;
    wcex.lpszMenuName = nullptr;
    wcex.lpszClassName = monitorWindowClass;
    wcex.hIconSm = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_ICON1));

    return RegisterClassExW(&wcex);
}
//
//   函数: InitInstance(HINSTANCE, int)
//
//   目标: 保存实例句柄并创建主窗口
//
//   注释:
//
//        在此函数中，我们在全局变量中保存实例句柄并
//        创建和显示主程序窗口。
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
    hInst = hInstance; // 将实例句柄存储在全局变量中

    hWnd = CreateWindowW(szWindowClass, szTitle,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        windowX, windowY, windowWidth, windowHeight, nullptr, nullptr, hInstance, nullptr);
    if (!hWnd)
    {
        return FALSE;
    }

    // 在窗口创建时创建改绑按钮
    hwndChangeButton = CreateWindow(
        L"BUTTON",                                             // 预定义的按钮类名
        L"改绑",                                               // 按钮的文本
        WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON, // 按钮的样式
        24, 166, 112, 38,
        hWnd,                                                  // 父窗口的句柄
        (HMENU)ID_BUTTON_CHANGEKEY,                            // 按钮的标识符
        (HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE),     // 应用程序实例的句柄
        NULL                                                   // 创建参数
    );
    // 在窗口创建时创建隐藏的编辑框和确认按钮
    hwndEdit = CreateWindow(
        L"EDIT",
        L"",
        WS_CHILD | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY,
        24, 216, 246, 34,
        hWnd,
        (HMENU)ID_EDIT_KEY,
        (HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE),
        NULL);

    hwndConfirmButton = CreateWindow(
        L"BUTTON",
        L"确认",
        WS_TABSTOP | WS_CHILD | BS_DEFPUSHBUTTON,
        286, 216, 114, 36,
        hWnd,
        (HMENU)ID_BUTTON_CONFIRM,
        (HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE),
        NULL);
    hwndSwiftButton = CreateWindow(
        L"BUTTON",
        g_toggleMode ? L"模式: 切换" : L"模式: 按住",
        WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
        148, 166, 148, 38,
        hWnd,
        (HMENU)ID_BUTTON_SWIFT,
        (HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE),
        NULL);
    hwndMonitorButton = CreateWindow(
        L"BUTTON",
        L"监控",
        WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
        308, 166, 92, 38,
        hWnd,
        (HMENU)ID_BUTTON_MONITOR,
        (HINSTANCE)GetWindowLongPtr(hWnd, GWLP_HINSTANCE),
        NULL);
    ApplyFont(hwndChangeButton, g_fontButton);
    ApplyFont(hwndConfirmButton, g_fontButton);
    ApplyFont(hwndSwiftButton, g_fontButton);
    ApplyFont(hwndMonitorButton, g_fontButton);
    ApplyFont(hwndEdit, g_fontBody);

    // 紧凑的置顶麦克风监控条（无边框，始终置顶）
    MonitorWindow = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        monitorWindowClass,
        L"麦克风监控",
        WS_POPUP,
        screenWidth - 272, 60, 240, 60,
        nullptr,
        nullptr,
        hInst,
        nullptr);

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);
    return TRUE;
}

//
//  函数: WndProc(HWND, UINT, WPARAM, LPARAM)
//
//  目标: 处理主窗口的消息。
//
//  WM_COMMAND  - 处理应用程序菜单
//  WM_PAINT    - 绘制主窗口
//  WM_DESTROY  - 发送退出消息并返回
//
//
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        SetRoundedWindowCorners(hWnd);
        ZeroMemory(&nid, sizeof(NOTIFYICONDATA));
        nid.cbSize = sizeof(NOTIFYICONDATA);
        nid.hWnd = hWnd;
        nid.uID = 1;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_USER + 1;
        nid.hIcon = LoadIcon(hInst, MAKEINTRESOURCE(IDI_ICON1));
        lstrcpy(nid.szTip, L"PushToTalk");
        Shell_NotifyIcon(NIM_ADD, &nid);
        break;
    case WM_COMMAND:
    {
        int wmId = LOWORD(wParam);
        // 分析菜单选择:
        switch (wmId)
        {
        case ID_BUTTON_CHANGEKEY:
            BeginRebind();
            break;
        case ID_BUTTON_CONFIRM:
            ConfirmRebind();
            break;
        case ID_BUTTON_SWIFT:
            if (!g_isCapturing)
            {
                g_toggleMode = !g_toggleMode;
                UpdateModeButtonText();
                InstallMainHook(g_toggleMode);
                if (!SaveToggleMode(GetBindingConfigPath(), g_toggleMode))
                {
                    OutputDebugPrintf("SaveToggleMode failed\n");
                }
            }
            break;
        case ID_BUTTON_MONITOR:
            if (is_Monitor_Showed == false)
            {
                ShowWindow(MonitorWindow, SW_SHOW);
                is_Monitor_Showed = true;
            }
            else
            {
                ShowWindow(MonitorWindow, SW_HIDE);
                is_Monitor_Showed = false;
            }
            break;
        default:
            return DefWindowProc(hWnd, message, wParam, lParam);
        }
    }
    break;
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
        {
            ShowWindow(hWnd, SW_HIDE);
        }
        break;
    case WM_USER + 1:
        switch (lParam)
        {
        case WM_LBUTTONUP:
            ShowWindow(hWnd, SW_RESTORE);
            SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            break;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT client = {};
        GetClientRect(hWnd, &client);
        HBRUSH background = CreateSolidBrush(RGB(247, 249, 252));
        FillRect(hdc, &client, background);
        DeleteObject(background);

        SetBkMode(hdc, TRANSPARENT);

        HGDIOBJ oldFont = SelectObject(hdc,
            g_fontTitle != nullptr ? g_fontTitle : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(hdc, RGB(15, 23, 42));
        RECT titleRect = { 24, 16, client.right - 24, 52 };
        DrawTextW(hdc, L"PushToTalk", -1, &titleRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SelectObject(hdc,
            g_fontSubtitle != nullptr ? g_fontSubtitle : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(hdc, RGB(100, 116, 139));
        RECT subtitleRect = { 24, 52, client.right - 24, 74 };
        DrawTextW(hdc, L"按住说话 · 松开关闭", -1, &subtitleRect,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        // 当前绑定卡片
        RECT card = { 24, 86, client.right - 24, 148 };
        HPEN borderPen = CreatePen(PS_SOLID, 1, RGB(226, 232, 240));
        HBRUSH cardBrush = CreateSolidBrush(RGB(255, 255, 255));
        HGDIOBJ oldPen = SelectObject(hdc, borderPen);
        HGDIOBJ oldBrush = SelectObject(hdc, cardBrush);
        RoundRect(hdc, card.left, card.top, card.right, card.bottom, 22, 22);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(borderPen);
        DeleteObject(cardBrush);

        SelectObject(hdc,
            g_fontSmall != nullptr ? g_fontSmall : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(hdc, g_isCapturing ? RGB(37, 99, 235) : RGB(100, 116, 139));
        RECT captionRect = { 40, 94, card.right - 16, 114 };
        DrawTextW(hdc,
            g_isCapturing ? L"新的发言键（按下目标键或鼠标按键）" : L"当前发言键",
            -1, &captionRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        SelectObject(hdc,
            g_fontBinding != nullptr ? g_fontBinding : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(hdc, RGB(15, 23, 42));
        RECT bindingRect = { 40, 114, card.right - 16, 142 };
        const wchar_t* bindingText = g_bindingText.empty() ? L"—" : g_bindingText.c_str();
        DrawTextW(hdc, bindingText, -1, &bindingRect,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        SelectObject(hdc, oldFont);
        EndPaint(hWnd, &ps);
    }
    return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        Shell_NotifyIcon(NIM_DELETE, &nid);
        break;
    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}
static const UINT_PTR kMonitorTimerId = 1;

static RECT GetMonitorCloseRect(HWND hWnd)
{
    RECT client = {};
    GetClientRect(hWnd, &client);
    RECT close = { client.right - 30, 6, client.right - 8, 26 };
    return close;
}

static void UpdateMonitorShape(HWND hWnd)
{
    RECT client = {};
    GetClientRect(hWnd, &client);
    if (client.right <= 0 || client.bottom <= 0)
    {
        return;
    }

    HRGN region = CreateRoundRectRgn(0, 0, client.right + 1, client.bottom + 1, 18, 18);
    if (region != nullptr && SetWindowRgn(hWnd, region, TRUE) == 0)
    {
        DeleteObject(region);
    }
}

LRESULT CALLBACK MonitorProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    static HICON iconOn = nullptr;
    static HICON iconOff = nullptr;
    static float displayedPeak = 0.0f;

    switch (message)
    {
    case WM_CREATE:
    {
        const HINSTANCE instance = reinterpret_cast<LPCREATESTRUCT>(lParam)->hInstance;
        iconOn = LoadIconW(instance, MAKEINTRESOURCEW(IDI_MICON));
        iconOff = LoadIconW(instance, MAKEINTRESOURCEW(IDI_MICOFF));
        UpdateMonitorShape(hWnd);
        break;
    }
    case WM_SIZE:
        UpdateMonitorShape(hWnd);
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_SHOWWINDOW:
        if (wParam != FALSE)
        {
            displayedPeak = 0.0f;
            SetTimer(hWnd, kMonitorTimerId, 50, nullptr);
            InvalidateRect(hWnd, nullptr, TRUE);
        }
        else
        {
            KillTimer(hWnd, kMonitorTimerId);
        }
        break;
    case WM_TIMER:
        if (wParam == kMonitorTimerId)
        {
            float peak = 0.0f;
            if (!AudioManager::Instance().GetPeak(peak))
            {
                peak = 0.0f;
            }
            if (peak < 0.0f)
            {
                peak = 0.0f;
            }
            else if (peak > 1.0f)
            {
                peak = 1.0f;
            }
            displayedPeak = peak > displayedPeak * 0.85f ? peak : displayedPeak * 0.85f;
            if (displayedPeak < 0.001f)
            {
                displayedPeak = 0.0f;
            }
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        break;
    case WM_NCHITTEST:
    {
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hWnd, &point);
        const RECT close = GetMonitorCloseRect(hWnd);
        if (PtInRect(&close, point))
        {
            return HTCLIENT;
        }
        return HTCAPTION; // 其余区域按住即可拖动浮动条
    }
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            POINT point = {};
            GetCursorPos(&point);
            ScreenToClient(hWnd, &point);
            const RECT close = GetMonitorCloseRect(hWnd);
            if (PtInRect(&close, point))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_LBUTTONUP:
    {
        POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const RECT close = GetMonitorCloseRect(hWnd);
        if (PtInRect(&close, point))
        {
            ShowWindow(hWnd, SW_HIDE);
            is_Monitor_Showed = false;
        }
        return 0;
    }
    case WM_CLOSE:
        ShowWindow(hWnd, SW_HIDE);
        is_Monitor_Showed = false;
        return 0;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT client = {};
        GetClientRect(hWnd, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        if (width <= 0 || height <= 0)
        {
            EndPaint(hWnd, &ps);
            return 0;
        }

        HDC buffer = CreateCompatibleDC(hdc);
        HBITMAP bufferBitmap = CreateCompatibleBitmap(hdc, width, height);
        HGDIOBJ oldBufferBitmap = SelectObject(buffer, bufferBitmap);
        HBRUSH background = CreateSolidBrush(RGB(28, 32, 38));
        FillRect(buffer, &client, background);
        DeleteObject(background);
        SetBkMode(buffer, TRANSPARENT);

        bool muted = false;
        if (!AudioManager::Instance().GetMuted(muted))
        {
            muted = g_isMuted;
        }

        // 图标底衬，保证深色的静音图标在深色背景上也清晰可见
        HBRUSH iconBack = CreateSolidBrush(RGB(244, 246, 250));
        HGDIOBJ oldIconBrush = SelectObject(buffer, iconBack);
        HGDIOBJ oldIconPen = SelectObject(buffer, GetStockObject(NULL_PEN));
        Ellipse(buffer, 8, 14, 40, 46);
        SelectObject(buffer, oldIconBrush);
        SelectObject(buffer, oldIconPen);
        DeleteObject(iconBack);

        DrawIconEx(buffer, 12, 18, muted ? iconOff : iconOn, 24, 24, 0, nullptr, DI_NORMAL);

        HGDIOBJ oldFont = SelectObject(buffer,
            g_fontButton != nullptr ? g_fontButton : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(buffer, muted ? RGB(156, 163, 175) : RGB(74, 222, 128));
        RECT statusRect = { 44, 6, width - 34, 30 };
        DrawTextW(buffer, muted ? L"已静音" : L"未静音", -1, &statusRect,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(buffer, oldFont);

        // 分段电平条
        const int barCount = 14;
        const int gap = 3;
        const int barLeft = 44;
        const int barRight = width - 14;
        const int barTop = 36;
        const int barBottom = 48;
        const int available = barRight - barLeft;
        const int barWidth = available > 0
            ? (available - gap * (barCount - 1)) / barCount : 0;
        if (barWidth > 0)
        {
            int litBars = 0;
            if (!muted && displayedPeak > 0.0f)
            {
                litBars = static_cast<int>(displayedPeak * barCount + 0.999f);
                if (litBars > barCount)
                {
                    litBars = barCount;
                }
            }
            HBRUSH green = CreateSolidBrush(RGB(74, 222, 128));
            HBRUSH yellow = CreateSolidBrush(RGB(250, 204, 21));
            HBRUSH red = CreateSolidBrush(RGB(248, 113, 113));
            HBRUSH unlit = CreateSolidBrush(RGB(60, 66, 78));
            for (int i = 0; i < barCount; ++i)
            {
                RECT bar = {
                    barLeft + i * (barWidth + gap), barTop,
                    barLeft + i * (barWidth + gap) + barWidth, barBottom,
                };
                HBRUSH brush = unlit;
                if (i < litBars)
                {
                    if (i >= 12)
                    {
                        brush = red;
                    }
                    else if (i >= 8)
                    {
                        brush = yellow;
                    }
                    else
                    {
                        brush = green;
                    }
                }
                FillRect(buffer, &bar, brush);
            }
            DeleteObject(green);
            DeleteObject(yellow);
            DeleteObject(red);
            DeleteObject(unlit);
        }

        // 关闭按钮（右上角 ×）
        const RECT close = GetMonitorCloseRect(hWnd);
        HPEN closePen = CreatePen(PS_SOLID, 2, RGB(148, 156, 170));
        HGDIOBJ oldPen = SelectObject(buffer, closePen);
        const int cx = (close.left + close.right) / 2;
        const int cy = (close.top + close.bottom) / 2;
        MoveToEx(buffer, cx - 4, cy - 4, nullptr);
        LineTo(buffer, cx + 4, cy + 4);
        MoveToEx(buffer, cx + 4, cy - 4, nullptr);
        LineTo(buffer, cx - 4, cy + 4);
        SelectObject(buffer, oldPen);
        DeleteObject(closePen);

        BitBlt(hdc, 0, 0, width, height, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, oldBufferBitmap);
        DeleteObject(bufferBitmap);
        DeleteDC(buffer);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hWnd, kMonitorTimerId);
        iconOn = nullptr;
        iconOff = nullptr;
        return 0;
    default:
        return DefWindowProcW(hWnd, message, wParam, lParam);
    }
    return 0;
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR lpCmdLine,
    _In_ int nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    // TODO: 在此处放置代码。

    // 初始化全局字符串
    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_PUSHTOTALK, szWindowClass, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_Monitor, monitorWindowClass, MAX_LOADSTRING);

    INITCOMMONCONTROLSEX commonControls = {};
    commonControls.dwSize = sizeof(commonControls);
    commonControls.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&commonControls);
    CreateAppFonts();

    MyRegisterClass(hInstance);        // 主窗口类注册
    MyRegisterMonitorClass(hInstance); // 监控窗口类注册

    // 读取上次保存的绑定与模式；文件不存在或内容无效时保持默认值
    LoadBinding(GetBindingConfigPath(), g_binding);
    g_pendingBinding = g_binding;
    g_bindingText = DescribeBinding(g_binding);
    LoadToggleMode(GetBindingConfigPath(), g_toggleMode);

    if (AudioManager::Instance().Initialize())
    {
        bool muted = false;
        if (AudioManager::Instance().GetMuted(muted))
        {
            // 记住启动前的状态，然后先静音，退出时恢复
            g_initialMuteState = muted;
            g_hasInitialMuteState = true;
            g_isMuted = muted;
            SetMicrophoneMute(true);
        }
    }

    // 执行应用程序初始化:
    if (!InitInstance(hInstance, nCmdShow))
    {
        if (g_hasInitialMuteState)
        {
            SetMicrophoneMute(g_initialMuteState);
        }
        AudioManager::Instance().Shutdown();
        DestroyAppFonts();
        return FALSE;
    };
    UpdateModeButtonText();

    HACCEL hAccelTable = LoadAccelerators(hInstance, MAKEINTRESOURCE(IDC_PUSHTOTALK));
    InstallMainHook(g_toggleMode);
    MSG msg;

    // 主消息循环:
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        if (!TranslateAccelerator(msg.hwnd, hAccelTable, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    if (g_hasInitialMuteState)
    {
        SetMicrophoneMute(g_initialMuteState);
    }
    else
    {
        SetMicrophoneMute(false);
    }
    UninstallMainHook();
    if (hKeyboardCaptureHook != NULL)
    {
        UnhookWindowsHookEx(hKeyboardCaptureHook);
        hKeyboardCaptureHook = NULL;
    }
    if (hMouseCaptureHook != NULL)
    {
        UnhookWindowsHookEx(hMouseCaptureHook);
        hMouseCaptureHook = NULL;
    }
    DestroyAppFonts();
    AudioManager::Instance().Shutdown();
    OutputDebugPrintf("UnhookWindowsExhHook\n");
    return (int)msg.wParam;
}
