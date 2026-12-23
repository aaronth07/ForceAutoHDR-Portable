#include "profiles.h"
#include <ktmw32.h>
#include <algorithm>

#include <system_error>
#include <string_view>

namespace {
using std::wstring;
using std::wstring_view;
constexpr auto direct3d = L"Software\\Microsoft\\Direct3D";
constexpr auto gpu = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
constexpr auto flags = L"D3DBehaviors";

void check(LSTATUS status) {
    if (status)
        throw std::system_error(status, std::system_category());
}

struct Transaction {
    HANDLE handle = CreateTransaction(nullptr, nullptr, 0, 0, 0, 0, nullptr);
    Transaction(const Transaction &) = delete;
    Transaction() {
        if (handle == INVALID_HANDLE_VALUE)
            check(GetLastError());
    }
    ~Transaction() { CloseHandle(handle); }
    void finish() {
        if (!CommitTransaction(handle))
            check(GetLastError());
    }
};

struct Key {
    HKEY key = nullptr;
    Key(HKEY base, const wchar_t *path, HANDLE tx = nullptr, bool create = false) {
        LSTATUS result;
        if (create)
            result = RegCreateKeyTransactedW(base, path, 0, nullptr, 0, KEY_READ | KEY_SET_VALUE, nullptr,
                                             &key, nullptr, tx, nullptr);
        else if (tx)
            result = RegOpenKeyTransactedW(base, path, 0, KEY_READ | KEY_SET_VALUE, &key, tx, nullptr);
        else
            result = RegOpenKeyExW(base, path, 0, KEY_READ, &key);
        if (create || result != ERROR_FILE_NOT_FOUND)
            check(result);
    }
    Key(const Key &) = delete;
    ~Key() {
        if (key)
            RegCloseKey(key);
    }
    wstring read(const wchar_t *name, bool listing = false) const {
        if (!key)
            return {};
        DWORD bytes = 0;
        auto status = RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, nullptr, &bytes);
        if (status == ERROR_FILE_NOT_FOUND || (listing && status == ERROR_UNSUPPORTED_TYPE))
            return {};
        check(status);
        wstring value(bytes / sizeof(wchar_t) + 1, 0);
        bytes += sizeof(wchar_t);
        check(RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, value.data(), &bytes));
        value.resize(wcslen(value.c_str()));
        return value;
    }
    void write(const wchar_t *name, const wstring &value) {
        check(RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE *>(value.c_str()),
                             DWORD((value.size() + 1) * sizeof(wchar_t))));
    }
    void erase(const wchar_t *name) { check(RegDeleteValueW(key, name)); }
};

bool same(const wstring &a, const wstring &b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}

wstring filename(const wstring &path) {
    return path.substr(path.find_last_of(L"\\/") + 1);
}
wstring stem(const wstring &name) {
    if (name.size() <= 4 || !same(name.substr(name.size() - 4), L".exe") || filename(name) != name)
        check(ERROR_INVALID_NAME);
    return name.substr(0, name.size() - 4);
}

// Edit individual fields so Windows and driver preferences survive updates.
struct Fields {
    std::vector<wstring> items;
    explicit Fields(wstring_view input) {
        while (!input.empty()) {
            auto end = input.find(L';');
            if (end)
                items.emplace_back(input.substr(0, end));
            if (end == input.npos)
                break;
            input.remove_prefix(end + 1);
        }
    }
    wstring get(const wstring &key) const {
        for (auto &item : items) {
            auto eq = item.find(L'=');
            if (eq != item.npos && same(item.substr(0, eq), key))
                return item.substr(eq + 1);
        }
        return {};
    }
    void set(const wstring &key, const wstring &value = {}) {
        std::erase_if(items, [&](const auto &item) { return same(item.substr(0, item.find(L'=')), key); });
        if (!value.empty())
            items.push_back(key + L"=" + value);
    }
    wstring join(bool trailing = false) const {
        wstring out;
        for (auto &item : items) {
            if (!out.empty())
                out += L';';
            out += item;
        }
        if (trailing && !out.empty())
            out += L';';
        return out;
    }
    std::optional<int> level() const {
        auto v = get(L"AutoHDRStrength");
        if (v.empty() || v.size() > 3 || v.find_first_not_of(L"0123456789") != v.npos)
            return {};
        int n = std::stoi(v);
        if (n <= 100)
            return n;
        return {};
    }
};

