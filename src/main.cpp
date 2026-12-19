#include <windows.h>
#include <objbase.h>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "ui/App.h"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // One window at a time: a second start brings the first one forward.
    // (a run with its own HN_DATA_DIR is independent and may run next to the normal one)
    const bool ownData = GetEnvironmentVariableW(L"HN_DATA_DIR", nullptr, 0) > 0;
    HANDLE guard = ownData ? nullptr : CreateMutexW(nullptr, TRUE, L"Local\\HNModManager.SingleInstance");
    if (guard && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(L"HNModManagerWindow", nullptr)) {
            if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        if (guard) CloseHandle(guard);
        return 0;
    }
    ImGui_ImplWin32_EnableDpiAwareness();
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // file pickers need STA
    int rc = 0;
    {
        hn::ui::App app;
        rc = app.run();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    if (guard) {
        ReleaseMutex(guard);
        CloseHandle(guard);
    }
    return rc;
}
