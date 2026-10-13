// EditorImageCache.cpp
#include "EditorImageCache.h"
#ifdef EGG_EDITOR
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Editor/Editor.h"
#include "EGGEngine/ImGuiManager/ImGuiManager.h"
#include <d3d12.h>

std::unordered_map<std::string, ImTextureID> EditorImageCache::cache_;

ImTextureID EditorImageCache::GetOrLoad(const std::string& path)
{
    if (path.empty())
        return 0;

    auto it = cache_.find(path);
    if (it != cache_.end())
        return it->second;

    uint32_t handle = EGGEngine::TextureManager::Load(path);
    ID3D12Resource* resource = EGGEngine::TextureManager::GetInstance()->GetResource(handle);

    D3D12_RESOURCE_DESC desc = resource->GetDesc();

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = desc.Format;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = desc.MipLevels;

    ImTextureID texId = EGGEngine::Editor::GetInstance()->GetImGuiManager()->RegisterTexture(resource, srvDesc);

    cache_[path] = texId;
    return texId;
}
#endif