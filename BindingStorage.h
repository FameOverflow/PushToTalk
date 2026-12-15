#pragma once

#include <string>

#include "KeyBinding.h"

// 默认配置文件路径：%APPDATA%\PushToTalk\config.ini
std::wstring GetBindingConfigPath();

// 从 INI 文件读取绑定。成功时写入 binding 并返回 true；
// 文件不存在或内容无效时返回 false，binding 保持不变。
bool LoadBinding(const std::wstring& path, KeyBinding& binding);

// 将绑定写入 INI 文件（自动创建父目录），成功返回 true。
bool SaveBinding(const std::wstring& path, const KeyBinding& binding);

// 发言模式（false=按住发言，true=按一下切换静音）。缺失或无效时返回 false。
bool LoadToggleMode(const std::wstring& path, bool& toggleMode);
bool SaveToggleMode(const std::wstring& path, bool toggleMode);
