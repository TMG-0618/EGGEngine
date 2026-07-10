#pragma once

#include <wrl.h>
#include <d3d12.h>
#include <string>

namespace EGGEngine
{

    class GraphicsPipeline
    {
    public:

        GraphicsPipeline() = default;
        ~GraphicsPipeline() = default;

        void Create(
            const std::wstring& vsPath,
            const std::wstring& psPath);

        ID3D12PipelineState* GetPipelineState() const
        {
            return pipelineState_.Get();
        }

        ID3D12RootSignature* GetRootSignature() const
        {
            return rootSignature_.Get();
        }

        void Finalize();

    private:

        void CreateRootSignature();
        void CreatePipelineState(
            const std::wstring& vsPath,
            const std::wstring& psPath);

    private:

        Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;
    };

}