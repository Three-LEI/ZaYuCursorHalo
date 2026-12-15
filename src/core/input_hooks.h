#pragma once

#include <windows.h>

#include <atomic>
#include <thread>

// Dedicated hook threads. The callbacks only post lightweight notifications to
// the main window; every visual and state change happens on the UI thread.
class InputHooks
{
public:
    InputHooks() = default;
    ~InputHooks();

    InputHooks(const InputHooks&) = delete;
    InputHooks& operator=(const InputHooks&) = delete;

    bool Start(HWND target);
    void Stop();
    bool KeyboardInstalled() const { return keyboard_.installed.load(); }
    bool MouseInstalled() const { return mouse_.installed.load(); }

private:
    struct Worker
    {
        std::thread thread;
        HANDLE ready = nullptr;
        HANDLE stop = nullptr;
        std::atomic<bool> running{false};
        std::atomic<bool> installed{false};
    };

    bool StartWorker(Worker& worker, void (InputHooks::*run)());
    void StopWorker(Worker& worker);
    void RunKeyboard();
    void RunMouse();
    static LRESULT CALLBACK KeyboardProc(int code, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK MouseProc(int code, WPARAM wParam, LPARAM lParam);
    void PostActivity();

    HWND target_ = nullptr;
    Worker keyboard_;
    Worker mouse_;
    std::atomic<unsigned long long> lastActivityPost_{0};
    static InputHooks* s_active;
};
