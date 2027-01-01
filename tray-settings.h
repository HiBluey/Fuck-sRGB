#pragma once
#include <atlbase.h>
#include <taskschd.h>
#include <sddl.h>
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

constexpr wchar_t settingsKey[] = L"Software\\Fuck-sRGB";

inline Mode savedMode() {
    DWORD value{}, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, settingsKey, L"Mode", RRF_RT_REG_DWORD,
                     nullptr, &value, &size) == ERROR_SUCCESS && value < selectableCount)
        return static_cast<Mode>(value);
    return Mode::Unknown;
}

namespace startup {
using ATL::CComPtr;
using ATL::CComBSTR;
using ATL::CComVariant;

inline void check(HRESULT hr) {
    if (FAILED(hr)) fail(L"Access Windows Task Scheduler", static_cast<DWORD>(hr));
}

struct Apartment {
    Apartment() { check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)); }
    ~Apartment() { CoUninitialize(); }
};

struct Task {
    Apartment com;
    CComPtr<ITaskService> service;
    CComPtr<ITaskFolder> root;
    CComBSTR user, name;
    CComVariant empty;

    Task() {
        ATL::CHandle token;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.m_h)) fail(L"Open user token");
        alignas(TOKEN_USER) BYTE buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        DWORD size{};
        if (!GetTokenInformation(token, TokenUser, buffer, sizeof(buffer), &size)) fail(L"Read user token");
        LPWSTR sid{};
        if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid, &sid))
            fail(L"Read user SID");
        user = sid;
        LocalFree(sid);
        name = L"Fuck-sRGB-";
        check(name.Append(user));
        check(service.CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER));
        check(service->Connect(empty, empty, empty, empty));
        check(service->GetFolder(CComBSTR(L"\\"), &root));
    }

    bool enabled() {
        CComPtr<IRegisteredTask> task;
        HRESULT hr = root->GetTask(name, &task);
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) return false;
        check(hr);
        VARIANT_BOOL enabled{};
        check(task->get_Enabled(&enabled));
        return enabled == VARIANT_TRUE;
    }

    void toggle() {
        if (enabled()) {
            check(root->DeleteTask(name, 0));
            return;
        }
        wchar_t path[32768];
        DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
        if (!length || length >= ARRAYSIZE(path)) fail(L"Locate executable");
        CComPtr<ITaskDefinition> def;
        check(service->NewTask(0, &def));
        CComPtr<IPrincipal> principal;
        check(def->get_Principal(&principal));
        check(principal->put_RunLevel(TASK_RUNLEVEL_HIGHEST));
        CComPtr<ITaskSettings> settings;
        check(def->get_Settings(&settings));
        check(settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE));
        check(settings->put_StopIfGoingOnBatteries(VARIANT_FALSE));
        check(settings->put_ExecutionTimeLimit(CComBSTR(L"PT0S")));
        CComPtr<ITriggerCollection> triggers;
        CComPtr<ITrigger> trigger;
        check(def->get_Triggers(&triggers));
        check(triggers->Create(TASK_TRIGGER_LOGON, &trigger));
        CComPtr<ILogonTrigger> logon;
        check(trigger.QueryInterface(&logon));
        check(logon->put_UserId(user));
        check(logon->put_Delay(CComBSTR(L"PT10S")));
        CComPtr<IActionCollection> actions;
        CComPtr<IAction> action;
        check(def->get_Actions(&actions));
        check(actions->Create(TASK_ACTION_EXEC, &action));
        CComPtr<IExecAction> exec;
        check(action.QueryInterface(&exec));
        check(exec->put_Path(CComBSTR(path)));
        CComPtr<IRegisteredTask> registered;
        check(root->RegisterTaskDefinition(name, def, TASK_CREATE_OR_UPDATE, CComVariant(user.m_str),
              empty, TASK_LOGON_INTERACTIVE_TOKEN, empty, &registered));
    }
};
}
