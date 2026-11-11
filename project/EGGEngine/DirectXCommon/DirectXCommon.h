#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <wrl.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dxgidebug.h>
#include <DXCAPI.H>
#include "Descriptor/DescriptorManager.h"
#include "Descriptor/SRVManager.h"
#include "Descriptor/RTVManager.h"
#include"RootSignatureBuilder/RootSignatureBuilder.h"
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "dxcompiler.lib")

// DirectXTex の型は参照でしか使わないので前方宣言にする(DirectXTex.h / d3dx12.h はとても大きいため、
// これをインクルードする全ファイルのコンパイルが遅くなる。必要な .cpp で直接インクルードする)
namespace DirectX {
	struct TexMetadata;
	class ScratchImage;
}

class WindowApp;

struct PipelineSet
{
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState;
};

/// <summary>
/// DirectX12 の初期化・基本描画管理クラス
/// デバイス / コマンドキュー / スワップチェーン / ヒープ / フェンスをまとめる
/// </summary>
class DirectXCommon {
public:
	/// <summary>唯一のインスタンスを返す</summary>
	static DirectXCommon* GetInstance() {
		static DirectXCommon instance;
		return &instance;
	}

	// コピー・ムーブ禁止
	DirectXCommon(const DirectXCommon&) = delete;
	DirectXCommon& operator=(const DirectXCommon&) = delete;
	DirectXCommon(DirectXCommon&&) = delete;
	DirectXCommon& operator=(DirectXCommon&&) = delete;

	/// <summary>DirectX全体を初期化する</summary>
	void Initialize(WindowApp* window);

	/// <summary>終了処理</summary>
	void Finalize();

	/// -----------------------------------------------
	/// フレーム描画 制御
	/// -----------------------------------------------

	/// <summary>フレーム描画開始 (バリア, クリア, Viewport/Scissor セット)</summary>
	void PreDraw();

	void Resize(uint32_t width, uint32_t height);

	/// <summary>フレーム描画終了 (ImGui描画, バリア, Present, Fence待機)</summary>
	void PostDraw();

	/// -----------------------------------------------
	/// リソース生成ユーティリティ
	/// -----------------------------------------------

	/// <summary>GPUバッファリソースを作成する (小さいバッファは、返された物を使い直す : RecycleBuffer)</summary>
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(size_t sizeInBytes);

