#pragma once

inline bool browserRunning() {
    DWORD session{};
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session)) return true;
    for (auto p : processesNamed(L"Gamma22Tray.exe")) {
        DWORD other{};
        if (ProcessIdToSessionId(p.pid, &other) && other == session) return true;
    }
    return false;
}

#include <shlobj.h>
#include <shldisp.h>
#include <exdisp.h>

// Browser Gamma Fix must run in Explorer's desktop context, not as admin.
inline void runAsDesktopUser(const wchar_t* exe, const wchar_t* args) {
    startup::Apartment apartment;
    auto require = [](HRESULT hr) {
        if (hr != S_OK) fail(L"Start Chrome companion through Explorer", DWORD(hr));
    };
    ATL::CComPtr<IShellWindows> windows;
    require(windows.CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER));
    ATL::CComVariant location(CSIDL_DESKTOP), empty;
    ATL::CComPtr<IDispatch> desktop;
    long hwnd{};
    require(windows->FindWindowSW(&location, &empty, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &desktop));
    ATL::CComQIPtr<IServiceProvider> services(desktop);
    if (!services) require(E_NOINTERFACE);
    ATL::CComPtr<IShellBrowser> browser;
    require(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser)));
    ATL::CComPtr<IShellView> view;
    require(browser->QueryActiveShellView(&view));
    ATL::CComPtr<IDispatch> background, app;
    require(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&background)));
    ATL::CComQIPtr<IShellFolderViewDual> folder(background);
    if (!folder) require(E_NOINTERFACE);
    require(folder->get_Application(&app));
    ATL::CComQIPtr<IShellDispatch2> shell(app);
    if (!shell) require(E_NOINTERFACE);
    require(shell->ShellExecute(ATL::CComBSTR(exe), ATL::CComVariant(args), empty,
                                ATL::CComVariant(L"open"), ATL::CComVariant(SW_SHOWNORMAL)));
}

class ChromeCompanion {
    wchar_t cookie_[48]{};
    std::wstring file_;
    ULONGLONG launched_{};
    unsigned attempts_{};
    bool started_{};
    bool failed_{};

    void launch(HWND owner) {
        if (file_.empty()) {
            GUID id{};
            if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, cookie_, ARRAYSIZE(cookie_)))
                fail(L"Create Chrome session ID");
            wchar_t temp[MAX_PATH + 1];
            DWORD n = GetTempPathW(ARRAYSIZE(temp), temp);
            if (!n || n >= ARRAYSIZE(temp)) fail(L"Locate temporary directory");
            const auto path = std::wstring(temp) + L"ChromeGamma-" + cookie_ + L".exe";
            auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(103), MAKEINTRESOURCEW(10));
            if (!resource) fail(L"Locate Chrome companion");
            auto bytes = LockResource(LoadResource(nullptr, resource));
            auto size = SizeofResource(nullptr, resource);
            if (!bytes || !size) fail(L"Load Chrome companion");
            Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr));
            if (file.value == INVALID_HANDLE_VALUE) fail(L"Create Chrome companion");
            DWORD written{};
            if (!WriteFile(file, bytes, size, &written, nullptr) || written != size)
                fail(L"Extract Chrome companion");
            file_ = path;
        }
        wchar_t args[96];
        swprintf_s(args, L"%llu %ls", reinterpret_cast<ULONG_PTR>(owner), cookie_);
        if (!SetPropW(owner, cookie_, reinterpret_cast<HANDLE>(2))) fail(L"Publish Chrome mode");
        runAsDesktopUser(file_.c_str(), args);
        launched_ = GetTickCount64();
        started_ = true;
    }

public:
    std::wstring status;
    void sync(HWND owner, bool enabled) {
        if (browserRunning()) {
            enabled = false;
            status = L"Exit standalone Browser Gamma Fix";
        } else status.clear();
        if (started_) {
            SetPropW(owner, cookie_, reinterpret_cast<HANDLE>(enabled ? 2ULL : 1ULL));
            wchar_t text[101]{};
            DWORD size = sizeof(text);
            if (RegGetValueW(HKEY_CURRENT_USER, settingsKey, cookie_, RRF_RT_REG_SZ,
                             nullptr, text, &size) == ERROR_SUCCESS) {
                if (status.empty()) status = text;
                return;
            }
            if (GetTickCount64() - launched_ < 30000) {
                if (status.empty()) status = L"Chrome starting";
                return;
            }
            started_ = false;
        }
        if (!enabled) return;
        if (failed_ || attempts_ >= 2) {
            status = L"Chrome unavailable";
            return;
        }
        try {
            ++attempts_;
            launch(owner);
            status = L"Chrome starting";
        } catch (...) {
            failed_ = true;
            status = L"Chrome launch failed";
        }
    }

    ~ChromeCompanion() {
        // Destroying the owner window tells the helper to restore and exit.
        if (!file_.empty()) {
            for (int i = 0; i < 150; ++i) {
                if (DeleteFileW(file_.c_str())) break;
                const auto error = GetLastError();
                if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION) break;
                Sleep(100);
            }
        }
    }
};
