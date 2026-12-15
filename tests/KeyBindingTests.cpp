#include "../KeyBinding.h"

#include <cstdio>
#include <cstring>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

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

static bool SameText(const std::wstring& actual, const wchar_t* expected)
{
    return actual == expected;
}

static void TestMouseData()
{
    Check(MouseButtonFromMouseData(MAKELONG(0, XBUTTON1)) == MouseButton::X1,
        "mouseData high word XBUTTON1 -> X1");
    Check(MouseButtonFromMouseData(MAKELONG(0, XBUTTON2)) == MouseButton::X2,
        "mouseData high word XBUTTON2 -> X2");
    Check(MouseButtonFromMouseData(MAKELONG(0x1234, XBUTTON2)) == MouseButton::X2,
        "mouseData low word is ignored");
    Check(MouseButtonFromMouseData(0) == MouseButton::None,
        "mouseData 0 -> None");
    Check(MouseButtonFromMouseData(MAKELONG(120, 0)) == MouseButton::None,
        "wheel mouseData -> None");
    Check(MouseButtonFromMouseData(MAKELONG(0, 3)) == MouseButton::None,
        "unknown X button -> None");

    Check(MouseButtonFromMessage(WM_XBUTTONDOWN, MAKELONG(0, XBUTTON1)) == MouseButton::X1,
        "WM_XBUTTONDOWN + mouseData high word XBUTTON1 -> X1");
    Check(MouseButtonFromMessage(WM_XBUTTONUP, MAKELONG(0, XBUTTON2)) == MouseButton::X2,
        "WM_XBUTTONUP + mouseData high word XBUTTON2 -> X2");
    Check(MouseButtonFromMessage(WM_MBUTTONDOWN, 0) == MouseButton::Middle,
        "WM_MBUTTONDOWN -> Middle");
    Check(MouseButtonFromMessage(WM_MBUTTONUP, 0) == MouseButton::Middle,
        "WM_MBUTTONUP -> Middle");
    Check(MouseButtonFromMessage(WM_LBUTTONDOWN, 0) == MouseButton::None,
        "WM_LBUTTONDOWN is not bindable");
    Check(MouseButtonFromMessage(WM_MOUSEWHEEL, MAKELONG(0, 120)) == MouseButton::None,
        "mouse wheel is not bindable");
    Check(IsMouseButtonDownMessage(WM_XBUTTONDOWN) && IsMouseButtonDownMessage(WM_MBUTTONDOWN)
        && !IsMouseButtonDownMessage(WM_XBUTTONUP),
        "mouse button down messages detected");
    Check(IsMouseButtonUpMessage(WM_XBUTTONUP) && IsMouseButtonUpMessage(WM_MBUTTONUP)
        && !IsMouseButtonUpMessage(WM_XBUTTONDOWN),
        "mouse button up messages detected");

    Check(DescribeBinding(MakeMouseBinding(MouseButton::X1)) == L"XBUTTON1",
        "describe X1 as XBUTTON1");
    Check(DescribeBinding(MakeMouseBinding(MouseButton::X2)) == L"XBUTTON2",
        "describe X2 as XBUTTON2");
    Check(DescribeBinding(MakeMouseBinding(MouseButton::Middle)) == L"MBUTTON",
        "describe Middle as MBUTTON");
}

static void TestModifiers()
{
    Check(IsModifierKey(VK_LCONTROL) && IsModifierKey(VK_RCONTROL)
        && IsModifierKey(VK_LSHIFT) && IsModifierKey(VK_RSHIFT)
        && IsModifierKey(VK_LMENU) && IsModifierKey(VK_RMENU)
        && IsModifierKey(VK_LWIN) && IsModifierKey(VK_RWIN),
        "left and right modifier keys are modifiers");
    Check(!IsModifierKey('A') && !IsModifierKey(VK_F1) && !IsModifierKey(VK_SPACE),
        "normal keys are not modifiers");
    Check(ModifierFlagFromVk(VK_LCONTROL) == kModCtrl
        && ModifierFlagFromVk(VK_RMENU) == kModAlt
        && ModifierFlagFromVk(VK_LSHIFT) == kModShift
        && ModifierFlagFromVk(VK_RWIN) == kModWin
        && ModifierFlagFromVk('A') == 0,
        "ModifierFlagFromVk maps specific modifiers");

    bool down[kVkCount] = {};
    Check(ModifiersFromKeyState(down) == 0, "no key down -> no modifiers");

    down[VK_LCONTROL] = true;
    Check(ModifiersFromKeyState(down) == kModCtrl, "left control -> Ctrl");
    down[VK_RCONTROL] = true;
    down[VK_LCONTROL] = false;
    Check(ModifiersFromKeyState(down) == kModCtrl, "right control -> Ctrl");
    down[VK_RCONTROL] = false;

    down[VK_LSHIFT] = true;
    down[VK_LMENU] = true;
    down[VK_RWIN] = true;
    Check(ModifiersFromKeyState(down) == (kModShift | kModAlt | kModWin),
        "Shift + Alt + Win combined");

    bool generic[kVkCount] = {};
    generic[VK_CONTROL] = true;
    generic[VK_SHIFT] = true;
    generic[VK_MENU] = true;
    Check(ModifiersFromKeyState(generic) == (kModCtrl | kModShift | kModAlt),
        "generic modifier virtual keys are supported");
}

