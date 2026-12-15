#pragma once

#include <windows.h>
#include <string>

// 绑定类型：键盘按键或鼠标侧键
enum class BindingDevice
{
    Keyboard,
    Mouse,
};

// 鼠标侧键，数值与 XBUTTON1 / XBUTTON2 一一对应
enum class MouseButton
{
    None = 0,
    X1 = XBUTTON1,
    X2 = XBUTTON2,
    Middle = 3,
};

// 修饰键标志，沿用 RegisterHotKey 的 MOD_* 数值
constexpr UINT kModCtrl = MOD_CONTROL;
constexpr UINT kModAlt = MOD_ALT;
constexpr UINT kModShift = MOD_SHIFT;
constexpr UINT kModWin = MOD_WIN;

// 虚拟键码范围
constexpr int kVkCount = 256;

// 一个完整的发言键绑定：
// - Mouse：只使用 mouseButton（X1 / X2）
// - Keyboard：使用主键 vk 与修饰键 modifiers（Ctrl/Alt/Shift/Win）
struct KeyBinding
{
    BindingDevice device = BindingDevice::Mouse;
    UINT vk = 0;
    UINT modifiers = 0;
    MouseButton mouseButton = MouseButton::X1;
};

KeyBinding MakeMouseBinding(MouseButton button);
KeyBinding MakeKeyboardBinding(UINT vk, UINT modifiers);

// 从低级鼠标钩子的 MSLLHOOKSTRUCT::mouseData 中解析侧键。
// WM_XBUTTONDOWN / WM_XBUTTONUP 的侧键编号位于 mouseData 的高字。
MouseButton MouseButtonFromMouseData(DWORD mouseData);

// 从低级鼠标钩子的消息与 mouseData 中解析鼠标按键（XBUTTON1 / XBUTTON2 / 中键）
MouseButton MouseButtonFromMessage(WPARAM message, DWORD mouseData);

bool IsMouseButtonDownMessage(WPARAM message);
bool IsMouseButtonUpMessage(WPARAM message);

// 虚拟键码对应的修饰键标志；不是修饰键时返回 0
UINT ModifierFlagFromVk(UINT vk);

// vk 是否为修饰键（Ctrl / Alt / Shift / Win 及其左右版本）
bool IsModifierKey(UINT vk);

// 根据当前按下的键计算修饰键状态
UINT ModifiersFromKeyState(const bool keyDown[kVkCount]);

// 判断一次键盘按下事件是否与绑定完全匹配（调用方负责忽略自动重复）。
// 对于修饰键本身作为主键的绑定，只允许该修饰键单独按下（不能额外附带其他修饰键）。
bool KeyboardBindingMatches(const KeyBinding& binding, UINT vk, UINT modifiers);

// 界面显示文本，例如 “XBUTTON1”、“Ctrl+Shift+F1”
std::wstring DescribeBinding(const KeyBinding& binding);

// 修饰键组合的显示文本，例如 “Ctrl+Shift”
std::wstring DescribeModifiers(UINT modifiers);

// 单个虚拟键的显示名，例如 “F1”、“Space”、“A”
std::wstring VirtualKeyName(UINT vk);
