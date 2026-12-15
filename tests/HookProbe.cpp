// 验证 Windows 低级鼠标钩子能否区分 XBUTTON1 / XBUTTON2，
// 以及注入的键盘事件能否被钩子捕获并正确组成修饰键组合。
// 测试只处理带 INJECTED 标志的事件，并吞掉它们，避免影响桌面上的其他程序。

#include <windows.h>

#include <cstdio>
#include <vector>

#include "../KeyBinding.h"

struct MouseEvent
{
    WPARAM msg;
    DWORD mouseData;
};

struct KeyEvent
{
    WPARAM msg;
    DWORD vk;
};

static std::vector<MouseEvent> g_mouseEvents;
static std::vector<KeyEvent> g_keyEvents;
static int g_injectFailures = 0;
static DWORD g_mainThreadId = 0;
static volatile LONG g_injectionFinished = 0;

static LRESULT CALLBACK MouseHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION)
    {
        const MSLLHOOKSTRUCT* mouse = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if ((mouse->flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) != 0)
        {
            if (wParam == WM_XBUTTONDOWN || wParam == WM_XBUTTONUP
                || wParam == WM_MBUTTONDOWN || wParam == WM_MBUTTONUP)
            {
                g_mouseEvents.push_back({ wParam, mouse->mouseData });
            }
            return 1; // 吞掉注入事件
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

static LRESULT CALLBACK KeyboardHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* keyboard = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if ((keyboard->flags & LLKHF_INJECTED) != 0)
        {
            if (wParam == WM_KEYDOWN || wParam == WM_KEYUP
                || wParam == WM_SYSKEYDOWN || wParam == WM_SYSKEYUP)
            {
                g_keyEvents.push_back({ wParam, keyboard->vkCode });
            }
            return 1; // 吞掉注入事件
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

static void InjectXButton(WORD button, bool down)
{
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
    input.mi.mouseData = button;
    if (SendInput(1, &input, sizeof(input)) != 1)
    {
        ++g_injectFailures;
    }
}

static void InjectMiddleButton(bool down)
{
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
    if (SendInput(1, &input, sizeof(input)) != 1)
    {
        ++g_injectFailures;
    }
}

static void InjectKey(WORD vk, bool down)
{
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    if (SendInput(1, &input, sizeof(input)) != 1)
    {
        ++g_injectFailures;
    }
}

// 必须在另一个线程里注入：SendInput 会等待钩子线程处理输入，
// 如果钩子线程正卡在注入调用里，就会死锁。
static DWORD WINAPI InjectorThread(LPVOID)
{
    Sleep(300);

    InjectXButton(XBUTTON1, true);
    Sleep(80);
    InjectXButton(XBUTTON1, false);
    Sleep(80);
    InjectXButton(XBUTTON2, true);
    Sleep(80);
    InjectXButton(XBUTTON2, false);
    Sleep(80);
    InjectMiddleButton(true);
    Sleep(80);
    InjectMiddleButton(false);
    Sleep(80);

    InjectKey(VK_LCONTROL, true);
    Sleep(80);
    InjectKey(VK_LSHIFT, true);
    Sleep(80);
    InjectKey(VK_F1, true);
    Sleep(80);
    InjectKey(VK_F1, false);
    Sleep(80);
    InjectKey(VK_LSHIFT, false);
    Sleep(80);
    InjectKey(VK_LCONTROL, false);
    Sleep(200);

    InterlockedExchange(&g_injectionFinished, 1);
    PostThreadMessageW(g_mainThreadId, WM_QUIT, 0, 0);
    return 0;
}

static DWORD WINAPI WatchdogThread(LPVOID)
{
    Sleep(15000);
    if (InterlockedCompareExchange(&g_injectionFinished, 0, 0) == 0)
    {
        PostThreadMessageW(g_mainThreadId, WM_QUIT, 0, 0);
    }
    return 0;
}

static bool HasMouseEvent(WPARAM msg, MouseButton button)
{
    for (const MouseEvent& event : g_mouseEvents)
    {
        if (event.msg == msg && MouseButtonFromMessage(event.msg, event.mouseData) == button)
        {
            return true;
        }
    }
    return false;
}

static LRESULT CALLBACK ProbeWindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcW(hWnd, message, wParam, lParam);
}

static void PumpMessages(DWORD milliseconds)
{
    const ULONGLONG end = GetTickCount64() + milliseconds;
    do
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(10);
    } while (GetTickCount64() < end);
}

// 把测试窗口切到前台，避免注入的输入被 UIPI 拦截（前台窗口完整性级别更高时会发生）
static HWND CreateProbeWindow()
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = ProbeWindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"PushToTalkHookProbe";
    RegisterClassW(&wc);

    // 鼠标侧键事件会投递给光标下的窗口而不是前台窗口，把测试窗口放到光标下方，
    // 避免投递目标属于更高完整性级别的进程而被 UIPI 拦截。
    POINT cursor = {};
    GetCursorPos(&cursor);
    const int width = 320;
    const int height = 120;
    HWND window = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"PushToTalk hook probe",
        WS_POPUP, cursor.x - width / 2, cursor.y - height / 2, width, height,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (window == nullptr)
    {
        return nullptr;
    }
    ShowWindow(window, SW_SHOW);

    const HWND foreground = GetForegroundWindow();
    const DWORD foregroundThread = foreground != nullptr
        ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD currentThread = GetCurrentThreadId();
    if (foregroundThread != 0 && foregroundThread != currentThread)
    {
        AttachThreadInput(currentThread, foregroundThread, TRUE);
    }
    SetForegroundWindow(window);
    BringWindowToTop(window);
    if (GetForegroundWindow() != window)
    {
        using SwitchToThisWindowProc = void (WINAPI*)(HWND, BOOL);
        const auto switchToThisWindow = reinterpret_cast<SwitchToThisWindowProc>(
            reinterpret_cast<void*>(GetProcAddress(
                GetModuleHandleW(L"user32.dll"), "SwitchToThisWindow")));
        if (switchToThisWindow != nullptr)
        {
            switchToThisWindow(window, TRUE);
        }
    }
    if (foregroundThread != 0 && foregroundThread != currentThread)
    {
        AttachThreadInput(currentThread, foregroundThread, FALSE);
    }

    // Windows 的前台锁定可能拒绝 SetForegroundWindow / SwitchToThisWindow，
    // 此时向光标下的测试窗口注入一次左键点击，让系统把它切到前台。
    if (GetForegroundWindow() != window)
    {
        GetCursorPos(&cursor);
        SetWindowPos(window, HWND_TOPMOST, cursor.x - width / 2, cursor.y - height / 2,
            width, height, SWP_SHOWWINDOW);
        PumpMessages(50);
        INPUT inputs[2] = {};
        inputs[0].type = INPUT_MOUSE;
        inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[1].type = INPUT_MOUSE;
        inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, inputs, sizeof(INPUT));
        PumpMessages(100);
    }
    UpdateWindow(window);
    return window;
}

