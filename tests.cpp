#include "profiles.h"
#include <iostream>
#include <system_error>

namespace {
void expect(bool ok) {
    if (!ok)
        throw std::runtime_error("Unexpected registry state");
}
struct Fixture {
    std::wstring path = L"Software\\AutoHDRTests-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                        std::to_wstring(GetTickCount64());
    HKEY key{};
    Fixture() {
        DWORD disposition{};
        expect(!RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key,
                                &disposition));
        expect(disposition == REG_CREATED_NEW_KEY);
    }
    ~Fixture() {
        RegCloseKey(key);
        RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
    }
    void put(const wchar_t *sub, const wchar_t *name, const wchar_t *value) {
        expect(!RegSetKeyValueW(key, sub, name, REG_SZ, value, DWORD((wcslen(value) + 1) * 2)));
    }
    std::wstring get(const wchar_t *sub, const wchar_t *name) {
        wchar_t data[512];
        DWORD n = sizeof(data);
        expect(!RegGetValueW(key, sub, name, RRF_RT_REG_SZ, nullptr, data, &n));
        return data;
    }
};
} // namespace
int main() try {
    Fixture f;
    Profiles store(f.key);
    constexpr auto game = L"Games\\Café.test.EXE";
    constexpr auto d3d = L"Software\\Microsoft\\Direct3D\\Café.test";
    constexpr auto gpu = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
    expect(store.games().empty());
    store.apply(game, {});
    expect(store.games().size() == 1 && !store.intensity(game));
    expect(f.get(d3d, L"D3DBehaviors") == L"BufferUpgradeOverride=1;BufferUpgradeEnable10Bit=1");
    store.remove(L"Café.test.EXE");
    expect(store.games().empty());
    f.put(gpu, game, L"GpuPreference=2;AutoHDRStrength=50;");
    for (int n : {0, 100, 57}) {
        store.apply(game, n);
        auto list = store.games();
        expect(list.size() == 1 && list.front().path == game && list.front().intensity == n);
    }
    expect(f.get(gpu, game) == L"GpuPreference=2;AutoHDRStrength=57;AppStatus=1;AutoHDREnable=2097;");
    store.apply(L"Other\\Café.test.exe", 10);
    expect(store.games().front().path.empty());
    f.put(d3d, L"D3DBehaviors", L"Extra=3;BufferUpgradeOverride=1");
    store.apply(game, {});
    store.remove(L"Café.test.exe");
    expect(f.get(d3d, L"D3DBehaviors") == L"Extra=3" && store.intensity(game) == 57);
    expect(store.games().empty());
    for (int n : {-1, 101}) {
        try {
            store.apply(game, n);
            expect(false);
        } catch (const std::system_error &) {
        }
    }
    DWORD bad = 1;
    expect(!RegSetKeyValueW(f.key, gpu, game, REG_DWORD, &bad, sizeof bad));
    try {
        store.apply(game, 25);
        expect(false);
    } catch (const std::system_error &) {
    }
    expect(f.get(d3d, L"D3DBehaviors") == L"Extra=3");
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what();
    return 1;
}
