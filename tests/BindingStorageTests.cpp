#include "../BindingStorage.h"

#include <windows.h>

#include <cstdio>
#include <string>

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

static bool SameBinding(const KeyBinding& left, const KeyBinding& right)
{
    return left.device == right.device && left.vk == right.vk
        && left.modifiers == right.modifiers && left.mouseButton == right.mouseButton;
}

static std::wstring MakeTempDirectory()
{
    wchar_t tempPath[MAX_PATH] = {};
    GetTempPathW(ARRAYSIZE(tempPath), tempPath);
    return std::wstring(tempPath) + L"PushToTalkBindingStorageTest_"
        + std::to_wstring(GetCurrentProcessId());
}

static void WriteInvalidConfig(const std::wstring& path,
    const wchar_t* device, const wchar_t* mouseButton,
    const wchar_t* virtualKey, const wchar_t* modifiers)
{
    WritePrivateProfileStringW(L"Binding", L"Device", device, path.c_str());
    WritePrivateProfileStringW(L"Binding", L"MouseButton", mouseButton, path.c_str());
    WritePrivateProfileStringW(L"Binding", L"VirtualKey", virtualKey, path.c_str());
    WritePrivateProfileStringW(L"Binding", L"Modifiers", modifiers, path.c_str());
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
}

int main()
{
    const std::wstring directory = MakeTempDirectory();
    const std::wstring path = directory + L"\\config.ini";
    DeleteFileW(path.c_str());
    RemoveDirectoryW(directory.c_str());

    // 文件不存在时加载失败，且不修改原绑定
    KeyBinding binding = MakeMouseBinding(MouseButton::X2);
    Check(!LoadBinding(path, binding), "missing file: LoadBinding returns false");
    Check(SameBinding(binding, MakeMouseBinding(MouseButton::X2)),
        "missing file: binding stays unchanged");

    // 保存应自动创建父目录
    Check(SaveBinding(path, MakeMouseBinding(MouseButton::X1)),
        "SaveBinding creates parent directory and file");
    Check(GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES,
        "config file exists after SaveBinding");

    // 鼠标侧键往返
    KeyBinding loaded = MakeKeyboardBinding('A', kModCtrl);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, MakeMouseBinding(MouseButton::X1)),
        "mouse X1 round-trip");
    Check(SaveBinding(path, MakeMouseBinding(MouseButton::X2)), "save mouse X2");
    loaded = MakeKeyboardBinding('A', 0);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, MakeMouseBinding(MouseButton::X2)),
        "mouse X2 round-trip");

    const KeyBinding middle = MakeMouseBinding(MouseButton::Middle);
    Check(SaveBinding(path, middle), "save mouse middle button");
    loaded = MakeMouseBinding(MouseButton::X1);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, middle),
        "mouse middle button round-trip");

    // 键盘组合键往返
    const KeyBinding f8 = MakeKeyboardBinding(VK_F8, 0);
    Check(SaveBinding(path, f8), "save F8");
    loaded = MakeMouseBinding(MouseButton::X1);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, f8), "F8 round-trip");

    const KeyBinding ctrlShiftF1 = MakeKeyboardBinding(VK_F1, kModCtrl | kModShift);
    Check(SaveBinding(path, ctrlShiftF1), "save Ctrl+Shift+F1");
    loaded = MakeMouseBinding(MouseButton::X1);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, ctrlShiftF1),
        "Ctrl+Shift+F1 round-trip");

    const KeyBinding allModifiers = MakeKeyboardBinding('K',
        kModCtrl | kModAlt | kModShift | kModWin);
    Check(SaveBinding(path, allModifiers), "save Ctrl+Alt+Shift+Win+K");
    loaded = MakeMouseBinding(MouseButton::X1);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, allModifiers),
        "Ctrl+Alt+Shift+Win+K round-trip");

    const KeyBinding leftCtrl = MakeKeyboardBinding(VK_LCONTROL, 0);
    Check(SaveBinding(path, leftCtrl), "save single Left Ctrl modifier binding");
    loaded = MakeMouseBinding(MouseButton::X1);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, leftCtrl),
        "single modifier key round-trip");

    // 保存后切换回鼠标，确认旧字段不会影响解析
    Check(SaveBinding(path, MakeMouseBinding(MouseButton::X1)), "save mouse X1 again");
    loaded = MakeKeyboardBinding('A', 0);
    Check(LoadBinding(path, loaded) && SameBinding(loaded, MakeMouseBinding(MouseButton::X1)),
        "keyboard fields left in file do not affect mouse binding");

    // 各种无效内容应被拒绝，且不修改原绑定
    const KeyBinding original = MakeKeyboardBinding('A', kModCtrl);
    loaded = original;
    WriteInvalidConfig(path, L"mouse", L"xbutton3", L"0x00", L"0x0");
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "invalid mouse button rejected without changing binding");

    WriteInvalidConfig(path, L"joystick", L"xbutton1", L"0x00", L"0x0");
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "unknown device rejected without changing binding");

    WriteInvalidConfig(path, L"keyboard", L"none", L"0xA2", L"0x2");
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "modifier key with extra modifiers rejected");

    WriteInvalidConfig(path, L"keyboard", L"none", L"0x00", L"0x0");
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "virtual key 0 rejected");

    WriteInvalidConfig(path, L"keyboard", L"none", L"0x100", L"0x0");
    loaded = original;
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "virtual key >= 256 rejected");

    WriteInvalidConfig(path, L"keyboard", L"none", L"0x70", L"0xFF");
    loaded = original;
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "unsupported modifier bits rejected");

    WriteInvalidConfig(path, L"keyboard", L"none", L"not-a-number", L"0x0");
    loaded = original;
    Check(!LoadBinding(path, loaded) && SameBinding(loaded, original),
        "non-numeric virtual key rejected");

    // 模式持久化
    bool toggleMode = true;
    toggleMode = false;
    Check(!LoadToggleMode(path, toggleMode), "missing ToggleMode returns false");
    Check(SaveToggleMode(path, true), "save toggle mode true");
    toggleMode = false;
    Check(LoadToggleMode(path, toggleMode) && toggleMode, "load toggle mode true");
    Check(SaveBinding(path, f8), "saving binding keeps settings section");
    toggleMode = false;
    Check(LoadToggleMode(path, toggleMode) && toggleMode,
        "binding save does not erase toggle mode");
    Check(SaveToggleMode(path, false), "save toggle mode false");
    toggleMode = true;
    Check(LoadToggleMode(path, toggleMode) && !toggleMode, "load toggle mode false");

    WritePrivateProfileStringW(L"Settings", L"ToggleMode", L"invalid", path.c_str());
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    toggleMode = true;
    Check(!LoadToggleMode(path, toggleMode) && toggleMode,
        "invalid ToggleMode value returns false without changing result");

    DeleteFileW(path.c_str());
    RemoveDirectoryW(directory.c_str());

    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
