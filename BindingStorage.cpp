#include "BindingStorage.h"

#include <cstdio>
#include <cwchar>
#include <cstring>
#include <string>

namespace
{
const wchar_t* const kSection = L"Binding";
const wchar_t* const kSettingsSection = L"Settings";

std::wstring ReadValue(const wchar_t* section, const wchar_t* key, const std::wstring& path)
{
    wchar_t buffer[256] = {};
    GetPrivateProfileStringW(section, key, L"", buffer, ARRAYSIZE(buffer), path.c_str());
    return buffer;
}

bool ParseUnsigned(const std::wstring& text, unsigned long maxValue, UINT& value)
{
    if (text.empty())
    {
        return false;
    }

    wchar_t* end = nullptr;
    const unsigned long parsed = wcstoul(text.c_str(), &end, 0);
    if (end == text.c_str() || end == nullptr || *end != L'\0' || parsed > maxValue)
    {
        return false;
    }

    value = static_cast<UINT>(parsed);
    return true;
}

bool EnsureParentDirectory(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
    {
        return true;
    }

    const std::wstring directory = path.substr(0, slash);
    if (directory.empty())
    {
        return true;
    }
    if (CreateDirectoryW(directory.c_str(), nullptr))
    {
        return true;
    }
    return GetLastError() == ERROR_ALREADY_EXISTS;
}
} // namespace

std::wstring GetBindingConfigPath()
{
    wchar_t appData[MAX_PATH] = {};
    const DWORD appDataLength = GetEnvironmentVariableW(L"APPDATA", appData, ARRAYSIZE(appData));
    if (appDataLength > 0 && appDataLength < ARRAYSIZE(appData))
    {
        return std::wstring(appData) + L"\\PushToTalk\\config.ini";
    }

    // APPDATA 不可用时退回到程序所在目录
    wchar_t executablePath[MAX_PATH] = {};
    const DWORD executableLength = GetModuleFileNameW(nullptr, executablePath, ARRAYSIZE(executablePath));
    if (executableLength > 0 && executableLength < ARRAYSIZE(executablePath))
    {
        std::wstring path(executablePath, executableLength);
        const size_t slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
        {
            path.erase(slash);
        }
        return path + L"\\PushToTalk.ini";
    }

    return L"PushToTalk.ini";
}

bool LoadBinding(const std::wstring& path, KeyBinding& binding)
{
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        return false;
    }

    const std::wstring device = ReadValue(kSection, L"Device", path);
    if (_wcsicmp(device.c_str(), L"mouse") == 0)
    {
        const std::wstring mouseButton = ReadValue(kSection, L"MouseButton", path);
        if (_wcsicmp(mouseButton.c_str(), L"xbutton1") == 0)
        {
            binding = MakeMouseBinding(MouseButton::X1);
            return true;
        }
        if (_wcsicmp(mouseButton.c_str(), L"xbutton2") == 0)
        {
            binding = MakeMouseBinding(MouseButton::X2);
            return true;
        }
        if (_wcsicmp(mouseButton.c_str(), L"middle") == 0)
        {
            binding = MakeMouseBinding(MouseButton::Middle);
            return true;
        }
        return false;
    }

    if (_wcsicmp(device.c_str(), L"keyboard") == 0)
    {
        UINT vk = 0;
        UINT modifiers = 0;
        if (!ParseUnsigned(ReadValue(kSection, L"VirtualKey", path), 0xFF, vk))
        {
            return false;
        }
        if (!ParseUnsigned(ReadValue(kSection, L"Modifiers", path),
            kModCtrl | kModAlt | kModShift | kModWin, modifiers))
        {
            return false;
        }
        if (vk == 0 || vk >= kVkCount)
        {
            return false;
        }
        if (IsModifierKey(vk) && modifiers != 0)
        {
            return false;
        }

        binding = MakeKeyboardBinding(vk, modifiers);
        return true;
    }

    return false;
}

bool SaveBinding(const std::wstring& path, const KeyBinding& binding)
{
    if (!EnsureParentDirectory(path))
    {
        return false;
    }

    const bool keyboard = binding.device == BindingDevice::Keyboard;
    const wchar_t* device = keyboard ? L"keyboard" : L"mouse";

    const wchar_t* mouseButton = L"none";
    if (!keyboard)
    {
        switch (binding.mouseButton)
        {
        case MouseButton::X1:
            mouseButton = L"xbutton1";
            break;
        case MouseButton::X2:
            mouseButton = L"xbutton2";
            break;
        case MouseButton::Middle:
            mouseButton = L"middle";
            break;
        default:
            mouseButton = L"none";
            break;
        }
    }

    wchar_t virtualKey[16] = L"0x00";
    wchar_t modifiers[16] = L"0x00";
    if (keyboard)
    {
        swprintf_s(virtualKey, L"0x%02X", binding.vk);
        swprintf_s(modifiers, L"0x%02X", binding.modifiers);
    }

    if (!WritePrivateProfileStringW(kSection, L"Device", device, path.c_str())
        || !WritePrivateProfileStringW(kSection, L"MouseButton", mouseButton, path.c_str())
        || !WritePrivateProfileStringW(kSection, L"VirtualKey", virtualKey, path.c_str())
        || !WritePrivateProfileStringW(kSection, L"Modifiers", modifiers, path.c_str()))
    {
        return false;
    }

    // 尽量刷新 INI 缓存；即使刷新调用返回失败，前面的写入也已经保存
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    return true;
}

bool LoadToggleMode(const std::wstring& path, bool& toggleMode)
{
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        return false;
    }

    const std::wstring value = ReadValue(kSettingsSection, L"ToggleMode", path);
    if (value == L"0")
    {
        toggleMode = false;
        return true;
    }
    if (value == L"1")
    {
        toggleMode = true;
        return true;
    }
    return false;
}

bool SaveToggleMode(const std::wstring& path, bool toggleMode)
{
    if (!EnsureParentDirectory(path))
    {
        return false;
    }
    if (!WritePrivateProfileStringW(kSettingsSection, L"ToggleMode",
        toggleMode ? L"1" : L"0", path.c_str()))
    {
        return false;
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    return true;
}
