#include "KeyBinding.h"

#include <cstdio>

KeyBinding MakeMouseBinding(MouseButton button)
{
    KeyBinding binding;
    binding.device = BindingDevice::Mouse;
    binding.mouseButton = button;
    return binding;
}

KeyBinding MakeKeyboardBinding(UINT vk, UINT modifiers)
{
    KeyBinding binding;
    binding.device = BindingDevice::Keyboard;
    binding.vk = vk;
    binding.modifiers = modifiers & (kModCtrl | kModAlt | kModShift | kModWin);
    binding.mouseButton = MouseButton::None;
    return binding;
}

MouseButton MouseButtonFromMouseData(DWORD mouseData)
{
    switch (HIWORD(mouseData))
    {
    case XBUTTON1:
        return MouseButton::X1;
    case XBUTTON2:
        return MouseButton::X2;
    default:
        return MouseButton::None;
    }
}

MouseButton MouseButtonFromMessage(WPARAM message, DWORD mouseData)
{
    if (message == WM_XBUTTONDOWN || message == WM_XBUTTONUP)
    {
        return MouseButtonFromMouseData(mouseData);
    }
    if (message == WM_MBUTTONDOWN || message == WM_MBUTTONUP)
    {
        return MouseButton::Middle;
    }
    return MouseButton::None;
}

bool IsMouseButtonDownMessage(WPARAM message)
{
    return message == WM_XBUTTONDOWN || message == WM_MBUTTONDOWN;
}

bool IsMouseButtonUpMessage(WPARAM message)
{
    return message == WM_XBUTTONUP || message == WM_MBUTTONUP;
}

UINT ModifierFlagFromVk(UINT vk)
{
    switch (vk)
    {
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
        return kModCtrl;
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
        return kModAlt;
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
        return kModShift;
    case VK_LWIN:
    case VK_RWIN:
        return kModWin;
    default:
        return 0;
    }
}

bool IsModifierKey(UINT vk)
{
    return ModifierFlagFromVk(vk) != 0;
}

UINT ModifiersFromKeyState(const bool keyDown[kVkCount])
{
    UINT modifiers = 0;

    if (keyDown[VK_CONTROL] || keyDown[VK_LCONTROL] || keyDown[VK_RCONTROL])
    {
        modifiers |= kModCtrl;
    }
    if (keyDown[VK_MENU] || keyDown[VK_LMENU] || keyDown[VK_RMENU])
    {
        modifiers |= kModAlt;
    }
    if (keyDown[VK_SHIFT] || keyDown[VK_LSHIFT] || keyDown[VK_RSHIFT])
    {
        modifiers |= kModShift;
    }
    if (keyDown[VK_LWIN] || keyDown[VK_RWIN])
    {
        modifiers |= kModWin;
    }

    return modifiers;
}

bool KeyboardBindingMatches(const KeyBinding& binding, UINT vk, UINT modifiers)
{
    if (binding.device != BindingDevice::Keyboard || binding.vk != vk)
    {
        return false;
    }

    const UINT selfFlag = ModifierFlagFromVk(binding.vk);
    if (selfFlag != 0)
    {
        // 单独的修饰键作为发言键时，只允许该修饰键按下
        return binding.modifiers == 0 && modifiers == selfFlag;
    }

    return binding.modifiers == modifiers;
}

std::wstring DescribeModifiers(UINT modifiers)
{
    std::wstring text;

    auto append = [&text](const wchar_t* name)
    {
        if (!text.empty())
        {
            text += L"+";
        }
        text += name;
    };

    if (modifiers & kModCtrl)
    {
        append(L"Ctrl");
    }
    if (modifiers & kModAlt)
    {
        append(L"Alt");
    }
    if (modifiers & kModShift)
    {
        append(L"Shift");
    }
    if (modifiers & kModWin)
    {
        append(L"Win");
    }

    return text;
}

