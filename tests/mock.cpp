#define VICEHOOK_BUILDING
#define WIN32_LEAN_AND_MEAN
#include "main.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

static void (*script)(), (*unload)();
static KeyboardHandler keys;
static std::map<std::string, VhEventHandler> handlers;
static uint32_t tile;
static char scenario[16];
static bool unmuteSent, rejected, sending, rejectCase, closeCase;
static bool focus = true, owned, phone = true, green, red, canLike, liked, muted;
static int layer, shown, texture, frames, lastId = -1, wheel;
static ULONGLONG since, begin;
static int step;
static int unique, baseline;
static unsigned lastSample;
static void check(bool valid, const char* message) {
    if (valid) return;
    printf("FAIL step %d: %s\n",step,message);
    fflush(stdout);
    ExitProcess(1);
}
VH_API void scriptRegister(HMODULE, void (*s)()) { script = s; }
VH_API void scriptUnregister(HMODULE) {}
static bool busyNotice;
static std::string lastClose;
VH_API void showNotification(const char* msg) {
    printf("Notice: %s\n",msg);
    if (strstr(msg,"profile busy")) busyNotice=true;
}
VH_API void logLine(const char* msg) {
    if (strstr(msg," closed after ")) lastClose = msg;
    puts(msg);
}
VH_API void unloadHandlerRegister(HMODULE, void (*s)()) { unload = s; }
VH_API void keyboardHandlerRegister(KeyboardHandler k) { keys = k; }
VH_API int eventSubscribe(HMODULE,const char* name,VhEventHandler cb,void*) {
    check(handlers.emplace(name,cb).second,"duplicate event subscription");
    return static_cast<int>(handlers.size());
}
static void emit(const char* name, const char* json = "{}") {
    auto it = handlers.find(name);
    if (it != handlers.end()) it->second(name,json,nullptr);
}
VH_API BOOL phoneAppAdd(uint32_t id,uint64_t) { check(!tile,"duplicate tile"); tile = id; return TRUE; }
VH_API uint32_t phoneFocusedApp() { return tile; }
VH_API BOOL phoneScreenOpen() { return phone; }
VH_API BOOL phoneScreenShow(int id) { shown = id; return TRUE; }
VH_API int layerBegin(int id) { canLike = liked = muted = rejected = sending = false; return id ? id : ++layer; }
VH_API void layerEnd() {}
VH_API void layerFree(int) {}
VH_API void drawText(const char* msg,float,float,float,uint32_t,int) {
    if (!strcmp(msg,"L  Like")) canLike=true;
    check(strcmp(msg,"Liked")!=0,"unverified account success");
    if (!strcmp(msg,"Heart on page")) liked=true;
    if (!strcmp(msg,"Unconfirmed")) rejected=true;
    if (!strcmp(msg,"Sending...")) sending=true;
    if (strstr(msg,"Unmute")) muted=true;
}
VH_API void drawRect(float,float,float,float,uint32_t) {}
VH_API void drawImage(int id,float,float,float,float,float) {
    check(id != lastId,"reused visible texture");
    lastId = id;
    ++frames;
}
VH_API BOOL setTexturePixels(int,const uint32_t* p,int w,int h) {
    check((w==512 && h==910) || (w==360 && h==640),"frame size");
    auto color = p[(h/2)*w+w/2];
    red = (color>>16&255)>150 && (color>>8&255)<100;
    green = (color>>8&255)>145 && (color>>16&255)<90;
    if (red || green) {
        // Center of the fixture's round blue sound control at 2/3 zoom.
        auto corner = p[(h-24)*w+w-24];
        check((corner&255)<150,"sound badge obscures video");
    }
    if (red) {
        // The fixture draws a moving white bar on this row. Only count
        // changed pictures, even when WebView2 returns duplicate previews.
        unsigned sample = 0;
        check(w==360,"full-size player upload");
        for (int x=0; x<w; ++x) if ((p[(h/8)*w+x] & 255)>180) sample += x;
        if (sample != lastSample) ++unique;
        lastSample = sample;
    }
    return TRUE;
}
VH_API int createTextureFromPixels(const uint32_t* p,int w,int h) {
    check(texture<2,"too many textures"); setTexturePixels(texture,p,w,h); return texture++;
}
VH_API int inputOwnerPush(HMODULE,const char*,uint32_t mask) {
    check(!(mask & VH_BLOCK_KEYBOARD),"WASD blocked by viewer");
    check(!owned && mask==(VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE),"wrong input block"); owned=true; return 7;
}
static bool arrows, likeKey, muteKey, backKey;
VH_API void blockGameKey(int k) {
    check(k!='W' && k!='A' && k!='S' && k!='D' && k!=VK_SPACE && k!=VK_SHIFT,"movement key blocked");
    if (k==VK_DOWN) arrows=true;
    if (k=='L') likeKey=true;
    if (k=='M') muteKey=true;
    if (k=='R') backKey=true;
}
VH_API BOOL inputOwnerPop(int id) { check(owned && id==7,"pop mismatch"); owned=false; return TRUE; }
VH_API BOOL inputOwnerIsTop(int) { return owned; }
VH_API int inputOwnerTop(char*,int) { return owned ? 7 : 0; }
VH_API BOOL getMouseState(VhMouse* m) { m->wheel=wheel; return focus; }

