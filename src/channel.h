#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

constexpr int Width = 512, Height = 910;
constexpr int StreamWidth = 360, StreamHeight = 640;
enum Command : LONG { None, Next, Previous, Like, Mute };
enum State : LONG { Loading, Playing, Blocked, Failed, Compact };
enum Heart : LONG { Unknown, Available, OnPage, Pending, Unconfirmed };

// Cumulative Stopwatch counts copied under the existing frame lock. QPC uses
// the same clock in both processes. Keep the legacy frame prefix intact.
struct PreviewStats {
    LONG64 checks, checkTicks, captures, captureTicks, waitTicks, fits, fitTicks, publishTicks, busy, captureStart;
};
// Private unnamed mapping. Offset layout shared with Channel.cs. Neither end waits
// on the other. The producer replaces stale frames, the consumer skips busy ones.
struct Frame {
    volatile LONG busy, sequence, state, heart, muted, token;
    volatile LONG64 command;
    volatile LONG64 heartbeat; // Zero requests a muted shutdown after a recent click.
    uint32_t pixels[Width * Height];
    volatile LONG64 measure;
    PreviewStats preview;
};
static_assert(offsetof(Frame, pixels) == 40);
static_assert(offsetof(Frame, measure) == 1863720 && sizeof(PreviewStats) == 80);

struct Host {
    HANDLE process{}, job{};
    Frame* frame{};

    void stop() {
        if (job) CloseHandle(job); // KILL_ON_JOB_CLOSE also covers a crashed runner.
        if (process) CloseHandle(process);
        if (frame) UnmapViewOfFile(frame);
        *this = {};
    }

    // ViceHook shadow-copies ASIs into %TEMP%. Its own DLL stays in mods.
    bool launch(HMODULE hook) {
        if (!hook) return false;
        wchar_t path[2048];
        DWORD n = GetModuleFileNameW(hook, path, _countof(path));
        if (!n || n >= _countof(path)) return false;
        std::wstring dir(path);
        dir.resize(dir.find_last_of(L'\\') + 1);
        dir += L"6Reels";
        const auto exe = dir + L"\\6ReelsHost.exe";

        job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits))
            return false;
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(Frame), nullptr);
        if (!mapping) return false;
        frame = static_cast<Frame*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Frame)));
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof si;
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 2, 0, &bytes);
        auto attrs = static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(), 0, bytes));
        PROCESS_INFORMATION pi{};
        if (frame && attrs && InitializeProcThreadAttributeList(attrs, 2, 0, &bytes)) {
            si.lpAttributeList = attrs;
            auto args = L"\"" + exe + L"\" --view " + std::to_wstring(reinterpret_cast<uintptr_t>(mapping));
            frame->heartbeat = GetTickCount64();
            if (UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &mapping, sizeof mapping, nullptr, nullptr)
                && UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job, sizeof job, nullptr, nullptr)
                && CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT,
                                  nullptr, dir.c_str(), &si.StartupInfo, &pi)) {
                process = pi.hProcess;
                CloseHandle(pi.hThread);
            }
            DeleteProcThreadAttributeList(attrs);
        }
        if (attrs) HeapFree(GetProcessHeap(), 0, attrs);
        CloseHandle(mapping);
        return process != nullptr;
    }
    bool send(Command action, LONG token) {
        LONG64 word = (static_cast<LONG64>(token) << 32) | action;
        return !InterlockedCompareExchange64(&frame->command, word, 0);
    }
};
