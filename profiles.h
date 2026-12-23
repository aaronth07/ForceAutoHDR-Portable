#pragma once
#include <windows.h>
#include <optional>
#include <string>
#include <vector>

struct Game {
    std::wstring name;
    std::wstring path;
    std::optional<int> intensity;
};

class Profiles {
    HKEY root;

  public:
    explicit Profiles(HKEY user) : root(user) {}
    std::vector<Game> games() const;
    std::optional<int> intensity(const std::wstring &path) const;
    void apply(const std::wstring &path, std::optional<int> level) const;
    void remove(const std::wstring &executable) const;
};
