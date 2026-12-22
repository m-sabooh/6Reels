#pragma once
#include "channel.h"
#include <algorithm>

// No disk I/O or process enumeration on the game thread. The private job
// accounts for the host and its descendants, including exited helpers.
struct Performance {
    struct Cpu {
        ULONGLONG host{}, job{};
        bool valid{};
        void sample(const Host& h) {
            FILETIME created, exited, kernel, user;
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION a{};
            valid = GetProcessTimes(h.process, &created, &exited, &kernel, &user)
                 && QueryInformationJobObject(h.job, JobObjectBasicAccountingInformation, &a, sizeof a, nullptr);
            if (!valid) return;
            auto units = [](FILETIME t) { return (ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
            host = units(kernel) + units(user);
            job = a.TotalKernelTime.QuadPart + a.TotalUserTime.QuadPart;
        }
    } cpu;
    struct Window {
        LONG64 start{}, tickTime{}, tickMax{}, copy{}, layer{}, age{}, ageMax{}, gapMax{};
        unsigned ticks{}, sent{}, uploads{}, ages{}, busy{};
    } w;
    PreviewStats base{}, last{};
    LONG64 previous{}, enabledAt{};
    double ms{};
    DWORD processors{};
    bool active{}, baseline{};
    char rate[96]{}, timing[96]{}, resources[96]{};

    static LONG64 now() {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        return q.QuadPart;
    }
    void begin(const Host& h, bool fromLaunch) {
        *this = {};
        active = true;
        baseline = fromLaunch;
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        ms = 1000.0 / frequency.QuadPart;
        processors = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        cpu.sample(h);
        enabledAt = w.start = now();
        InterlockedExchange64(&h.frame->measure, 1);
        strcpy_s(rate, "6Reels    Measuring...");
    }
    void upload(const PreviewStats& sample, unsigned sent, LONG64 beginCopy, LONG64 endCopy, LONG64 end) {
        if (!baseline) { base = sample; baseline = true; }
        last = sample;
        ++w.uploads;
        w.sent += sent;
        w.copy += endCopy - beginCopy;
        w.layer += end - endCopy;
        if (previous) w.gapMax = std::max(w.gapMax, end - previous);
        previous = end;
        if (sample.captureStart >= enabledAt && sample.captureStart <= end) {
            LONG64 age = end - sample.captureStart;
            ++w.ages;
            w.age += age;
            w.ageMax = std::max(w.ageMax, age);
        }
    }
    void tick(LONG64 start) {
        LONG64 cost = now() - start;
        ++w.ticks;
        w.tickTime += cost;
        w.tickMax = std::max(w.tickMax, cost);
    }
    void report(const Host& h, void (*log)(const char*), bool stop) {
        LONG64 end = now();
        double duration = (end - w.start) * ms;
        if (stop) {
            active = false;
            InterlockedExchange64(&h.frame->measure, 0);
        } else if (duration < 5000) return;
        if (duration <= 0 || !w.ticks) return;
        double hz = 1000 / duration;
        auto mean = [&](LONG64 sum, LONG64 count) { return count > 0 ? sum * ms / count : -1.; };
        Cpu next;
        next.sample(h);
        double host = -1, total = -1;
        if (processors && next.valid && cpu.valid) {
            double scale = 1.0 / (100 * duration * processors);
            host = (next.host - cpu.host) * scale;
            total = (next.job - cpu.job) * scale;
        }
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        double peak = QueryInformationJobObject(h.job, JobObjectExtendedLimitInformation, &limits, sizeof limits, nullptr)
                    ? limits.PeakJobMemoryUsed / 1048576. : -1.;
        double check = mean(last.checkTicks-base.checkTicks, last.checks-base.checks);
        double capture = mean(last.captureTicks-base.captureTicks, last.captures-base.captures);
        double wait = mean(last.waitTicks-base.waitTicks, last.captures-base.captures);
        auto fits = last.fits-base.fits, busy = last.busy-base.busy;
        double fit = mean(last.fitTicks-base.fitTicks, fits);
        double publish = mean(last.publishTicks-base.publishTicks, fits-busy);
        double age = mean(w.age, w.ages);
        sprintf_s(rate, "Ticks %.1f   Sent %.1f   Up %.1f /s", w.ticks*hz, w.sent*hz, w.uploads*hz);
        if (age >= 0)
            sprintf_s(timing, "Age %.0f ms   Upload %.2f ms", age, mean(w.copy+w.layer,w.uploads));
        else strcpy_s(timing, "Waiting for timed previews");
        if (total >= 0 && peak >= 0)
            sprintf_s(resources, "Viewer CPU %.1f%%   Peak %.0f MiB", total, peak);
        else strcpy_s(resources, "Resource counters unavailable");
        char line[768];
        sprintf_s(line, "6Reels: perf1 partial=%d seconds=%.3f ticks_s=%.2f sent_s=%.2f uploads_s=%.2f "
            "skipped=%u read_busy=%u write_busy=%lld checks_s=%.2f captures_s=%.2f "
            "check_ms=%.3f capture_ms=%.3f wait_ms=%.3f fit_ms=%.3f publish_ms=%.3f "
            "copy_ms=%.3f layer_ms=%.3f age_ms=%.2f age_max_ms=%.2f gap_max_ms=%.2f "
            "tick_ms=%.3f tick_max_ms=%.3f host_cpu=%.2f viewer_cpu=%.2f peak_commit_mib=%.1f",
            int(stop), duration/1000, w.ticks*hz, w.sent*hz, w.uploads*hz, w.sent-w.uploads,
            w.busy, busy, (last.checks-base.checks)*hz, (last.captures-base.captures)*hz,
            check, capture, wait, fit, publish, mean(w.copy,w.uploads), mean(w.layer,w.uploads),
            age, w.ageMax*ms, w.gapMax*ms, mean(w.tickTime,w.ticks), w.tickMax*ms, host, total, peak);
        log(line);
        cpu = next;
        base = last;
        w = {};
        w.start = end;
    }
};
