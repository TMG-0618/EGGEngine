// EditorImageCache.h
#pragma once
#ifdef _DEBUG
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