static int g_checks = 0;
static int g_failures = 0;

static void Check(bool condition, const char* name)
{
    ++g_checks;
    if (condition)
    {
        std::printf("[PASS] %s\n", name);
    }
    else
    {
        ++g_failures;
        std::printf("[FAIL] %s\n", name);
    }
}

int main()
{
    // 先取一次消息，确保当前线程已经创建消息队列，再安装低级钩子
    MSG queueCheck = {};
    PeekMessageW(&queueCheck, nullptr, 0, 0, PM_NOREMOVE);
    HWND probeWindow = CreateProbeWindow();

    HHOOK mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, nullptr, 0);
    HHOOK keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHookProc, nullptr, 0);
    if (mouseHook == nullptr || keyboardHook == nullptr)
    {
        std::printf("[FAIL] SetWindowsHookEx failed, error=%lu\n", GetLastError());
        if (mouseHook != nullptr)
        {
            UnhookWindowsHookEx(mouseHook);
        }
        if (keyboardHook != nullptr)
        {
            UnhookWindowsHookEx(keyboardHook);
        }
        return 1;
    }

    std::printf("probe window became foreground: %s\n",
        GetForegroundWindow() == probeWindow ? "yes" : "no");

    g_mainThreadId = GetCurrentThreadId();
    HANDLE injector = CreateThread(nullptr, 0, InjectorThread, nullptr, 0, nullptr);
    HANDLE watchdog = CreateThread(nullptr, 0, WatchdogThread, nullptr, 0, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (injector != nullptr)
    {
        WaitForSingleObject(injector, 2000);
        CloseHandle(injector);
    }
    if (watchdog != nullptr)
    {
        CloseHandle(watchdog);
    }
    UnhookWindowsHookEx(mouseHook);
    UnhookWindowsHookEx(keyboardHook);
    if (probeWindow != nullptr)
    {
        DestroyWindow(probeWindow);
    }

    std::printf("mouse events received: %zu, keyboard events received: %zu\n",
        g_mouseEvents.size(), g_keyEvents.size());
    for (const MouseEvent& event : g_mouseEvents)
    {
        std::printf("  mouse msg=0x%X mouseData=0x%08lX xbutton=%u\n",
            static_cast<unsigned>(event.msg), event.mouseData,
            static_cast<unsigned>(HIWORD(event.mouseData)));
    }
    for (const KeyEvent& event : g_keyEvents)
    {
        std::printf("  key msg=0x%X vk=0x%02lX\n",
            static_cast<unsigned>(event.msg), event.vk);
    }

    Check(g_injectFailures == 0, "SendInput succeeded for every event");
    Check(InterlockedCompareExchange(&g_injectionFinished, 0, 0) != 0,
        "injector thread finished before timeout");

    Check(HasMouseEvent(WM_XBUTTONDOWN, MouseButton::X1),
        "WH_MOUSE_LL receives injected XBUTTON1 down with high word 1");
    Check(HasMouseEvent(WM_XBUTTONUP, MouseButton::X1),
        "WH_MOUSE_LL receives injected XBUTTON1 up with high word 1");
    Check(HasMouseEvent(WM_XBUTTONDOWN, MouseButton::X2),
        "WH_MOUSE_LL receives injected XBUTTON2 down with high word 2");
    Check(HasMouseEvent(WM_XBUTTONUP, MouseButton::X2),
        "WH_MOUSE_LL receives injected XBUTTON2 up with high word 2");
    Check(HasMouseEvent(WM_MBUTTONDOWN, MouseButton::Middle),
        "WH_MOUSE_LL receives injected middle button down");
    Check(HasMouseEvent(WM_MBUTTONUP, MouseButton::Middle),
        "WH_MOUSE_LL receives injected middle button up");

    const KeyBinding x1Binding = MakeMouseBinding(MouseButton::X1);
    const KeyBinding x2Binding = MakeMouseBinding(MouseButton::X2);
    int x1DownMatches = 0;
    int x2DownMatches = 0;
    for (const MouseEvent& event : g_mouseEvents)
    {
        if (event.msg != WM_XBUTTONDOWN)
        {
            continue;
        }
        const MouseButton button = MouseButtonFromMouseData(event.mouseData);
        if (button == x1Binding.mouseButton)
        {
            ++x1DownMatches;
        }
        if (button == x2Binding.mouseButton)
        {
            ++x2DownMatches;
        }
    }
    Check(x1DownMatches == 1 && x2DownMatches == 1,
        "X1 binding ignores X2 and X2 binding ignores X1");

    const size_t expectedKeyCount = 6;
    Check(g_keyEvents.size() == expectedKeyCount,
        "WH_KEYBOARD_LL receives the injected modifier/key sequence");
    if (g_keyEvents.size() == expectedKeyCount)
    {
        const DWORD expectedVk[expectedKeyCount] = {
            VK_LCONTROL, VK_LSHIFT, VK_F1, VK_F1, VK_LSHIFT, VK_LCONTROL,
        };
        const WPARAM expectedMsg[expectedKeyCount] = {
            WM_KEYDOWN, WM_KEYDOWN, WM_KEYDOWN, WM_KEYUP, WM_KEYUP, WM_KEYUP,
        };
        bool sequenceOk = true;
        for (size_t i = 0; i < expectedKeyCount; ++i)
        {
            if (g_keyEvents[i].vk != expectedVk[i] || g_keyEvents[i].msg != expectedMsg[i])
            {
                sequenceOk = false;
            }
        }
        Check(sequenceOk, "injected key sequence matches Ctrl down, Shift down, F1 down/up, Shift up, Ctrl up");
    }

    bool keyDown[kVkCount] = {};
    bool ctrlShiftF1Matched = false;
    bool plainF1Matched = false;
    for (const KeyEvent& event : g_keyEvents)
    {
        const bool isDown = event.msg == WM_KEYDOWN || event.msg == WM_SYSKEYDOWN;
        const bool isUp = event.msg == WM_KEYUP || event.msg == WM_SYSKEYUP;
        if (event.vk < kVkCount)
        {
            if (isDown)
            {
                keyDown[event.vk] = true;
            }
            else if (isUp)
            {
                keyDown[event.vk] = false;
            }
        }
        if (isDown && event.vk == VK_F1)
        {
            const UINT modifiers = ModifiersFromKeyState(keyDown);
            if (KeyboardBindingMatches(MakeKeyboardBinding(VK_F1, kModCtrl | kModShift), VK_F1, modifiers))
            {
                ctrlShiftF1Matched = true;
            }
            if (KeyboardBindingMatches(MakeKeyboardBinding(VK_F1, 0), VK_F1, modifiers))
            {
                plainF1Matched = true;
            }
        }
    }
    Check(ctrlShiftF1Matched, "Ctrl+Shift+F1 binding matches observed hook state");
    Check(!plainF1Matched, "plain F1 binding does not match when Ctrl+Shift are held");

    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
