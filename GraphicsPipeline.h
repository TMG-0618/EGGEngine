#pragma once
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dxcapi.h>
#include <wrl.h>
#include <string>

class GraphicsPipeline {
public:
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    // 初期化（Deviceが必要）
    void Initialize(ID3D12Device* device);

    // ゲッター
    ID3D12RootSignature* GetRootSignature() const { return rootSignature_.Get(); }
    ID3D12PipelineState* GetPipelineState() const { return pipelineState_.Get(); }

private:
    // シェーダーコンパイル用関数（以前のCompileShaderをここに移動）
    IDxcBlob* CompileShader(
        const std::wstring& filePath,
        const wchar_t* profile,
        IDxcUtils* dxcUtils,
        IDxcCompiler3* dxcCompiler,
        IDxcIncludeHandler* includeHandler
    );

    void CreateRootSignature(ID3D12Device* device);
    void CreatePipelineState(ID3D12Device* device);

private:
    ComPtr<ID3D12RootSignature> rootSignature_;
    ComPtr<ID3D12PipelineState> pipelineState_;

    // Shader関連（初期化時のみ使うのでメンバ変数にしなくても良いですが、一応保持）
    ComPtr<IDxcBlob> vertexShaderBlob_;
    ComPtr<IDxcBlob> pixelShaderBlob_;
};