std::wstring VirtualKeyName(UINT vk)
{
    if (vk >= 'A' && vk <= 'Z')
    {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= '0' && vk <= '9')
    {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24)
    {
        return std::wstring(L"F") + std::to_wstring(vk - VK_F1 + 1);
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        return std::wstring(L"Numpad ") + std::to_wstring(vk - VK_NUMPAD0);
    }

    switch (vk)
    {
    case VK_BACK: return L"Backspace";
    case VK_TAB: return L"Tab";
    case VK_RETURN: return L"Enter";
    case VK_PAUSE: return L"Pause";
    case VK_CAPITAL: return L"Caps Lock";
    case VK_ESCAPE: return L"Escape";
    case VK_SPACE: return L"Space";
    case VK_PRIOR: return L"Page Up";
    case VK_NEXT: return L"Page Down";
    case VK_END: return L"End";
    case VK_HOME: return L"Home";
    case VK_LEFT: return L"Left";
    case VK_UP: return L"Up";
    case VK_RIGHT: return L"Right";
    case VK_DOWN: return L"Down";
    case VK_SNAPSHOT: return L"Print Screen";
    case VK_INSERT: return L"Insert";
    case VK_DELETE: return L"Delete";
    case VK_LWIN: return L"Left Win";
    case VK_RWIN: return L"Right Win";
    case VK_APPS: return L"Menu";
    case VK_NUMLOCK: return L"Num Lock";
    case VK_SCROLL: return L"Scroll Lock";
    case VK_LSHIFT: return L"Left Shift";
    case VK_RSHIFT: return L"Right Shift";
    case VK_LCONTROL: return L"Left Ctrl";
    case VK_RCONTROL: return L"Right Ctrl";
    case VK_LMENU: return L"Left Alt";
    case VK_RMENU: return L"Right Alt";
    case VK_SHIFT: return L"Shift";
    case VK_CONTROL: return L"Ctrl";
    case VK_MENU: return L"Alt";
    case VK_MULTIPLY: return L"Numpad *";
    case VK_ADD: return L"Numpad +";
    case VK_SUBTRACT: return L"Numpad -";
    case VK_DECIMAL: return L"Numpad .";
    case VK_DIVIDE: return L"Numpad /";
    default:
        break;
    }

    // 其余按键交给系统取本地化名称；失败时退回虚拟键码
    const UINT scanCode = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    const bool extended = vk == VK_INSERT || vk == VK_DELETE || vk == VK_HOME
        || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT
        || vk == VK_LEFT || vk == VK_UP || vk == VK_RIGHT || vk == VK_DOWN
        || vk == VK_RCONTROL || vk == VK_RMENU || vk == VK_DIVIDE
        || vk == VK_NUMLOCK || vk == VK_LWIN || vk == VK_RWIN || vk == VK_APPS;
    const LONG lParam = static_cast<LONG>(scanCode << 16) | (extended ? (1L << 24) : 0);
    wchar_t buffer[64] = {};
    if (scanCode != 0 && GetKeyNameTextW(lParam, buffer, ARRAYSIZE(buffer)) > 0)
    {
        return buffer;
    }

    wchar_t fallback[16] = {};
    swprintf_s(fallback, L"VK 0x%02X", vk);
    return fallback;
}

std::wstring DescribeBinding(const KeyBinding& binding)
{
    if (binding.device == BindingDevice::Mouse)
    {
        switch (binding.mouseButton)
        {
        case MouseButton::X1:
            return L"XBUTTON1";
        case MouseButton::X2:
            return L"XBUTTON2";
        case MouseButton::Middle:
            return L"MBUTTON";
        default:
            return L"未绑定";
        }
    }

    std::wstring text;
    if (binding.modifiers != 0)
    {
        text += DescribeModifiers(binding.modifiers);
        text += L"+";
    }
    text += VirtualKeyName(binding.vk);
    return text;
}