static void press(int key) {
    keys(key,1,0,0,0,0,0);
    keys(key,1,0,0,0,1,1);
}
static void advance() {
    printf("PASS %d, frames %d, %llu ms\n",step++,frames,GetTickCount64()-since);
    fflush(stdout); since = GetTickCount64();
}
VH_API void scriptWait(DWORD) {
    static const char* interrupts[] = {"mission_started","player_died","menu_opened"};
    static size_t interruptIndex;
    Sleep(12);
    auto ms = GetTickCount64()-since;
    check(ms<26000,"timeout");
    switch(step) {
    case 0:
        check(tile && shown==1 && !owned,"label"); press(VK_END); advance(); break;
    case 1:
        if (ms>450) {
            check(shown==2 && frames>=10 && owned,"probe"); press('R'); advance();
        } break;
    case 2:
        check(!owned && shown==0,"probe back"); press(VK_END); advance(); break;
    case 3:
        check(owned,"reopen"); focus=false; advance(); break;
    case 4: {
        check(!owned && !shown,"focus loss"); focus=true;
        char json[128]; sprintf_s(json,"{\"focused\":%u,\"item\":%u,\"home\":true}",tile,0xE15DE0A1u);
        keys(VK_GAMEPAD_A,1,0,0,0,0,0); emit("phone_select",json);
        if (rejectCase) emit("save_started");
        frames=0; advance(); break;
    }
    case 5:
        check(owned,"tile start"); keys(VK_GAMEPAD_A,1,0,0,0,1,0);
        if (canLike && red && frames>=12) {
            check(shown==2 && !muted,"player must start unmuted");
            if (!rejectCase) emit("save_started");
            press(VK_GAMEPAD_A); baseline=unique; advance();
        } break;
    case 6:
        check(owned && shown==2 && red,"autosave closed the first Reel");
        check(arrows && likeKey && muteKey && backKey,"viewer keys leaked");
        check(owned && !muted,"obsolete mute or back");
        if (ms>500 && ms<900) press(VK_RETURN);
        if (ms>1000 && ms<1400) press(VK_GAMEPAD_X);
        if (ms>1500 && ms<1900) press(VK_GAMEPAD_B);
        press('A');
        check(canLike && !liked,"steering or held A changed Like state");
        if (ms>=3000) {
            printf("Fixture motion: %.1f unique fps\n",(unique-baseline)*1000.0/ms);
            check(unique-baseline > 30,"video stalled");
            emit("save_done");
            keys(VK_GAMEPAD_A,1,0,0,0,1,1);
            press('L');
            advance();
        } break;
    case 7:
        check(!liked || (!rejectCase && ms>=2200),"premature heart confirmation");
        if (closeCase && sending && ms>250) { press('R'); advance(); }
        else if (rejectCase && rejected) { press('L'); advance(); }
        else if (liked && red) { press('M'); advance(); }
        break;
    case 8:
        if (closeCase || rejectCase) {
            if (closeCase) check(!owned && shown!=2,"back during Like");
            else check(rejected,"repeated rejected Like");
            if (ms>3100) { unload(); ExitProcess(0); }
        } else if (muted && liked) {
            press(VK_GAMEPAD_DPAD_DOWN); emit("save_started"); advance();
        }
        break;
    case 9:
        check(owned && shown==2,"autosave closed viewer during scroll");
        if (green && liked) { emit("save_done"); check(muted,"lost mute on scroll"); press('L'); advance(); } break;
    case 10:
        if (ms>500 && !unmuteSent) { press('M'); unmuteSent=true; }
        if (ms>1000 && !muted) { wheel+=120; advance(); } break;
    case 11:
        if (red && liked) { press(VK_DOWN); advance(); } break;
    case 12:
        if (green && liked) { press(VK_DOWN); advance(); } break;
    case 13:
        if (!owned) {
            check(shown==0 && !red && !green,"prompt cleanup");
            check(lastClose.find("(viewing blocked)")!=std::string::npos,"missing prompt close reason");
            advance();
        } break;
    case 14:
        press(VK_END); advance(); break;
    case 15:
        check(owned,"reopen after prompt"); emit(interrupts[interruptIndex]); advance(); break;
    case 16:
        check(!owned && shown==0,interrupts[interruptIndex]);
        press(VK_END);
        if (++interruptIndex < _countof(interrupts)) step = 15;
        else advance();
        break;
    case 17:
        check(owned,"before back"); press(VK_ESCAPE); advance();
        SetEnvironmentVariableW(L"SIXREELS_TEST_BUSY",L"1");
        break;
    case 18: {
        char json[128]; sprintf_s(json,"{\"focused\":%u,\"item\":%u,\"home\":true}",tile,0xE15DE0A1u);
        emit("phone_select",json); advance(); break;
    }
    case 19:
        if (owned) break;
        check(busyNotice && !shown,"profile conflict notice and cleanup");
        check(lastClose.find("(browser exit code 21)")!=std::string::npos,"missing host exit code");
        press(VK_F9); advance(); break;
    case 20:
        check(!owned,"F9 reserved for VODKA"); press(VK_END); advance(); break;
    case 21:
        check(owned,"before unload"); unload(); check(!owned && !shown,"unload"); advance();
        printf("PASS total %llu ms\n",GetTickCount64()-begin); fflush(stdout); ExitProcess(0);
    }
}
extern "C" __declspec(dllexport) void test() {
    GetEnvironmentVariableA("SIXREELS_CASE",scenario,sizeof scenario);
    rejectCase = !strcmp(scenario,"reject");
    closeCase = !strcmp(scenario,"close");
    begin = since = GetTickCount64();
    check(LoadLibraryW(L"shadow\\6Reels.asi") && script,"load"); script();
    check(false,"script returned unexpectedly");
}