static void TestKeyboardMatching()
{
    const KeyBinding ctrlShiftA = MakeKeyboardBinding('A', kModCtrl | kModShift);

    Check(KeyboardBindingMatches(ctrlShiftA, 'A', kModCtrl | kModShift),
        "Ctrl+Shift+A matches exact event");
    Check(!KeyboardBindingMatches(ctrlShiftA, 'A', kModCtrl),
        "Ctrl+A does not match Ctrl+Shift+A binding");
    Check(!KeyboardBindingMatches(ctrlShiftA, 'A', kModCtrl | kModShift | kModAlt),
        "extra modifier does not match");
    Check(!KeyboardBindingMatches(ctrlShiftA, 'B', kModCtrl | kModShift),
        "different key does not match");

    const KeyBinding f8 = MakeKeyboardBinding(VK_F8, 0);
    Check(KeyboardBindingMatches(f8, VK_F8, 0), "F8 binding matches F8");
    Check(!KeyboardBindingMatches(f8, VK_F8, kModAlt), "Alt+F8 does not match F8 binding");
    Check(!KeyboardBindingMatches(f8, 'A', 0), "A does not match F8 binding");

    const KeyBinding mouse = MakeMouseBinding(MouseButton::X1);
    Check(!KeyboardBindingMatches(mouse, 'A', 0),
        "mouse binding never matches keyboard events");
    Check(!KeyboardBindingMatches(ctrlShiftA, 'A', kModCtrl | kModShift | kModWin),
        "Win modifier is part of exact match");

    Check(DescribeBinding(ctrlShiftA) == L"Ctrl+Shift+A",
        "describe Ctrl+Shift+A");
    Check(DescribeBinding(f8) == L"F8", "describe F8");
    Check(DescribeBinding(MakeKeyboardBinding('K',
        kModCtrl | kModAlt | kModShift | kModWin)) == L"Ctrl+Alt+Shift+Win+K",
        "describe all modifiers in stable order");
    Check(DescribeBinding(MakeKeyboardBinding(VK_SPACE, 0)) == L"Space",
        "describe Space");
    Check(DescribeBinding(MakeKeyboardBinding(VK_ESCAPE, kModCtrl)) == L"Ctrl+Escape",
        "describe Ctrl+Escape");
    Check(DescribeBinding(MakeKeyboardBinding(VK_F12, 0)) == L"F12",
        "describe F12");
    Check(DescribeBinding(MakeKeyboardBinding(VK_NUMPAD5, 0)) == L"Numpad 5",
        "describe Numpad 5");
    Check(DescribeBinding(MakeKeyboardBinding(VK_UP, kModShift)) == L"Shift+Up",
        "describe Shift+Up");
    Check(DescribeBinding(MakeKeyboardBinding('Z', 0)) == L"Z",
        "describe letter key");

    const KeyBinding leftCtrl = MakeKeyboardBinding(VK_LCONTROL, 0);
    Check(KeyboardBindingMatches(leftCtrl, VK_LCONTROL, kModCtrl),
        "single modifier binding: Left Ctrl matches its own key");
    Check(!KeyboardBindingMatches(leftCtrl, VK_LCONTROL, kModCtrl | kModShift),
        "single modifier binding: extra Shift prevents match");
    Check(!KeyboardBindingMatches(leftCtrl, VK_RCONTROL, kModCtrl),
        "single modifier binding: opposite side does not match");
    Check(!KeyboardBindingMatches(MakeKeyboardBinding(VK_LCONTROL, kModShift),
        VK_LCONTROL, kModCtrl | kModShift),
        "modifier primary key with extra modifiers never matches");
    Check(DescribeBinding(leftCtrl) == L"Left Ctrl",
        "describe single modifier binding");
}

int main()
{
    TestMouseData();
    TestModifiers();
    TestKeyboardMatching();

    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
