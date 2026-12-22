#include <windows.h>
int main() {
    auto run = reinterpret_cast<void(*)()>(GetProcAddress(LoadLibraryW(L"ViceHook.dll"), "test"));
    if (!run) return 1;
    run();
}
