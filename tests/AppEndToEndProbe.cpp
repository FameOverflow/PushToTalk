// 端到端测试：启动真实的 PushToTalk.exe，通过系统级输入注入和 Core Audio
// 读取默认麦克风静音状态，验证鼠标侧键/中键区分、键盘组合键与单修饰键改绑、
// 按住/切换两种发言模式、配置持久化和监控窗口。
//
// 注意：测试会临时修改系统默认麦克风的静音状态，结束时恢复；运行期间会在
// 光标位置创建一个临时的置顶窗口用于接收注入的输入。请勿在语音通话中运行。

#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#include <cstdio>
#include <string>

static const int kChangeButtonId = 130;
static const int kEditId = 131;
static const int kConfirmButtonId = 133;
static const int kModeButtonId = 134;
static const int kMonitorButtonId = 135;

static int g_checks = 0;
static int g_failures = 0;
static IAudioEndpointVolume* g_volume = nullptr;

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

static void PumpFor(DWORD milliseconds)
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

template <typename Predicate>
static bool WaitUntil(DWORD timeoutMs, Predicate predicate)
{
    const ULONGLONG end = GetTickCount64() + timeoutMs;
    for (;;)
    {
        if (predicate())
        {
            return true;
        }
        if (GetTickCount64() >= end)
        {
            return false;
        }
        PumpFor(20);
    }
}

static bool ReadMute(bool& muted)
{
    if (g_volume == nullptr)
    {
        return false;
    }
    BOOL value = FALSE;
    if (FAILED(g_volume->GetMute(&value)))
    {
        return false;
    }
    muted = value != FALSE;
    return true;
}

static bool WriteMute(bool muted)
{
    return g_volume != nullptr && SUCCEEDED(g_volume->SetMute(muted ? TRUE : FALSE, nullptr));
}

static bool WaitForMute(bool expected, DWORD timeoutMs)
{
    return WaitUntil(timeoutMs, [expected]()
    {
        bool current = false;
        return ReadMute(current) && current == expected;
    });
}

static void InjectXButton(WORD button, bool down)
{
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
    input.mi.mouseData = button;
    SendInput(1, &input, sizeof(input));
}

static void InjectMiddleButton(bool down)
{
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
    SendInput(1, &input, sizeof(input));
}

static void InjectKey(WORD vk, bool down)
{
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
    PumpFor(40);
}

static void PressXButton(WORD button)
{
    InjectXButton(button, true);
    PumpFor(60);
}

static void ReleaseXButton(WORD button)
{
    InjectXButton(button, false);
    PumpFor(60);
}

static void PressMiddleButton()
{
    InjectMiddleButton(true);
    PumpFor(60);
}

static void ReleaseMiddleButton()
{
    InjectMiddleButton(false);
    PumpFor(60);
}

static std::wstring ControlText(HWND control)
{
    wchar_t buffer[256] = {};
    DWORD_PTR result = 0;
    if (SendMessageTimeoutW(control, WM_GETTEXT, ARRAYSIZE(buffer),
        reinterpret_cast<LPARAM>(buffer), SMTO_ABORTIFHUNG, 1000, &result) == 0)
    {
        return L"";
    }
    return buffer;
}

static bool ClickButton(HWND button)
{
    return PostMessageW(button, BM_CLICK, 0, 0) != FALSE;
}

struct FindWindowData
{
    DWORD processId;
    const wchar_t* className;
    const wchar_t* title;
    HWND result;
};

static BOOL CALLBACK FindWindowByProcessProc(HWND window, LPARAM lParam)
{
    FindWindowData* data = reinterpret_cast<FindWindowData*>(lParam);
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId != data->processId)
    {
        return TRUE;
    }
    if (data->className != nullptr)
    {
        wchar_t className[128] = {};
        GetClassNameW(window, className, ARRAYSIZE(className));
        if (lstrcmpW(className, data->className) != 0)
        {
            return TRUE;
        }
    }
    if (data->title != nullptr)
    {
        wchar_t title[128] = {};
        GetWindowTextW(window, title, ARRAYSIZE(title));
        if (lstrcmpW(title, data->title) != 0)
        {
            return TRUE;
        }
    }
    data->result = window;
    return FALSE;
}