	/// <summary>
	/// 使い終わった小さいバッファ (オブジェクトごとの定数バッファなど) を返す。resource は空になる。
	/// GPU が使い終わった次のフレームから、同じ大きさの CreateBufferResource で使い直す
	/// (弾・エフェクトのように、出して消すのをくり返す物で CreateCommittedResource を毎回呼ばないため)。
	/// 他にも持ち主がいる (参照が 2 つ以上) ときや、終了処理の後は、ふつうに手放すだけ
	/// </summary>
	static void RecycleBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& resource);

	/// <summary>ディスクリプタヒープを作成する</summary>
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> CreateDescriptorHeap(
		D3D12_DESCRIPTOR_HEAP_TYPE heapType, UINT numDescriptors, bool shaderVisible);

	/// <summary>テクスチャファイルを読み込む</summary>
	DirectX::ScratchImage LoadTexture(const std::string& filePath, bool srgb = true);

	/// <summary>テクスチャリソースを作成する</summary>
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(const DirectX::TexMetadata& metadata);

	/// <summary>テクスチャデータをGPUにアップロードする (戻り値は中間リソース: 解放しないこと)</summary>
	[[nodiscard]]
	Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(
		const Microsoft::WRL::ComPtr<ID3D12Resource>& texture,
		const DirectX::ScratchImage& mipImages);

	/// <summary>深度ステンシルテクスチャリソースを作成する</summary>
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateDepthStencilTextureResource(int32_t width, int32_t height);

	/// <summary>SRVヒープ上の指定インデックスにテクスチャSRVを作成し、GPUハンドルを返す</summary>
	D3D12_GPU_DESCRIPTOR_HANDLE CreateTextureSRV(
		const Microsoft::WRL::ComPtr<ID3D12Resource>& textureResource,
		const DirectX::TexMetadata& metadata);

	/// <summary>
	/// CreateTextureSRV() で確保した SRV スロットを返却する(次の CreateTextureSRV で再利用される)。
	/// 作り直しが多いテクスチャ(UI の文字など)でヒープを使い切らないために使う。
	/// ※すぐには返さず、このフレームの GPU の処理が終わったとき(PostDraw)に返す。
	///   フレームの途中で返すと、このフレームで記録済みの描画がまだその番号を使っているのに、
	///   途中で読み込んだ別のテクスチャ(アップロード中 = COPY_DEST)が同じ番号に入り、
	///   ExecuteCommandsImmediately で一緒に実行されて GPU-BASED VALIDATION のエラーになる
	/// </summary>
	void FreeTextureSRV(D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle);
	/// <summary>
	/// リソースを、このフレームの GPU の処理が終わるまで生かしておいてから解放する(PostDraw で解放)。
	/// 記録済みの描画が使っているテクスチャを、フレームの途中で消さないために使う
	/// </summary>
	void ReleaseResourceLater(Microsoft::WRL::ComPtr<ID3D12Resource> resource);

	/// <summary>HLSLシェーダをコンパイルする</summary>
	Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(
		const std::wstring& filePath, const wchar_t* profile);

	/// <summary>
	/// コマンドリストを即時キックしてGPU完了を待つ。
	/// テクスチャアップロードなど、初期化時のコマンドを確実にGPUに実行させるために使う。
	/// 呼び出し後、コマンドリストは自動的にリセットされる。
	/// </summary>
	void ExecuteCommandsImmediately();

	/// -----------------------------------------------
	/// ディスクリプタハンドル取得
	/// -----------------------------------------------
	D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(
		ID3D12DescriptorHeap* heap,
		uint32_t descriptorSize, uint32_t index);

	D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(
		ID3D12DescriptorHeap* heap,
		uint32_t descriptorSize, uint32_t index);

	/// -----------------------------------------------
	/// ゲッター
	/// -----------------------------------------------
	Microsoft::WRL::ComPtr<ID3D12Device>              GetDevice()                          const { return device_; }
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> GetCommandList()                     const { return commandList_; }
	ID3D12DescriptorHeap* GetSRVHeap() const;
	/// <summary>
	/// SRV ヒープの空き番号の管理。テクスチャ管理 (CreateTextureSRV / AllocateSRV) と ImGui (フォント・RegisterTexture) が共有する
	/// </summary>
	SRVManager& GetSRVManager() { return srvManager_; }
	/// <summary>
	/// 描画したフレームの数 (PostDraw で GPU の処理を待った後に 1 増える)。
	/// 1 フレームの中で使い回す定数バッファを、次のフレームで使い直してよいかの判定に使う
	/// </summary>
	uint64_t GetFrameCount() const { return frameCount_; }
	ID3D12DescriptorHeap* GetRTVHeap() const;
	ID3D12DescriptorHeap* GetDSVHeap() const;
	Microsoft::WRL::ComPtr<IDXGISwapChain4>           GetSwapChain()                       const { return swapChain_; }
	Microsoft::WRL::ComPtr<ID3D12Resource>            GetSwapChainResource(uint32_t index) const { return swapChainResources_[index]; }
	D3D12_CPU_DESCRIPTOR_HANDLE                       GetRTVHandle(uint32_t index)          const { return rtvHandles_[index]; }
	uint32_t GetDescriptorSizeSRV() const { return descriptorManager_.GetSRVDescriptorSize(); }
	uint32_t GetDescriptorSizeRTV() const { return descriptorManager_.GetRTVDescriptorSize(); }
	uint32_t GetDescriptorSizeDSV() const { return descriptorManager_.GetDSVDescriptorSize(); }
	uint32_t GetBackBufferWidth()  const { return swapChainDesc_.Width; }
	uint32_t GetBackBufferHeight() const { return swapChainDesc_.Height; }
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> GetCommandQueue() const { return commandQueue_; }
	HWND GetHwnd() const;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> GetLinePipelineState() const { return linePipelineState_; }
	/// <summary>太線用。LinePipeline と同じ設定で、トポロジだけ三角形 (線を細長い四角形として描く。LineRenderer が使用)</summary>
	Microsoft::WRL::ComPtr<ID3D12PipelineState> GetThickLinePipelineState() const { return thickLinePipelineState_; }

	const PipelineSet& GetObject3DPipeline() const { return object3DPipeline_; }
	const PipelineSet& GetParticlePipeline() const { return particlePipeline_; }
	/// <summary>パーティクルを、ポストプロセスの HDR の描画先 (RGBA16F) に描く PSO (ルートシグネチャは GetParticlePipeline と同じ)</summary>
	ID3D12PipelineState* GetParticleHDRPipelineState() const { return particleHDRPipelineState_.Get(); }
	/// <summary>パーティクルを通常の半透明で描く版 (加算ではない。暗い色の煙など)。ルートシグネチャは GetParticlePipeline と同じ</summary>
	const PipelineSet& GetParticleAlphaPipeline() const { return particleAlphaPipeline_; }
	/// <summary>通常の半透明の版を、ポストプロセスの HDR の描画先 (RGBA16F) に描く PSO</summary>
	ID3D12PipelineState* GetParticleAlphaHDRPipelineState() const { return particleAlphaHDRPipelineState_.Get(); }
	const PipelineSet& GetLinePipeline() const { return linePipeline_; }
	
	/// <summary>
	/// RTV ヒープから次の空きスロットの CPU ハンドルを返す。
	/// PostEffect のオフスクリーン RTV 登録に使う。
	/// </summary>
	D3D12_CPU_DESCRIPTOR_HANDLE AllocateRTV();

	/// <summary>
	/// SRV ヒープに Texture2D の SRV を作成し、GPU ハンドルを返す。
	/// PostEffect のオフスクリーン SRV 登録に使う。
	/// </summary>
	D3D12_GPU_DESCRIPTOR_HANDLE AllocateSRV(
		const Microsoft::WRL::ComPtr<ID3D12Resource>& resource,
		DXGI_FORMAT format);

	/// <summary>DSV ヒープ先頭の CPU ハンドルを返す（PostEffect が深度バッファを共用するため）</summary>
	D3D12_CPU_DESCRIPTOR_HANDLE GetDSVHandle() const;
	/// <summary>深度バッファ (状態はいつも DEPTH_WRITE。型なしの R24G8 なので、R24_UNORM_X8 の SRV で読める。大きさを変えると作り直す)</summary>
	ID3D12Resource* GetDepthStencilResource() const { return depthStencilResource_.Get(); }


	// リークチェッカー (デストラクタで動作)
	struct LeakChecker {
		~LeakChecker();
	};

	D3D12_CPU_DESCRIPTOR_HANDLE                rtvHandles_[2] = {};
