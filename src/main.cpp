#include <windows.h>
#include <objbase.h>

#include <functional>
#include <string>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "ui/App.h"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // One window at a time per data folder: a second start brings the first one forward.
    // (a run with its own HN_DATA_DIR is independent and may run next to the normal one)
    std::wstring mutexName = L"Local\\HNModManager.SingleInstance";
    wchar_t dataDir[1024] = {};
    if (GetEnvironmentVariableW(L"HN_DATA_DIR", dataDir, 1024) > 0)
        mutexName += L"." + std::to_wstring(std::hash<std::wstring>{}(dataDir));
    // After a self-update the new exe is started with --updated while the old one is still closing.
    const bool updated = wcsstr(GetCommandLineW(), L"--updated") != nullptr;
    HANDLE guard = CreateMutexW(nullptr, TRUE, mutexName.c_str());
    const bool another = guard && GetLastError() == ERROR_ALREADY_EXISTS;
    if (another && updated) {
        const DWORD w = WaitForSingleObject(guard, 20000);
        if (w != WAIT_OBJECT_0 && w != WAIT_ABANDONED) {
            CloseHandle(guard);
            return 0;
        }
    } else if (another) {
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
