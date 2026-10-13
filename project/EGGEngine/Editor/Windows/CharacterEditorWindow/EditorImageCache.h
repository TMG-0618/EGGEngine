// EditorImageCache.h
#pragma once
#ifdef EGG_EDITOR
#include <string>
#include <unordered_map>
#include "externals/imgui/imgui.h"

class EditorImageCache
{
public:
    static ImTextureID GetOrLoad(const std::string& path);

private:
    static std::unordered_map<std::string, ImTextureID> cache_;
};
#endif