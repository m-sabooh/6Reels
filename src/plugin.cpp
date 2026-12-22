#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "main.h"
#include "channel.h"
#include <algorithm>
#include <cstring>

namespace {
HMODULE self;
#define REQUIRED(X) X(phoneAppAdd) X(phoneFocusedApp) X(phoneScreenOpen) X(phoneScreenShow) \
    X(layerBegin) X(layerEnd) X(layerFree) X(drawText) X(drawRect) X(drawImage) \
    X(createTextureFromPixels) X(setTexturePixels) X(inputOwnerPush) X(inputOwnerPop) \
    X(inputOwnerIsTop) X(inputOwnerTop) X(getMouseState) X(keyboardHandlerRegister) \
    X(eventSubscribe) X(unloadHandlerRegister) X(scriptWait)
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
int owner, label, screen, visible;
int textures[2] = {-1,-1}, current;
uint32_t pixels[Width * Height];
LONG lastSeq, token, heart, muted;
ULONGLONG started, lastFrame, allowLike, nextScroll;
bool openRequested, probeRequested, interrupted, probe;
Command request;
int32_t wheel;
unsigned counter;

void show(int layer) {
    if (visible == layer) return;
    if (vh.phoneScreenShow(layer)) visible = layer;
}
void text(const char* s, float y, float size, uint32_t color = white) {
    vh.drawText(s, .5f, y, size, color, 1);
}
void closeView(const char* reason = nullptr) {
    show(0);
    if (owner) vh.inputOwnerPop(owner);
    owner = 0;
    browser.stop();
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
    if (reason) vh.showNotification(reason);
}
void unload() {
    closeView();
    if (label > 0) vh.layerFree(label);
    if (screen > 0) vh.layerFree(screen);
}
void event(const char* name, const char* json, void*) {
    if (strcmp(name, "phone_select") != 0) { interrupted = true; return; }
    unsigned focus, item;
    char home[6]{};
    if (sscanf_s(json, "{\"focused\":%u,\"item\":%u,\"home\":%5[a-z]", &focus, &item, home, 6u) != 3) return;
    if (item == launchFocused && focus == appId && strcmp(home, "true") == 0) {
        if (!owner) openRequested = true;
    } else if (item == hash("temp_exit_screen") || owner) interrupted = true;
}
void key(DWORD k, WORD, BYTE, BOOL, BOOL alt, BOOL held, BOOL released) {
    if (alt || held || released) return;
    if (k == VK_END) {
        if (owner) interrupted = true;
        else probeRequested = true;
        return;
    }
    if (!owner) return;
    if (k == VK_ESCAPE || k == VK_BACK || k == VK_GAMEPAD_B) interrupted = true;
    if (probe) return;
    if (k == VK_DOWN || k == VK_GAMEPAD_DPAD_DOWN) request = Next;
    if (k == VK_UP || k == VK_GAMEPAD_DPAD_UP) request = Previous;
    if (k == 'M' || k == VK_GAMEPAD_X) request = Mute;
    if ((k == VK_RETURN || k == VK_GAMEPAD_A) && request == None && GetTickCount64() >= allowLike)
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
bool paint(bool video) {
    if (video) {
        int& id = textures[current ^= 1];
        if (id < 0) id = vh.createTextureFromPixels(pixels, Width, Height);
        else if (!vh.setTexturePixels(id, pixels, Width, Height)) return false;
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
        text("End / B   Close",.96f,.022f);
    } else {
        const char* hearts[] = {"", "A  Like", "Liked", "Checking...", "Unconfirmed"};
        if (video && heart >= 0 && heart <= 4) vh.drawText(hearts[heart],.96f,.017f,.023f,pink,2);
        text(muted ? "Up / Down     X  Unmute     B  Back" : "Up / Down     X  Mute     B  Back",.961f,.021f);
    }
    vh.layerEnd();
    show(screen);
    return visible == screen;
}
void start(bool test, int32_t initialWheel, ULONGLONG now) {
    owner = vh.inputOwnerPush(self, "6Reels", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE);
    if (!owner) return;
    probe = test;
    started = now;
    allowLike = now + 650;
    wheel = initialWheel;
    nextScroll = lastFrame = counter = 0;
    if (!paint(false)) { closeView("6Reels: phone display unavailable"); return; }
    if (!test && !browser.launch(GetModuleHandleW(L"ViceHook.dll"))) closeView("6Reels: could not start 6ReelsHost.exe");
}
void pump(ULONGLONG now, int32_t position) {
    if (probe) {
        if (!counter || (now-started)*30 >= counter*1000ull) {
            diagnostic();
            if (!paint(true)) closeView("6Reels: texture upload failed");
        }
        return;
    }
    DWORD code = 0;
    if (!GetExitCodeProcess(browser.process, &code)) {
        closeView("6Reels: cannot check browser status");
        return;
    }
    if (code != STILL_ACTIVE) {
        char message[96];
        sprintf_s(message, "6Reels: browser exited (code %lu)", code);
        vh.logLine(message);
        switch (code) {
        case 20: closeView("6Reels: open 6ReelsHost.exe and click Enable viewing"); break;
        case 21: closeView("6Reels: profile busy. Finish desktop setup or close the other viewer"); break;
        case 22: closeView("6Reels: startup failed. Check WebView2 and profile permissions"); break;
        default: closeView(message); break;
        }
        return;
    }
    Frame& f = *browser.frame;
    InterlockedExchange64(&f.heartbeat, now);
    if (abs(static_cast<long long>(position)-wheel) >= WHEEL_DELTA) {
        request = position < wheel ? Next : Previous;
        wheel = position;
    }
    if ((request == Next || request == Previous) && now >= nextScroll) {
        if (browser.send(request, token)) { nextScroll = now+350; allowLike = now+900; }
    } else if (request == Mute || (request == Like && heart == Available && token && now >= allowLike && now-lastFrame < 250)) {
        if (browser.send(request, token) && request == Like) allowLike = now+1500;
    }
    if (!InterlockedCompareExchange(&f.busy, 1, 0)) {
        LONG state = f.state;
        bool fresh = state == Playing && f.sequence != lastSeq;
        if (fresh) {
            memcpy(pixels, f.pixels, sizeof pixels);
            lastSeq = f.sequence; lastFrame = now;
            token = f.token; heart = f.heart; muted = f.muted;
        }
        InterlockedExchange(&f.busy, 0);
        if (state == Blocked) { closeView("6Reels: check sign-in and enable viewing on desktop"); return; }
        if (state == Failed) { closeView("6Reels: playback unavailable"); return; }
        if (fresh && !paint(true)) { closeView("6Reels: texture upload failed"); return; }
        if (state == Loading && token) {
            token = 0;
            if (!paint(false)) { closeView(); return; }
        }
    }
    if ((!lastFrame && now-started > 25000) || (lastFrame && now-lastFrame > 5000))
        closeView("6Reels: player timed out");
}
void tick() {
    VhMouse mouse{sizeof(VhMouse)};
    bool inFront = vh.getMouseState(&mouse) != FALSE;
    bool phone = vh.phoneScreenOpen() != FALSE;
    bool focused = vh.phoneFocusedApp() == appId;
    if (interrupted || !phone || !inFront || (owner && !vh.inputOwnerIsTop(owner)) || (owner && !probe && !focused)) {
        if (owner || visible) closeView();
    } else if (owner) {
        pump(GetTickCount64(), mouse.wheel);
    } else if (vh.inputOwnerTop(nullptr,0) == 0) {
        if (probeRequested || (openRequested && focused)) start(probeRequested, mouse.wheel, GetTickCount64());
        else show(focused ? label : 0);
    } else if (visible) show(0);
    interrupted = openRequested = probeRequested = false;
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
    for (auto e : {"phone_select","mission_started","player_died","menu_opened","save_started"})
        if (!vh.eventSubscribe(self,e,event,nullptr)) { vh.logLine("6Reels: event subscription failed"); return; }
    vh.phoneFocusedApp();
    if (!vh.phoneAppAdd(appId, defaultIcon)) vh.showNotification("6Reels: tile unavailable. End tests phone motion");
    vh.logLine("6Reels ready. End on phone for motion test.");
    for (;;) { tick(); vh.scriptWait(0); }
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
