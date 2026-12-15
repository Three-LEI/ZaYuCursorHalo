#include "core/input_hooks.h"

#include "core/base.h"

InputHooks* InputHooks::s_active = nullptr;

namespace
{
// The halo is moved directly from these input messages (instead of waiting for
// a 16 ms frame timer). 6 ms caps updates at ~167 Hz, which still feeds every
// 125 Hz mouse report while leaving headroom on older Win7 machines.
// the UI queue. Do not use GetTickCount64 here: its 10-16 ms resolution would
// quantize motion updates into visible steps.
constexpr ULONGLONG kActivityPostIntervalMs = 6;

unsigned long long QpcNow()
{
    LARGE_INTEGER counter = {};
    QueryPerformanceCounter(&counter);
    return static_cast<unsigned long long>(counter.QuadPart);
}

unsigned long long ActivityIntervalTicks()
{
    static const unsigned long long interval = []() {
        LARGE_INTEGER frequency = {};
        QueryPerformanceFrequency(&frequency);
        return static_cast<unsigned long long>(frequency.QuadPart * kActivityPostIntervalMs / 1000);
    }();
    return interval;
}
}

InputHooks::~InputHooks()
{
    Stop();
}

bool InputHooks::Start(HWND target)
{
    if (!target || !IsWindow(target))
        return false;
    Stop();
    target_ = target;
    s_active = this;
    const bool keyboard = StartWorker(keyboard_, &InputHooks::RunKeyboard);
    const bool mouse = StartWorker(mouse_, &InputHooks::RunMouse);
    if (!keyboard && !mouse)
    {
        target_ = nullptr;
        s_active = nullptr;
    }
    return keyboard && mouse;
}

void InputHooks::Stop()
{
    StopWorker(keyboard_);
    StopWorker(mouse_);
    target_ = nullptr;
    s_active = nullptr;
}

bool InputHooks::StartWorker(Worker& worker, void (InputHooks::*run)())
{
    worker.installed.store(false);
    worker.running.store(true);
    worker.ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    worker.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!worker.ready || !worker.stop)
    {
        StopWorker(worker);
        return false;
    }
    try
    {
        worker.thread = std::thread(run, this);
    }
    catch (...)
    {
        StopWorker(worker);
        return false;
    }
    const DWORD wait = WaitForSingleObject(worker.ready, 3000);
    const bool ok = wait == WAIT_OBJECT_0 && worker.installed.load();
    if (!ok)
        StopWorker(worker);
    return ok;
}

void InputHooks::StopWorker(Worker& worker)
{
    worker.running.store(false);
    if (worker.stop)
        SetEvent(worker.stop);
    if (worker.thread.joinable())
        worker.thread.join();
    if (worker.ready)
    {
        CloseHandle(worker.ready);
        worker.ready = nullptr;
    }
    if (worker.stop)
    {
        CloseHandle(worker.stop);
        worker.stop = nullptr;
    }
    worker.installed.store(false);
}

void InputHooks::RunKeyboard()
{
    const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &InputHooks::KeyboardProc, GetModuleHandleW(nullptr), 0);
    keyboard_.installed.store(hook != nullptr);
    if (keyboard_.ready)
        SetEvent(keyboard_.ready);
    if (!hook)
    {
        keyboard_.running.store(false);
        return;
    }

    MSG message = {};
    while (keyboard_.running.load())
    {
        const DWORD wait = MsgWaitForMultipleObjectsEx(1, &keyboard_.stop, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_OBJECT_0)
            break;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                keyboard_.running.store(false);
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    UnhookWindowsHookEx(hook);
    keyboard_.running.store(false);
}

void InputHooks::RunMouse()
{
    const HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, &InputHooks::MouseProc, GetModuleHandleW(nullptr), 0);
    mouse_.installed.store(hook != nullptr);
    if (mouse_.ready)
        SetEvent(mouse_.ready);
    if (!hook)
    {
        mouse_.running.store(false);
        return;
    }

    MSG message = {};
    while (mouse_.running.load())
    {
        const DWORD wait = MsgWaitForMultipleObjectsEx(1, &mouse_.stop, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_OBJECT_0)
            break;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                mouse_.running.store(false);
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    UnhookWindowsHookEx(hook);
    mouse_.running.store(false);
}

void InputHooks::PostActivity()
{
    if (!target_)
        return;
    const unsigned long long now = QpcNow();
    unsigned long long last = lastActivityPost_.load();
    if (last != 0 && now - last < ActivityIntervalTicks())
        return;
    if (lastActivityPost_.compare_exchange_strong(last, now))
        PostMessageW(target_, app::kMsgMouseActivity, 0, 0);
}

LRESULT CALLBACK InputHooks::KeyboardProc(int code, WPARAM wParam, LPARAM lParam)
{
    InputHooks* self = s_active;
    if (code == HC_ACTION && self && self->target_)
    {
        const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
        const bool up = wParam == WM_KEYUP || wParam == WM_SYSKEYUP;
        if (down || up)
        {
            const KBDLLHOOKSTRUCT* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
            if (info)
                PostMessageW(self->target_, app::kMsgKey, info->vkCode, down ? 1 : 0);
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

LRESULT CALLBACK InputHooks::MouseProc(int code, WPARAM wParam, LPARAM lParam)
{
    InputHooks* self = s_active;
    if (code == HC_ACTION && self && self->target_)
    {
        const MSLLHOOKSTRUCT* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (info)
        {
            if (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN || wParam == WM_MBUTTONDOWN)
            {
                PostMessageW(
                    self->target_,
                    app::kMsgMouseClick,
                    wParam,
                    MAKELPARAM(info->pt.x, info->pt.y));
            }
            switch (wParam)
            {
            case WM_MOUSEMOVE:
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
                self->PostActivity();
                break;
            default:
                break;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