static HWND FindWindowForProcess(DWORD processId, const wchar_t* className, const wchar_t* title)
{
    FindWindowData data = { processId, className, title, nullptr };
    EnumWindows(FindWindowByProcessProc, reinterpret_cast<LPARAM>(&data));
    return data.result;
}

static LRESULT CALLBACK HelperWindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcW(hWnd, message, wParam, lParam);
}

static bool ActivateWindow(HWND window)
{
    if (window == nullptr)
    {
        return false;
    }

    using SwitchToThisWindowProc = void (WINAPI*)(HWND, BOOL);
    static SwitchToThisWindowProc switchToThisWindow =
        reinterpret_cast<SwitchToThisWindowProc>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SwitchToThisWindow")));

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
    if (foregroundThread != 0 && foregroundThread != currentThread)
    {
        AttachThreadInput(currentThread, foregroundThread, FALSE);
    }
    if (GetForegroundWindow() != window && switchToThisWindow != nullptr)
    {
        switchToThisWindow(window, TRUE);
    }

    // Windows 的前台锁定可能拒绝上面的切换；此时向光标下的测试窗口注入一次
    // 左键点击，让系统把它切到前台。
    if (GetForegroundWindow() != window)
    {
        POINT cursor = {};
        if (GetCursorPos(&cursor))
        {
            SetWindowPos(window, HWND_TOPMOST, cursor.x - 160, cursor.y - 60,
                320, 120, SWP_SHOWWINDOW);
            PumpFor(50);
            INPUT inputs[2] = {};
            inputs[0].type = INPUT_MOUSE;
            inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            inputs[1].type = INPUT_MOUSE;
            inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            SendInput(2, inputs, sizeof(INPUT));
            PumpFor(100);
        }
    }
    PumpFor(50);
    return GetForegroundWindow() == window;
}

static HWND CreateHelperWindow()
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = HelperWindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"PushToTalkE2EHelper";
    RegisterClassW(&wc);

    POINT cursor = {};
    GetCursorPos(&cursor);
    const int width = 320;
    const int height = 120;
    HWND window = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"PushToTalk E2E helper",
        WS_POPUP, cursor.x - width / 2, cursor.y - height / 2, width, height,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (window == nullptr)
    {
        return nullptr;
    }
    ShowWindow(window, SW_SHOW);
    ActivateWindow(window);
    PumpFor(100);
    return window;
}

static bool ClickChangeButton(HWND mainWindow, HWND& editWindow)
{
    HWND button = GetDlgItem(mainWindow, kChangeButtonId);
    editWindow = GetDlgItem(mainWindow, kEditId);
    if (button == nullptr || editWindow == nullptr)
    {
        return false;
    }
    if (!ClickButton(button))
    {
        return false;
    }
    return WaitUntil(2000, [editWindow]() { return IsWindowVisible(editWindow) != FALSE; });
}

static bool ConfirmRebind(HWND mainWindow, HWND& editWindow)
{
    HWND button = GetDlgItem(mainWindow, kConfirmButtonId);
    if (button == nullptr)
    {
        return false;
    }
    const bool posted = ClickButton(button);
    return posted && WaitUntil(2000,
        [editWindow]() { return IsWindowVisible(editWindow) == FALSE; });
}

struct RunningApp
{
    PROCESS_INFORMATION process = {};
    HWND mainWindow = nullptr;
    HWND editWindow = nullptr;
    bool launched = false;
};

static bool LaunchApp(RunningApp& app, const std::string& appPath)
{
    app = RunningApp{};

    std::wstring commandLine = L"\"" + std::wstring(appPath.begin(), appPath.end()) + L"\"";
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    if (!CreateProcessW(nullptr, &commandLine[0], nullptr, nullptr, FALSE, 0,
        nullptr, nullptr, &startup, &app.process))
    {
        return false;
    }
    app.launched = true;

    WaitUntil(5000, [&app]()
    {
        app.mainWindow = FindWindowForProcess(app.process.dwProcessId,
            L"PUSHTOTALK", L"PushToTalk");
        return app.mainWindow != nullptr;
    });
    if (app.mainWindow == nullptr)
    {
        return false;
    }

    // 窗口在安装钩子之前就已显示，等程序消息循环开始运行后再注入输入
    PumpFor(500);
    return true;
}

