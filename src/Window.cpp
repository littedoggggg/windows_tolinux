#include "Window.h"

#include <backends/imgui_impl_win32.h>

constexpr static const wchar_t* WindowClassName = L"SampleWindowClass";

Window::Window(const std::wstring& title, std::uint32_t width, std::uint32_t height): width_(width), height_(height) {
    const auto hInstance = GetModuleHandleW(NULL);

    WNDCLASSEXW windowClass   = {0};
    windowClass.cbSize        = sizeof(WNDCLASSEXW);
    windowClass.style         = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc   = MessageProc;
    windowClass.hInstance     = hInstance;
    windowClass.hCursor       = LoadCursor(NULL, IDC_ARROW);
    windowClass.lpszClassName = WindowClassName;
    RegisterClassExW(&windowClass);

    RECT windowRect = {0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

    // Create the window and store a handle to it.
    hwnd_ = CreateWindowW(windowClass.lpszClassName,
                          title.c_str(),
                          WS_OVERLAPPEDWINDOW,
                          CW_USEDEFAULT,
                          CW_USEDEFAULT,
                          windowRect.right - windowRect.left,
                          windowRect.bottom - windowRect.top,
                          NULL, // We have no parent window.
                          NULL, // We aren't using menus.
                          hInstance,
                          this);

    ShowWindow(hwnd_, SW_NORMAL);    

    RECT clientRect;
    GetClientRect(hwnd_, &clientRect);
    if((clientRect.right - clientRect.left) != width || (clientRect.bottom - clientRect.top) != height) { std::exit(3); }
    
    UpdateWindow(hwnd_);
}

Window::~Window() {
    DestroyWindow(hwnd_);

    const auto hInstance = GetModuleHandleW(NULL);
    UnregisterClassW(WindowClassName, hInstance);
}

void Window::Close() { PostMessageA(hwnd_, WM_CLOSE, 0, 0); }

bool Window::HandleEvents() {
    MSG  msg  = {};
    bool quit = false;

    while(PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);

        if(msg.message == WM_QUIT) { quit = true; }
    }

    return !quit;
}

HWND Window::GetHandle() const { return hwnd_; }

std::uint32_t Window::GetWidth() const { return width_; }

std::uint32_t Window::GetHeight() const { return height_; }

// Forward-declaration of ImGui Message Proc Handler
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Window Message Proc Handler
LRESULT WINAPI Window::MessageProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if(ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) { return true; }

    switch(msg) {
    case WM_CREATE: {
        // Save the Window instance pointer passed in to CreateWindow.
        LPCREATESTRUCT pCreateStruct = reinterpret_cast<LPCREATESTRUCT>(lParam);
        SetWindowLongPtr(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pCreateStruct->lpCreateParams));
    }
        return 0;

    case WM_GETMINMAXINFO: {
        // This section specifies the maximum allowed window size
        //   Resize operations are automatically capped at the value specified here
        RECT maxWindowRect       = {};
        maxWindowRect.right      = 1 << 14;
        maxWindowRect.bottom     = 1 << 14;
        const auto windowStyle   = GetWindowLong(hWnd, GWL_STYLE);
        const auto windowExStyle = GetWindowLong(hWnd, GWL_EXSTYLE);
        AdjustWindowRectEx(&maxWindowRect, windowStyle, false, windowExStyle);

        MINMAXINFO* minmax       = (MINMAXINFO*)lParam;
        minmax->ptMaxTrackSize.x = maxWindowRect.right - maxWindowRect.left;
        minmax->ptMaxTrackSize.y = maxWindowRect.bottom - maxWindowRect.top;
    }
        return 0;
    case WM_SIZE: {
        Window* window = reinterpret_cast<Window*>(GetWindowLongPtr(hWnd, GWLP_USERDATA));

        // Update width & height in window instance. Swapchain resizing will be handled in main loop.
        window->width_  = LOWORD(lParam);
        window->height_ = HIWORD(lParam);
    }
        return 0;
    case WM_SYSCOMMAND:
        if((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
            return 0;
        break;
    case WM_DESTROY: ::PostQuitMessage(0); return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}