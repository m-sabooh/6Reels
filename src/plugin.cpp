#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "main.h"
#include "channel.h"
#include "performance.h"
#include <algorithm>
#include <cstring>

namespace {
HMODULE self;
#define REQUIRED(X) X(phoneAppAdd) X(phoneFocusedApp) X(phoneScreenOpen) X(phoneScreenShow) \
    X(layerBegin) X(layerEnd) X(layerFree) X(drawText) X(drawRect) X(drawImage) \
    X(createTextureFromPixels) X(setTexturePixels) X(inputOwnerPush) X(inputOwnerPop) \
    X(inputOwnerIsTop) X(inputOwnerTop) X(getMouseState) X(keyboardHandlerRegister) \
    X(eventSubscribe) X(unloadHandlerRegister) X(scriptWait) X(blockGameKey)
#define MEMBER(fn) decltype(&::fn) fn{};
struct Api {
    MEMBER(scriptRegister) MEMBER(scriptUnregister) MEMBER(showNotification) MEMBER(logLine)
    REQUIRED(MEMBER)
} vh;

constexpr uint32_t hash(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += *s; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11;
    return h + (h << 15);
}
constexpr auto appId = hash("6reels_instagram");
constexpr uint64_t defaultIcon = 0x7F76BAFA77B67264ull;
constexpr unsigned launchFocused = 0xE15DE0A1;
constexpr uint32_t white = 0xffffffff, pink = 0xff548aff;
Host browser;
Performance perf;
bool measure, togglePerf;
int owner, label, screen, visible;
int textures[2] = {-1,-1}, current;
uint32_t pixels[Width * Height];
LONG lastSeq, token, heart, muted;
ULONGLONG finishBy, started, lastFrame, allowLike, nextScroll;
bool openRequested, probeRequested, probe;
const char* interruption;
Command request;
int32_t wheel;
unsigned counter;
// Log aggregate throughput and upload cost, never page or account data.
struct StreamStats {
    ULONGLONG since{};
    LARGE_INTEGER frequency{};
    unsigned uploads{};
    LONGLONG total{}, peak{};
    void reset(ULONGLONG now) {
        *this = {};
        since = now;
        QueryPerformanceFrequency(&frequency);
    }
    void report(ULONGLONG now) {
        if (!uploads || now <= since) return;
        double ms = 1000.0 / frequency.QuadPart;
        char line[160];
        sprintf_s(line, "6Reels: %.1f uploads/s, upload + layer avg %.2f ms, peak %.2f ms",
                  1000.0 * uploads / (now-since), total*ms/uploads, peak*ms);
        vh.logLine(line);
        reset(now);
    }
    void record(LARGE_INTEGER begin, ULONGLONG now) {
        LARGE_INTEGER end;
        QueryPerformanceCounter(&end);
        auto cost = end.QuadPart - begin.QuadPart;
        if (!uploads) since = now;
        ++uploads;
        total += cost;
        peak = std::max(peak,cost);
        if (now-since >= 10000) report(now);
    }
} stats;

void show(int layer) {
    if (visible == layer) return;
    if (vh.phoneScreenShow(layer)) visible = layer;
}
void text(const char* s, float y, float size, uint32_t color = white) {
    vh.drawText(s, .5f, y, size, color, 1);
}
void closeView(const char* reason, const char* notification = nullptr) {
    if (perf.active) perf.report(browser, vh.logLine, true);
    if (owner) {
        char line[192];
        sprintf_s(line, "6Reels: %s closed after %llu ms (%s)", probe ? "probe" : "viewer",
                  GetTickCount64()-started, reason);
        vh.logLine(line);
    }
    show(0);
    if (owner) vh.inputOwnerPop(owner);
    owner = 0;
    // Give an already dispatched Like time to finish without blocking the game.
    if (browser.frame && GetTickCount64() < finishBy && !notification) {
        InterlockedExchange64(&browser.frame->heartbeat, 0);
    } else {
        browser.stop();
        finishBy = 0;
    }
    stats.report(GetTickCount64());
    if (probe) {
        char msg[100];
        sprintf_s(msg, "6Reels probe: %u uploads in %llu ms", counter, GetTickCount64()-started);
        vh.logLine(msg);
    }
    if (lastSeq || probe) {
        std::fill_n(pixels, Width * Height, 0xff000000u);
        for (int id : textures) if (id >= 0) vh.setTexturePixels(id, pixels, Width, Height);
    }
    lastSeq = token = heart = muted = 0;
    probe = false;
    request = None;
    if (notification) vh.showNotification(notification);
}
void failView(const char* reason, const char* advice = nullptr) {
    char message[160];
    sprintf_s(message, "6Reels: %s", advice ? advice : reason);
    closeView(reason, message);
}
void unload() {
    finishBy = 0;
    closeView("plugin unload");
    if (label > 0) vh.layerFree(label);
    if (screen > 0) vh.layerFree(screen);
}
void event(const char* name, const char* json, void*) {
    // ViceHook's event strings expire when the callback returns.
    if (!strcmp(name, "mission_started")) { interruption = "mission started"; return; }
    if (!strcmp(name, "player_died")) { interruption = "player died"; return; }
    if (!strcmp(name, "menu_opened")) { interruption = "menu opened"; return; }
    if (strcmp(name, "phone_select") != 0) return;
    unsigned focus, item;
    char home[6]{};
    if (sscanf_s(json, "{\"focused\":%u,\"item\":%u,\"home\":%5[a-z]", &focus, &item, home, 6u) != 3) return;
    if (item == launchFocused && focus == appId && strcmp(home, "true") == 0) {
        if (!owner) openRequested = true;
    } else if (item == hash("temp_exit_screen")) interruption = "phone back";
    else if (owner) interruption = "other phone selection";
}
void key(DWORD k, WORD, BYTE, BOOL, BOOL alt, BOOL held, BOOL released) {
    if (alt || held || released) return;
    if (k == VK_END) {
        if (owner) interruption = "End key";
        else probeRequested = true;
        return;
    }
    if (!owner) return;
    if (k == VK_ESCAPE || k == VK_BACK || k == 'R') interruption = "back key";
    if (probe) return;
    if (k == 'P') togglePerf = true;
    if (k == VK_DOWN || k == VK_GAMEPAD_DPAD_DOWN) request = Next;
    if (k == VK_UP || k == VK_GAMEPAD_DPAD_UP) request = Previous;
    if (k == 'M') request = Mute;
    if (k == 'L' && request == None)
        request = Like;
}

// Generate the diagnostic number in the texture itself, so a moving overlay
// can never hide a stalled texture upload.
void diagnostic() {
    constexpr unsigned glyphs[] = {0x7b6f,0x2492,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef,0x7bcf};
    std::fill_n(pixels, Width*Height, 0xff131421u);
    for (int y = 50; y < 860; y += 50)
        std::fill_n(pixels + y*Width + 32, Width-64, 0xff303243u);
    int top = 60 + abs(int(counter*8 % 1520) - 760);
    std::fill_n(pixels + top*Width, 14*Width, 0xffff548au);
    unsigned value = ++counter;
    for (int i=0; i<6; i++, value/=10)
        for (int b=0; b<15; ++b) if (glyphs[value%10] & (1u << (14-b)))
            for (int dy=0; dy<16; dy++)
                std::fill_n(pixels+(410+b/3*18+dy)*Width+412-i*72+b%3*18,16,0xffffffffu);
}
bool paint(bool video, bool compact = false) {
    if (video) {
        int w = compact ? StreamWidth : Width, h = compact ? StreamHeight : Height;
        int& id = textures[current ^= 1];
        if (id < 0) id = vh.createTextureFromPixels(pixels, w, h);
        else if (!vh.setTexturePixels(id, pixels, w, h)) return false;
        if (id < 0) return false;
    }
    screen = vh.layerBegin(screen);
    if (screen <= 0) return false;
    vh.drawRect(0,0,1,1,0x0d0e16ff);
    vh.drawRect(.04f,.018f,.012f,.02f,pink);
    vh.drawText(probe ? "6Reels" : "Instagram",.075f,.013f,.029f,white,0);
    if (video) vh.drawImage(textures[current],0,57.f/1024,1,910.f/1024,1);
    else text("Opening Reels...",.48f,.034f);
    if (probe) {
        vh.drawText("MOTION TEST",.96f,.019f,.019f,pink,2);
        text("End / R   Close",.96f,.022f);
    } else {
        if (perf.active && video) {
            vh.drawRect(.025f,.072f,.95f,.119f,0x10121cef);
            text(perf.rate,.08f,.026f);
            text(perf.timing,.115f,.026f);
            text(perf.resources,.15f,.026f);
        }
        const char* hearts[] = {"", "L  Like", "Heart on page", "Sending...", "Unconfirmed"};
        if (video && heart >= 0 && heart <= 4) vh.drawText(hearts[heart],.96f,.017f,.023f,pink,2);
        text(muted ? "Up / Down     M  Unmute     R  Back" : "Up / Down     M  Mute     R  Back",.961f,.021f);
    }
    vh.layerEnd();
    show(screen);
    return visible == screen;
}
void start(bool test, int32_t initialWheel, ULONGLONG now) {
    owner = vh.inputOwnerPush(self, "6Reels", VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE);
    if (!owner) return;
    probe = test;
    started = now;
    stats.reset(now);
    allowLike = now + 650;
    wheel = initialWheel;
    nextScroll = lastFrame = counter = 0;
    if (!paint(false)) { failView("phone display unavailable"); return; }
    if (!test && browser.process) {
        browser.stop();
        finishBy = 0;
    }
    if (!test) {
        if (!browser.launch(GetModuleHandleW(L"ViceHook.dll"))) failView("could not start 6ReelsHost.exe");
        else if (measure) perf.begin(browser, true);
    }
}
void pump(ULONGLONG now, int32_t position) {
    if (probe) {
        if (!counter || (now-started)*30 >= counter*1000ull) {
            diagnostic();
            if (!paint(true)) failView("texture upload failed");
        }
        return;
    }
    DWORD code = 0;
    if (!GetExitCodeProcess(browser.process, &code)) {
        failView("cannot check browser status");
        return;
    }
    if (code != STILL_ACTIVE) {
        char reason[64];
        sprintf_s(reason, "browser exit code %lu", code);
        switch (code) {
        case 20: failView(reason, "open 6ReelsHost.exe and click Enable viewing"); break;
        case 21: failView(reason, "profile busy. Finish desktop setup or close the other viewer"); break;
        case 22: failView(reason, "startup failed. Check WebView2 and profile permissions"); break;
        default: failView(reason); break;
        }
        return;
    }
    Frame& f = *browser.frame;
    InterlockedExchange64(&f.heartbeat, now);
    if (togglePerf) {
        measure = !measure;
        if (measure) perf.begin(browser, false);
        else perf.report(browser, vh.logLine, true);
    }
    if (abs(static_cast<long long>(position)-wheel) >= WHEEL_DELTA) {
        request = position < wheel ? Next : Previous;
        wheel = position;
    }
    if ((request == Next || request == Previous) && now >= nextScroll) {
        if (browser.send(request, token)) { nextScroll = now+350; allowLike = now+900; }
    } else if (request == Mute) {
        browser.send(request, token);
    } else if (request == Like && heart == Available && token) {
        if (now < allowLike || now-lastFrame >= 250 || !browser.send(Like, token))
            vh.showNotification("6Reels: wait for playback to settle");
        else {
            allowLike = now+1500;
            finishBy = now+3000;
            vh.logLine("6Reels: Like requested");
        }
    }
    if (!InterlockedCompareExchange(&f.busy, 1, 0)) {
        LONG state = f.state;
        bool fresh = (state == Playing || state == Compact) && f.sequence != lastSeq;
        LARGE_INTEGER begin{};
        PreviewStats sample{};
        LONG64 copied = 0;
        unsigned sent = 0;
        if (fresh) {
            QueryPerformanceCounter(&begin);
            memcpy(pixels, f.pixels, state == Compact ? StreamWidth*StreamHeight*sizeof(uint32_t) : sizeof pixels);
            if (perf.active) {
                copied = Performance::now();
                sample = f.preview;
                sent = unsigned(f.sequence) - unsigned(lastSeq);
            }
            lastSeq = f.sequence; lastFrame = now;
            token = f.token; heart = f.heart; muted = f.muted;
        }
        InterlockedExchange(&f.busy, 0);
        if (state == Blocked) { failView("viewing blocked", "check sign-in and enable viewing on desktop"); return; }
        if (state == Failed) { failView("playback unavailable"); return; }
        if (fresh && !paint(true, state == Compact)) { failView("texture upload failed"); return; }
        if (fresh) {
            if (perf.active) perf.upload(sample, sent, begin.QuadPart, copied, Performance::now());
            stats.record(begin, now);
        }
        if (state == Loading && token) {
            token = 0;
            if (!paint(false)) { failView("phone display unavailable"); return; }
        }
    } else if (perf.active) ++perf.w.busy;
    if ((!lastFrame && now-started > 25000) || (lastFrame && now-lastFrame > 5000))
        failView(lastFrame ? "playback timed out" : "startup timed out");
}
void tick() {
    if (!owner && browser.process && (GetTickCount64() >= finishBy ||
        WaitForSingleObject(browser.process, 0) != WAIT_TIMEOUT)) {
        browser.stop();
        finishBy = 0;
    }
    VhMouse mouse{sizeof(VhMouse)};
    bool inFront = vh.getMouseState(&mouse) != FALSE;
    bool phone = vh.phoneScreenOpen() != FALSE;
    bool focused = vh.phoneFocusedApp() == appId;
    if (!interruption) {
        if (!phone) interruption = "phone no longer visible";
        else if (!inFront) interruption = "game lost focus";
        else if (owner && !vh.inputOwnerIsTop(owner)) interruption = "another input owner";
        else if (owner && !probe && !focused) interruption = "phone tile changed";
    }
    if (interruption) {
        if (owner || visible) closeView(interruption);
    } else if (owner) {
        // Keep WASD, sprint, handbrake, analog sticks and triggers in the game.
        // ViceHook groups wheel interception with mouse buttons.
        for (int vk : {VK_UP, VK_DOWN, int('R'), VK_BACK, VK_ESCAPE, int('L'), int('M')})
            vh.blockGameKey(vk);
        if (!probe) vh.blockGameKey('P');
        pump(GetTickCount64(), mouse.wheel);
    } else if (vh.inputOwnerTop(nullptr,0) == 0) {
        if (probeRequested || (openRequested && focused)) start(probeRequested, mouse.wheel, GetTickCount64());
        else show(focused ? label : 0);
    } else if (visible) show(0);
    interruption = nullptr;
    openRequested = probeRequested = false;
    togglePerf = false;
    request = None;
}
void run() {
    HMODULE h = GetModuleHandleW(L"ViceHook.dll");
#define RESOLVE(fn) vh.fn = reinterpret_cast<decltype(vh.fn)>(GetProcAddress(h, #fn));
    REQUIRED(RESOLVE)
#define CHECK(fn) if (!vh.fn) { vh.logLine("6Reels requires ViceHook 0.28.1. Missing " #fn); \
        vh.showNotification("6Reels needs ViceHook 0.28.1 for phone support"); return; }
    REQUIRED(CHECK)
    vh.unloadHandlerRegister(self, unload);
    label = vh.layerBegin(0);
    if (label <= 0) return;
    vh.drawRect(.30f,.848f,.40f,.054f,0x161624ef);
    vh.drawRect(.30f,.848f,.01f,.054f,pink);
    text("Instagram",.86f,.026f);
    vh.layerEnd();
    vh.keyboardHandlerRegister(key);
    // Naming mission_started enables recurring game-thread heap scans even
    // with the phone closed. Listen passively and filter in event() instead.
    if (!vh.eventSubscribe(self,"*",event,nullptr)) { vh.logLine("6Reels: event subscription failed"); return; }
    vh.phoneFocusedApp();
    if (!vh.phoneAppAdd(appId, defaultIcon)) vh.showNotification("6Reels: tile unavailable. End tests phone motion");
    vh.logLine("6Reels ready. End on phone for motion test.");
    for (;;) {
        LONG64 before = perf.active ? Performance::now() : 0;
        tick();
        if (before && perf.active) {
            perf.tick(before);
            perf.report(browser, vh.logLine, false);
        }
        vh.scriptWait(0);
    }
}
}
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = module;
        HMODULE h = GetModuleHandleW(L"ViceHook.dll");
        if (!h) return TRUE;
        RESOLVE(scriptRegister) RESOLVE(scriptUnregister) RESOLVE(showNotification) RESOLVE(logLine)
        if (vh.scriptRegister && vh.scriptUnregister && vh.showNotification && vh.logLine)
            vh.scriptRegister(module, run);
    } else if (reason == DLL_PROCESS_DETACH && vh.scriptUnregister) {
        if (browser.job) CloseHandle(browser.job);
        vh.scriptUnregister(module);
    }
    return TRUE;
}