static void CloseApp(RunningApp& app, const char* checkName)
{
    if (app.mainWindow != nullptr)
    {
        PostMessageW(app.mainWindow, WM_CLOSE, 0, 0);
    }

    if (app.launched)
    {
        const DWORD waitResult = WaitForSingleObject(app.process.hProcess, 3000);
        Check(waitResult == WAIT_OBJECT_0, checkName);
        if (waitResult != WAIT_OBJECT_0)
        {
            TerminateProcess(app.process.hProcess, 1);
            WaitForSingleObject(app.process.hProcess, 1000);
        }
        CloseHandle(app.process.hThread);
        CloseHandle(app.process.hProcess);
        app.process = {};
        app.launched = false;
    }
    app.mainWindow = nullptr;
    app.editWindow = nullptr;
}

int main(int argc, char** argv)
{
    std::string appPath = argc > 1 ? argv[1] : "x64\\Release\\PushToTalk.exe";

    if (FindWindowW(L"PUSHTOTALK", L"PushToTalk") != nullptr)
    {
        std::printf("[FAIL] PushToTalk is already running; close it before running the end-to-end test.\n");
        return 1;
    }

    HRESULT comResult = CoInitialize(nullptr);
    (void)comResult;
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    bool haveAudio = false;
    bool initialMute = false;

    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (SUCCEEDED(hr))
    {
        hr = enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device);
    }
    if (SUCCEEDED(hr))
    {
        hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
            reinterpret_cast<void**>(&g_volume));
    }
    if (SUCCEEDED(hr))
    {
        haveAudio = ReadMute(initialMute);
    }
    Check(haveAudio, "default capture endpoint is available");

    // 使用临时 APPDATA，避免测试读写用户真实的绑定配置
    HWND helper = nullptr;
    bool appIsolated = false;
    bool hadAppData = false;
    wchar_t oldAppData[32768] = {};
    std::wstring isolatedAppData;
    std::wstring configPath;
    if (haveAudio)
    {
        const DWORD oldAppDataLength = GetEnvironmentVariableW(
            L"APPDATA", oldAppData, ARRAYSIZE(oldAppData));
        hadAppData = oldAppDataLength > 0 && oldAppDataLength < ARRAYSIZE(oldAppData);

        wchar_t tempPath[MAX_PATH] = {};
        GetTempPathW(ARRAYSIZE(tempPath), tempPath);
        isolatedAppData = std::wstring(tempPath) + L"PushToTalkE2E_"
            + std::to_wstring(GetCurrentProcessId());
        if (CreateDirectoryW(isolatedAppData.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS)
        {
            appIsolated = SetEnvironmentVariableW(L"APPDATA", isolatedAppData.c_str()) != FALSE;
        }
        configPath = isolatedAppData + L"\\PushToTalk\\config.ini";
        Check(appIsolated, "isolated APPDATA directory is ready for the test");

        helper = CreateHelperWindow();
        Check(helper != nullptr && GetForegroundWindow() == helper,
            "helper window is in the foreground");
    }

    RunningApp app;
    bool current = false;

    if (haveAudio && appIsolated && helper != nullptr)
    {
        // 测试启动前先取消静音，程序启动后应主动静音
        WriteMute(false);
        // 第一次启动：验证默认绑定，并改绑到 XBUTTON2
        const bool launched = LaunchApp(app, appPath);
        Check(launched && app.mainWindow != nullptr, "PushToTalk main window appears (run 1)");
        if (app.mainWindow != nullptr)
        {
            ActivateWindow(helper);
            Check(WaitForMute(true, 1500),
                "app mutes the microphone on startup (run 1)");
            HWND changeButton = GetDlgItem(app.mainWindow, kChangeButtonId);
            HWND edit = GetDlgItem(app.mainWindow, kEditId);
            HWND confirmButton = GetDlgItem(app.mainWindow, kConfirmButtonId);
            HWND modeButton = GetDlgItem(app.mainWindow, kModeButtonId);
            HWND monitorButton = GetDlgItem(app.mainWindow, kMonitorButtonId);
            Check(changeButton != nullptr && edit != nullptr && confirmButton != nullptr,
                "main window controls are present");
            Check(modeButton != nullptr && monitorButton != nullptr,
                "mode and monitor buttons are present");
            Check(modeButton != nullptr && ControlText(modeButton) == L"模式: 按住",
                "initial mode button text is 模式: 按住");

            HWND monitorWindow = FindWindowForProcess(app.process.dwProcessId,
                L"Monitor", L"麦克风监控");
            Check(monitorWindow != nullptr, "monitor window exists");
            if (monitorWindow != nullptr && monitorButton != nullptr)
            {
                Check((GetWindowLongPtrW(monitorWindow, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0,
                    "monitor window is always on top");
                Check(!IsWindowVisible(monitorWindow), "monitor window starts hidden");
                ClickButton(monitorButton);
                Check(WaitUntil(1500, [monitorWindow]()
                {
                    return IsWindowVisible(monitorWindow) != FALSE;
                }), "clicking 监控 shows the monitor window");
                PumpFor(200);
                ClickButton(monitorButton);
                Check(WaitUntil(1500, [monitorWindow]()
                {
                    return IsWindowVisible(monitorWindow) == FALSE;
                }), "clicking 监控 again hides the monitor window");
                ActivateWindow(helper);
            }

            WriteMute(true);
            PressXButton(XBUTTON1);
            Check(WaitForMute(false, 1500), "default XBUTTON1 down unmutes the microphone");
            ReleaseXButton(XBUTTON1);
            Check(WaitForMute(true, 1500), "default XBUTTON1 up mutes the microphone");

            WriteMute(true);
            PressXButton(XBUTTON2);
            PumpFor(300);
            ReadMute(current);
            Check(current, "XBUTTON2 down does not affect the XBUTTON1 binding");
            ReleaseXButton(XBUTTON2);
            PumpFor(300);
            ReadMute(current);
            Check(current, "XBUTTON2 up does not affect the XBUTTON1 binding");

            WriteMute(true);
            Check(ClickChangeButton(app.mainWindow, app.editWindow), "clicking 改绑 enters capture mode");
            PressXButton(XBUTTON1);
            ReleaseXButton(XBUTTON1);
            PumpFor(300);
            ReadMute(current);
            Check(current, "PTT is disabled while capturing a new binding");

            PressXButton(XBUTTON2);
            ReleaseXButton(XBUTTON2);
            Check(WaitUntil(1000, [&app]() { return ControlText(app.editWindow) == L"XBUTTON2"; }),
                "capturing XBUTTON2 displays XBUTTON2");
            Check(ConfirmRebind(app.mainWindow, app.editWindow), "clicking 确认 confirms the rebind");
            Check(ControlText(app.editWindow) == L"XBUTTON2", "confirmed binding text is XBUTTON2");
            ActivateWindow(helper);

            WriteMute(true);
            PressXButton(XBUTTON1);
            ReleaseXButton(XBUTTON1);
            PumpFor(300);
            ReadMute(current);
            Check(current, "in run 1, XBUTTON1 no longer triggers after rebinding");
            WriteMute(true);
            PressXButton(XBUTTON2);
            Check(WaitForMute(false, 1500), "in run 1, XBUTTON2 down unmutes the microphone");
            ReleaseXButton(XBUTTON2);
            Check(WaitForMute(true, 1500), "in run 1, XBUTTON2 up mutes the microphone");
        }
        if (app.launched)
        {
            CloseApp(app, "PushToTalk exits after WM_CLOSE (run 1)");
            Check(WaitForMute(false, 1500),
                "app restores the pre-start unmuted state on exit (run 1)");
        }
        Check(GetFileAttributesW(configPath.c_str()) != INVALID_FILE_ATTRIBUTES,
            "binding config file is written to APPDATA");
    }

    if (haveAudio && appIsolated && helper != nullptr)
    {
        // 第二次启动：验证 XBUTTON2 已持久化，再改绑到 Ctrl+Shift+F1
        const bool launched = LaunchApp(app, appPath);
        Check(launched && app.mainWindow != nullptr, "PushToTalk main window appears (run 2)");
        if (app.mainWindow != nullptr)
        {
            ActivateWindow(helper);
            Check(WaitForMute(true, 1500),
                "app mutes the microphone on startup (run 2)");

            WriteMute(true);
            PressXButton(XBUTTON1);
            ReleaseXButton(XBUTTON1);
            PumpFor(300);
            ReadMute(current);
            Check(current, "saved XBUTTON2 binding is restored: XBUTTON1 does not trigger");
            WriteMute(true);
            PressXButton(XBUTTON2);
            Check(WaitForMute(false, 1500), "saved XBUTTON2 binding is restored: down unmutes");
            ReleaseXButton(XBUTTON2);
            Check(WaitForMute(true, 1500), "saved XBUTTON2 binding is restored: up mutes");

            // 改绑到鼠标中键
            WriteMute(true);
            Check(ClickChangeButton(app.mainWindow, app.editWindow),
                "clicking 改绑 enters capture mode for middle button");
            PressMiddleButton();
            ReleaseMiddleButton();
            Check(WaitUntil(1000, [&app]() { return ControlText(app.editWindow) == L"MBUTTON"; }),
                "capturing middle button displays MBUTTON");
            Check(ConfirmRebind(app.mainWindow, app.editWindow),
                "clicking 确认 confirms the middle button binding");
            Check(ControlText(app.editWindow) == L"MBUTTON",
                "confirmed binding text is MBUTTON");
            ActivateWindow(helper);

            WriteMute(true);
            PressXButton(XBUTTON2);
            ReleaseXButton(XBUTTON2);
            PumpFor(300);
            ReadMute(current);
            Check(current, "after rebinding to middle, XBUTTON2 no longer triggers");
            WriteMute(true);
            PressMiddleButton();
            Check(WaitForMute(false, 1500), "middle button down unmutes the microphone");
            ReleaseMiddleButton();
            Check(WaitForMute(true, 1500), "middle button up mutes the microphone");

            WriteMute(true);
            Check(ClickChangeButton(app.mainWindow, app.editWindow), "clicking 改绑 enters capture mode (run 2)");
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            InjectKey(VK_F1, false);
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);
            PumpFor(100);
            Check(WaitUntil(1000, [&app]() { return ControlText(app.editWindow) == L"Ctrl+Shift+F1"; }),
                "capturing Ctrl+Shift+F1 displays Ctrl+Shift+F1");
            Check(ConfirmRebind(app.mainWindow, app.editWindow), "clicking 确认 confirms the keyboard binding");
            Check(ControlText(app.editWindow) == L"Ctrl+Shift+F1", "confirmed binding text is Ctrl+Shift+F1");
            ActivateWindow(helper);

            WriteMute(true);
            InjectKey(VK_F1, true);
            InjectKey(VK_F1, false);
            PumpFor(300);
            ReadMute(current);
            Check(current, "F1 alone does not trigger the Ctrl+Shift+F1 binding");

            WriteMute(true);
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            Check(WaitForMute(false, 1500), "Ctrl+Shift+F1 down unmutes the microphone");
            InjectKey(VK_F1, false);
            Check(WaitForMute(true, 1500), "releasing F1 mutes the microphone");
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);

            WriteMute(true);
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_LMENU, true);
            InjectKey(VK_F1, true);
            PumpFor(300);
            ReadMute(current);
            Check(current, "extra Alt modifier prevents Ctrl+Shift+F1 from triggering");
            InjectKey(VK_F1, false);
            InjectKey(VK_LMENU, false);
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);

            // 切换到“按一下切换静音”模式并验证
            HWND modeButton = GetDlgItem(app.mainWindow, kModeButtonId);
            Check(modeButton != nullptr && ClickButton(modeButton),
                "clicking mode button switches to toggle mode");
            Check(modeButton != nullptr && WaitUntil(1000, [modeButton]()
            {
                return ControlText(modeButton) == L"模式: 切换";
            }), "mode button text changes to 模式: 切换");

            WriteMute(true);
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            Check(WaitForMute(false, 1500), "toggle mode: pressing Ctrl+Shift+F1 unmutes");
            InjectKey(VK_F1, false);
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);
            PumpFor(250);
            ReadMute(current);
            Check(!current, "toggle mode: releasing keys keeps the microphone unmuted");

            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            Check(WaitForMute(true, 1500), "toggle mode: pressing again mutes the microphone");
            InjectKey(VK_F1, false);
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);
        }
        if (app.launched)
        {
            CloseApp(app, "PushToTalk exits after WM_CLOSE (run 2)");
            Check(WaitForMute(false, 1500),
                "app restores the pre-start unmuted state on exit (run 2)");
        }
    }

    if (haveAudio && appIsolated && helper != nullptr)
    {
        // 第三次启动：验证键盘组合绑定已持久化
        WriteMute(true);
        const bool launched = LaunchApp(app, appPath);
        Check(launched && app.mainWindow != nullptr, "PushToTalk main window appears (run 3)");
        if (app.mainWindow != nullptr)
        {
            ActivateWindow(helper);
            Check(WaitForMute(true, 1500),
                "app keeps a pre-start muted state on startup (run 3)");

            HWND modeButton = GetDlgItem(app.mainWindow, kModeButtonId);
            Check(modeButton != nullptr && ControlText(modeButton) == L"模式: 切换",
                "saved toggle mode is restored on startup");

            // 启动时处于切换模式：按一次切换，松开不恢复
            WriteMute(true);
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            Check(WaitForMute(false, 1500), "restored toggle mode: Ctrl+Shift+F1 down unmutes");
            InjectKey(VK_F1, false);
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);
            PumpFor(250);
            ReadMute(current);
            Check(!current, "restored toggle mode: releasing keys keeps unmuted");
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            Check(WaitForMute(true, 1500), "restored toggle mode: pressing again mutes");
            InjectKey(VK_F1, false);
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);

            Check(modeButton != nullptr && ClickButton(modeButton),
                "clicking mode button switches back to hold mode");
            Check(modeButton != nullptr && WaitUntil(1000, [modeButton]()
            {
                return ControlText(modeButton) == L"模式: 按住";
            }), "mode button text changes to 模式: 按住");

            WriteMute(true);
            InjectKey(VK_F1, true);
            InjectKey(VK_F1, false);
            PumpFor(300);
            ReadMute(current);
            Check(current, "saved Ctrl+Shift+F1 binding is restored: F1 alone does not trigger");

            WriteMute(true);
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LSHIFT, true);
            InjectKey(VK_F1, true);
            Check(WaitForMute(false, 1500), "saved Ctrl+Shift+F1 binding is restored: down unmutes");
            InjectKey(VK_F1, false);
            Check(WaitForMute(true, 1500), "saved Ctrl+Shift+F1 binding is restored: up mutes");
            InjectKey(VK_LSHIFT, false);
            InjectKey(VK_LCONTROL, false);

            // 改绑到单个修饰键 Left Ctrl
            WriteMute(true);
            Check(ClickChangeButton(app.mainWindow, app.editWindow),
                "clicking 改绑 enters capture mode for single modifier");
            InjectKey(VK_LCONTROL, true);
            InjectKey(VK_LCONTROL, false);
            Check(WaitUntil(1000, [&app]() { return ControlText(app.editWindow) == L"Left Ctrl"; }),
                "capturing Left Ctrl displays Left Ctrl");
            Check(ConfirmRebind(app.mainWindow, app.editWindow),
                "clicking 确认 confirms the single modifier binding");
            Check(ControlText(app.editWindow) == L"Left Ctrl",
                "confirmed binding text is Left Ctrl");
            ActivateWindow(helper);

            WriteMute(true);
            InjectKey(VK_LCONTROL, true);
            Check(WaitForMute(false, 1500), "Left Ctrl binding down unmutes the microphone");
            InjectKey(VK_LCONTROL, false);
            Check(WaitForMute(true, 1500), "Left Ctrl binding up mutes the microphone");
        }
        if (app.launched)
        {
            CloseApp(app, "PushToTalk exits after WM_CLOSE (run 3)");
            Check(WaitForMute(true, 1500),
                "app restores the pre-start muted state on exit (run 3)");
        }
    }

    // 清理：恢复麦克风、删除临时配置、恢复环境变量和窗口
    if (haveAudio)
    {
        WriteMute(initialMute);
        bool finalMute = !initialMute;
        const bool restored = ReadMute(finalMute) && finalMute == initialMute;
        Check(restored, "microphone mute state is restored after the test");
    }
    if (!isolatedAppData.empty())
    {
        DeleteFileW(configPath.c_str());
        RemoveDirectoryW((isolatedAppData + L"\\PushToTalk").c_str());
        RemoveDirectoryW(isolatedAppData.c_str());
    }
    if (appIsolated)
    {
        if (hadAppData)
        {
            SetEnvironmentVariableW(L"APPDATA", oldAppData);
        }
        else
        {
            SetEnvironmentVariableW(L"APPDATA", nullptr);
        }
    }
    if (helper != nullptr)
    {
        DestroyWindow(helper);
    }
    if (g_volume != nullptr)
    {
        g_volume->Release();
    }
    if (device != nullptr)
    {
        device->Release();
    }
    if (enumerator != nullptr)
    {
        enumerator->Release();
    }
    CoUninitialize();

    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
