#pragma once

// Device.h includes relevant headers for Window creation
#include "Device.h"

class Window {
public:
    Window(const std::wstring& title, std::uint32_t width, std::uint32_t height);
    ~Window();

    void Close();
    bool HandleEvents();

    HWND GetHandle() const;

    std::uint32_t GetWidth() const;
    std::uint32_t GetHeight() const;

private:
    HWND hwnd_ = NULL;

    std::uint32_t width_;
    std::uint32_t height_;

    static LRESULT WINAPI MessageProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
};