bool matches(const Key &profile, const wstring &name) {
    return same(profile.read(L"Name", true), name) &&
           Fields(profile.read(flags, true)).get(L"BufferUpgradeOverride") == L"1";
}
} // namespace

std::optional<int> Profiles::intensity(const wstring &path) const {
    return Fields(Key(root, gpu).read(path.c_str())).level();
}

std::vector<Game> Profiles::games() const {
    std::vector<Game> result;
    Key parent(root, direct3d);
    if (!parent.key)
        return result;
    for (DWORD i = 0;; ++i) {
        wchar_t id[256];
        DWORD count = 256;
        auto status = RegEnumKeyExW(parent.key, i, id, &count, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS)
            break;
        check(status);
        Key profile(parent.key, id);
        wstring name = wstring(id) + L".exe";
        if (matches(profile, name))
            result.push_back({profile.read(L"Name"), {}, {}});
    }
    if (result.empty())
        return result;
    Key preferences(root, gpu);
    if (!preferences.key)
        return result;
    // The override matches a filename. Intensity applies to one full path.
    std::vector<wchar_t> path(16384);
    for (DWORD i = 0;; ++i) {
        DWORD count = DWORD(path.size());
        auto status =
            RegEnumValueW(preferences.key, i, path.data(), &count, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS)
            break;
        check(status);
        auto name = filename(path.data());
        for (auto &game : result) {
            if (!same(game.name, name))
                continue;
            if (game.path.empty()) {
                game.path = path.data();
                game.intensity = Fields(preferences.read(path.data(), true)).level();
            } else {
                game.path = L"*";
                game.intensity.reset();
            }
        }
    }
    for (auto &game : result)
        if (game.path == L"*")
            game.path.clear();
    return result;
}

void Profiles::apply(const wstring &path, std::optional<int> level) const {
    if (level && (*level < 0 || *level > 100))
        check(ERROR_INVALID_PARAMETER);
    auto name = filename(path);
    auto id = wstring(direct3d) + L"\\" + stem(name);
    Transaction tx;
    Key profile(root, id.c_str(), tx.handle, true);
    auto current = profile.read(L"Name");
    if (!current.empty() && !same(current, name))
        check(ERROR_ALREADY_EXISTS);
    Fields behavior(profile.read(flags));
    behavior.set(L"BufferUpgradeOverride", L"1");
    behavior.set(L"BufferUpgradeEnable10Bit", L"1");
    profile.write(L"Name", name);
    profile.write(flags, behavior.join());
    if (level) {
        Key prefs(root, gpu, tx.handle, true);
        Fields settings(prefs.read(path.c_str()));
        settings.set(L"AutoHDRStrength", std::to_wstring(*level));
        settings.set(L"AppStatus", L"1");
        settings.set(L"AutoHDREnable", L"2097");
        prefs.write(path.c_str(), settings.join(true));
    }
    tx.finish();
}

void Profiles::remove(const wstring &name) const {
    auto id = wstring(direct3d) + L"\\" + stem(name);
    Transaction tx;
    Key profile(root, id.c_str(), tx.handle);
    if (!matches(profile, name))
        check(ERROR_NOT_FOUND);
    Fields behavior(profile.read(flags));
    behavior.set(L"BufferUpgradeOverride");
    if (behavior.get(L"BufferUpgradeEnable10Bit") == L"1")
        behavior.set(L"BufferUpgradeEnable10Bit");
    if (!behavior.items.empty())
        profile.write(flags, behavior.join());
    else {
        profile.erase(flags);
        DWORD children = 0, values = 0;
        check(RegQueryInfoKeyW(profile.key, nullptr, nullptr, nullptr, &children, nullptr, nullptr, &values,
                               nullptr, nullptr, nullptr, nullptr));
        if (!children && values == 1)
            check(RegDeleteKeyTransactedW(root, id.c_str(), 0, 0, tx.handle, nullptr));
    }
    tx.finish();
}
