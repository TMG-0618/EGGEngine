#pragma once
#include <string>
#include <format>
#include <Windows.h>

class Logger {
public:
    // 文字列を出力ウィンドウに表示
    static void Log(const std::string& message);

    // ワイド文字列版
    static void Log(const std::wstring& message);

    // 型変換用ユーティリティ
    static std::wstring ConvertString(const std::string& str);
    static std::string ConvertString(const std::wstring& str);
};
