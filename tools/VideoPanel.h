#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <future>
#include <thread>
#include "api/ICallService.h"

// 独立于 Qt 的集成测试面板。窗口线程保持消息循环，避免 SDL 绑定时互相等待。
class VideoPanel {
    std::thread gui;
    DWORD id = 0;
    bupt::Windows views{};
    static LRESULT CALLBACK process(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_CLOSE) {
            ShowWindow(hwnd, SW_MINIMIZE);
            return 0; // 通话期间由通信线程决定窗口生命周期
        }
        if (msg == WM_CTLCOLORSTATIC) {
            auto dc = reinterpret_cast<HDC>(w);
            SetTextColor(dc, RGB(222,239,250));
            SetBkMode(dc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(GetStockObject(BLACK_BRUSH));
        }
        return DefWindowProcW(hwnd,msg,w,l);
    }
    void run(bool hidden, std::promise<bupt::Windows> ready) {
        id = GetCurrentThreadId();
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"BuptMediaPanel";
        wc.lpfnWndProc = process;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        RegisterClassW(&wc);
        HWND root = CreateWindowW(wc.lpszClassName, L"BUPT Talk   /   Media monitor",
             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
             CW_USEDEFAULT, CW_USEDEFAULT, 808, 394, nullptr, nullptr, wc.hInstance, nullptr);
        if (!root) { ready.set_value({}); return; }
        auto child = [&](int x, int y, int width, int height, const wchar_t* label) {
            return CreateWindowW(L"STATIC",label,WS_CHILD | WS_VISIBLE | SS_CENTER,
                    x,y,width,height,root,nullptr,wc.hInstance,nullptr);
        };
        child(12,12,376,22,L"LOCAL  /  本地预览");
        child(404,12,376,22,L"REMOTE  /  对方画面");
        auto local = child(12,44,376,282,L"");
        auto remote = child(404,44,376,282,L"");
        if (!hidden) ShowWindow(root,SW_SHOWNOACTIVATE);
        ready.set_value({reinterpret_cast<std::uintptr_t>(local),reinterpret_cast<std::uintptr_t>(remote)});
        MSG message;
        while (GetMessageW(&message,nullptr,0,0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        DestroyWindow(root);
    }
public:
    VideoPanel() = default;
    bupt::Windows open(bool hidden) {
        if (!gui.joinable()) {
            std::promise<bupt::Windows> ready;
            auto result = ready.get_future();
            gui = std::thread(&VideoPanel::run,this,hidden,std::move(ready));
            views = result.get();
        }
        if (!views.preview || !views.remote) throw std::runtime_error("cannot create video panel");
        return views;
    }
    ~VideoPanel() {
        if (gui.joinable()) {
            PostThreadMessageW(id,WM_QUIT,0,0);
            gui.join();
        }
    }
};