private:
	/// <summary>シングルトンのためコンストラクタを非公開にする</summary>
	DirectXCommon() = default;
	~DirectXCommon() = default;

	void SetNameResource();

	void InitializeDevice();
	void InitializeCommand();
	void InitializeFence();
	void InitializeDXC();
	void InitializeSwapChain();
	void InitializeDescriptorHeaps();
	void InitializeRenderTargetViews();
	void InitializeDepthStencil();
	void InitializePipeline();
	void WaitForGPU();
	void InitializeLinePipeline();
	void InitializeParticlePipeline();

	static std::wstring ConvertString(const std::string& str);
	static std::string  ConvertString(const std::wstring& str);
	static void         Log(const std::string& message);

	// ウィンドウへの参照
	WindowApp* window_ = nullptr;

	// D3D12コアオブジェクト
	Microsoft::WRL::ComPtr<IDXGIFactory7>             dxgiFactory_;
	Microsoft::WRL::ComPtr<ID3D12Device>              device_;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue>        commandQueue_;
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator>    commandAllocator_;
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_;

	// スワップチェーン
	Microsoft::WRL::ComPtr<IDXGISwapChain4>    swapChain_;
	Microsoft::WRL::ComPtr<ID3D12Resource>     swapChainResources_[2];
	DXGI_SWAP_CHAIN_DESC1                      swapChainDesc_ = {};

	// フェンス
	Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
	HANDLE                              fenceEvent_ = nullptr;
	uint32_t                            fenceValue_ = 0;
	uint64_t                            frameCount_ = 0;   // GetFrameCount

	// フレームの GPU の処理が終わってから返す / 解放するもの(FreeTextureSRV / ReleaseResourceLater)
	std::vector<uint32_t>                                pendingSrvFrees_;
	std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>>  pendingReleases_;
	bool                                                 pendingFreesClosed_ = false;	// Finalize の後はためずに、すぐ返す / 解放する
	void FlushPendingFrees();

	// 使い直す小さいバッファ (RecycleBuffer)。大きさ (バイト) ごと。frame = 返されたフレーム
	struct RecycledBuffer {
		Microsoft::WRL::ComPtr<ID3D12Resource> resource;
		uint64_t frame = 0;
	};
	static constexpr uint64_t kRecycleMaxBytes = 4096;		// これより大きいバッファは使い直さない
	static constexpr size_t kRecycleMaxPerSize = 4096;		// 1 つの大きさでためておく数の上限
	std::unordered_map<uint64_t, std::deque<RecycledBuffer>> recycledBuffers_;
	std::mutex recycleMutex_;
	bool recycleClosed_ = false;

	// DXC
	Microsoft::WRL::ComPtr<IDxcUtils>         dxcUtils_;
	Microsoft::WRL::ComPtr<IDxcCompiler3>     dxcCompiler_;
	Microsoft::WRL::ComPtr<IDxcIncludeHandler> includeHandler_;

	// 深度ステンシル
	Microsoft::WRL::ComPtr<ID3D12Resource> depthStencilResource_;

	// RTVフォーマット (ImGui初期化用に保持)
	DXGI_FORMAT rtvFormat_ = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

	DescriptorManager descriptorManager_;
	SRVManager        srvManager_;
	RTVManager        rtvManager_;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> linePipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> thickLinePipelineState_;

	PipelineSet object3DPipeline_;
	PipelineSet particlePipeline_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> particleHDRPipelineState_;
	PipelineSet particleAlphaPipeline_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> particleAlphaHDRPipelineState_;
	PipelineSet linePipeline_;
};