// SPDX-License-Identifier: GPL-2.0-only
#include <windows.h>
#include <cstdio>
LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_APP + 10) {
        SetPropW(window, L"WDNBusy", reinterpret_cast<HANDLE>(1));
        Sleep(1400);
        RemovePropW(window, L"WDNBusy");
        return 0;
    }
    if (msg == WM_APP + 9) {
        auto second = CreateWindowW(L"STATIC", L"Fixture events", WS_OVERLAPPEDWINDOW, 45, 70, 400, 270,
                                    nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
        ShowWindow(second, SW_SHOWNOACTIVATE);
        return reinterpret_cast<LRESULT>(second);
    }
    if (msg == WM_APP + 8) {
        KillTimer(window, 1);
        SetWindowTextW(window, w == 1 ? L"Event  Feed — 音声 🎙" : L"Chat — 配信 🎙");
        return 1;
    }
    if (msg == WM_APP + 7) {
        HWND field = ChildWindowFromPoint(window, {20, 22});
        if (field && field != window && GetParent(window) != nullptr) {
            SendMessageW(field, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(4, 6));
            SendMessageW(field, WM_LBUTTONUP, 0, MAKELPARAM(4, 6));
            SendMessageW(field, EM_SETSEL, 0, -1);
            SendMessageW(field, WM_CHAR, L'X', 1);
            wchar_t text[8]{};
            if (GetWindowTextW(field, text, 8) == 1 && text[0] == L'X')
                SetPropW(window, L"WDNInputOK", reinterpret_cast<HANDLE>(1));
        }
        return 0;
    }
    if (msg == WM_WINDOWPOSCHANGED) {
        RECT r{};
        GetWindowRect(window, &r);
        if (auto out = _wfopen(L"fixture-position.txt", L"w")) {
            fprintf(out, "%ld %ld %ld %ld", r.left, r.top, r.right, r.bottom);
            fclose(out);
        }
    }
    if (msg == WM_TIMER) {
        if (w == 2) {
            DestroyWindow(window);
            return 0;
        }
        SetWindowTextW(window, L"Track test — 配信 🎙");
        KillTimer(window, w);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, w, l);
}
int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = L"WDNIsolatedFixture";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    HWND h = CreateWindowW(wc.lpszClassName, L"Track test — 音声 🎙", WS_OVERLAPPEDWINDOW, 25, 40, 530, 355,
                           nullptr, nullptr, wc.hInstance, nullptr);
    if (!h)
        return 1;
    CreateWindowW(L"EDIT", L"Window Dock test fixture", WS_CHILD | WS_VISIBLE | WS_BORDER, 12, 12, 230, 30, h,
                  nullptr, wc.hInstance, nullptr);
    ShowWindow(h, SW_HIDE);
    ShowWindow(h, SW_SHOWNOACTIVATE);
    SetTimer(h, 1, 6000, nullptr);
    SetTimer(h, 2, GetEnvironmentVariableW(L"WDN_LAUNCH_TEST", nullptr, 0) ? 12000 : 55000, nullptr);
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
