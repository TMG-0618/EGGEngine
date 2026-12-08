#include "DirectXCommon.h"
#include "DirectXTex.h"
#include "d3dx12.h"
#include "EGGEngine/WindowApp/WindowApp.h"
#include "EGGEngine/Core/BootSplash.h"
#include <cassert>
#include <cwctype>
#include <format>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_dx12.h"
#include "externals/imgui/imgui_impl_win32.h"
#endif

// ============================================================
// リークチェッカー
// ============================================================
DirectXCommon::LeakChecker::~LeakChecker() {
	Microsoft::WRL::ComPtr<IDXGIDebug1> debug;
	if (SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&debug)))) {
		debug->ReportLiveObjects(DXGI_DEBUG_ALL, DXGI_DEBUG_RLO_ALL);
		debug->ReportLiveObjects(DXGI_DEBUG_APP, DXGI_DEBUG_RLO_ALL);
		debug->ReportLiveObjects(DXGI_DEBUG_D3D12, DXGI_DEBUG_RLO_ALL);
	}
}

// ============================================================
// 初期化
// ============================================================
namespace {
	// Initialize 〜 Finalize の間だけ true (プログラムの終わりに static の物が壊れる順番に関係なく、安全に判断するため)
	bool gRecycleOpen = false;
}

void DirectXCommon::Initialize(WindowApp* window) {
	assert(window);
	gRecycleOpen = true;
	window_ = window;

	InitializeDevice();
	InitializeCommand();
	InitializeFence();
	InitializeDXC();
	InitializeSwapChain();
	InitializeDescriptorHeaps();
	InitializeRenderTargetViews();
	InitializeDepthStencil();
	InitializePipeline();
	InitializeLinePipeline();
	InitializeParticlePipeline();
}

void DirectXCommon::SetNameResource() {
	swapChainResources_[0]->SetName(L"SwapChainResource0");
	swapChainResources_[1]->SetName(L"SwapChainResource1");
	depthStencilResource_->SetName(L"DepthStencilResource");
}

void DirectXCommon::Finalize() {

	// GPU完了を待ってから解放
	WaitForGPU();
	// 返すのを待っていた SRV スロット・リソースを、デバイスより先に解放する(残すと終了時に解放漏れとして出る)。
	// これより後に解放されるテクスチャは、ためずにすぐ解放する
	FlushPendingFrees();
	pendingFreesClosed_ = true;
	{
		std::lock_guard<std::mutex> lock(recycleMutex_);
		recycleClosed_ = true;
		gRecycleOpen = false;
		recycledBuffers_.clear();
	}
	CloseHandle(fenceEvent_);
	fenceEvent_ = nullptr;

	// パイプライン
	object3DPipeline_.pipelineState.Reset();
	object3DPipeline_.rootSignature.Reset();
	particlePipeline_.pipelineState.Reset();
	particleHDRPipelineState_.Reset();
	particleAlphaPipeline_.pipelineState.Reset();
	particleAlphaPipeline_.rootSignature.Reset();
	particleAlphaHDRPipelineState_.Reset();
	particlePipeline_.rootSignature.Reset();
	linePipelineState_.Reset();
	thickLinePipelineState_.Reset();

	// 深度ステンシル
	depthStencilResource_.Reset();

	// スワップチェーン (先にバッファを手放す)
	swapChainResources_[0].Reset();
	swapChainResources_[1].Reset();
	swapChain_.Reset();

	// ディスクリプタヒープ
	descriptorManager_.Finalize();

	// DXC
	includeHandler_.Reset();
	dxcCompiler_.Reset();
	dxcUtils_.Reset();

	// フェンス
	fence_.Reset();

	// コマンド系
	commandList_.Reset();
	commandAllocator_.Reset();
	commandQueue_.Reset();

	// デバイス・ファクトリ（最後）
	device_.Reset();
	dxgiFactory_.Reset();
}

// ============================================================
// フレーム描画制御
// ============================================================
void DirectXCommon::PreDraw()
{
	UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
	barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	commandList_->ResourceBarrier(1, &barrier);

	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = GetDSVHandle();

	commandList_->OMSetRenderTargets(
		1,
		&rtvHandles_[backBufferIndex],
		false,
		&dsvHandle);

	float clearColor[] = { 0.1f,0.25f,0.5f,1.0f };

	commandList_->ClearRenderTargetView(
		rtvHandles_[backBufferIndex],
		clearColor,
		0,
		nullptr);

	commandList_->ClearDepthStencilView(
		dsvHandle,
		D3D12_CLEAR_FLAG_DEPTH,
		1.0f,
		0,
		0,
		nullptr);

	commandList_->ClearDepthStencilView(
		dsvHandle,
		D3D12_CLEAR_FLAG_STENCIL,
		0,
		0,
		0,
		nullptr);

	ID3D12DescriptorHeap* heaps[] = { GetSRVHeap() };
	commandList_->SetDescriptorHeaps(1, heaps);

	D3D12_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(swapChainDesc_.Width);
	viewport.Height = static_cast<float>(swapChainDesc_.Height);
	viewport.MaxDepth = 1.0f;
	commandList_->RSSetViewports(1, &viewport);

	D3D12_RECT scissorRect{};
	scissorRect.right = window_->GetWidth();
	scissorRect.bottom = window_->GetHeight();
	commandList_->RSSetScissorRects(1, &scissorRect);

	commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void DirectXCommon::Resize(uint32_t width, uint32_t height) {

	if (width == 0 || height == 0)
	{
		return;
	}

	WaitForGPU();

	swapChainResources_[0].Reset();
	swapChainResources_[1].Reset();
	depthStencilResource_.Reset();

	swapChainDesc_.Width = width;
	swapChainDesc_.Height = height;

	swapChain_->ResizeBuffers(2, width, height, swapChainDesc_.Format, swapChainDesc_.Flags);

	InitializeRenderTargetViews();
	InitializeDepthStencil();
}

void DirectXCommon::PostDraw() {

	UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
	barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
	commandList_->ResourceBarrier(1, &barrier);

	HRESULT hr = commandList_->Close();
	assert(SUCCEEDED(hr));

	ID3D12CommandList* lists[] = { commandList_.Get() };
	commandQueue_->ExecuteCommandLists(1, lists);

	swapChain_->Present(1, 0);

	WaitForGPU();
	++frameCount_;   // GPU の処理が終わったので、このフレームで使った定数バッファは使い直してよい
	FlushPendingFrees();   // このフレームで返す / 解放すると決めた SRV スロット・リソースを、ここで返す

	hr = commandAllocator_->Reset();
	assert(SUCCEEDED(hr));
	hr = commandList_->Reset(commandAllocator_.Get(), nullptr);
	assert(SUCCEEDED(hr));
}

void DirectXCommon::ExecuteCommandsImmediately() {
	// コマンドリストをクローズしてキック
	HRESULT hr = commandList_->Close();
	assert(SUCCEEDED(hr));

	ID3D12CommandList* lists[] = { commandList_.Get() };
	commandQueue_->ExecuteCommandLists(1, lists);

	// GPU完了を待つ
	WaitForGPU();

	// コマンドリストをリセットして次の記録ができる状態に戻す
	hr = commandAllocator_->Reset();
	assert(SUCCEEDED(hr));
	hr = commandList_->Reset(commandAllocator_.Get(), nullptr);
	assert(SUCCEEDED(hr));
}

// ============================================================
// リソース生成ユーティリティ
// ============================================================
Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateBufferResource(size_t sizeInBytes) {
	// 返された同じ大きさのバッファがあれば使い直す (GPU が使い終わった物 = 返したフレームより後)
	if (sizeInBytes > 0 && sizeInBytes <= kRecycleMaxBytes) {
		std::lock_guard<std::mutex> lock(recycleMutex_);
		auto it = recycledBuffers_.find(sizeInBytes);
		if (it != recycledBuffers_.end() && !it->second.empty() && it->second.front().frame < frameCount_) {
			Microsoft::WRL::ComPtr<ID3D12Resource> reused = std::move(it->second.front().resource);
			it->second.pop_front();
			return reused;
		}
	}

	D3D12_HEAP_PROPERTIES props{};
	props.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC desc{};
	desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	desc.Width = sizeInBytes;
	desc.Height = 1;
	desc.DepthOrArraySize = 1;
	desc.MipLevels = 1;
	desc.SampleDesc.Count = 1;
	desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = device_->CreateCommittedResource(
		&props, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&resource));

	assert(SUCCEEDED(hr));
	return resource;
}

Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> DirectXCommon::CreateDescriptorHeap(
	D3D12_DESCRIPTOR_HEAP_TYPE heapType, UINT numDescriptors, bool shaderVisible)
{
	D3D12_DESCRIPTOR_HEAP_DESC desc{};
	desc.Type = heapType;
	desc.NumDescriptors = numDescriptors;
	desc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
	HRESULT hr = device_->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap));
	assert(SUCCEEDED(hr));
	return heap;
}

DirectX::ScratchImage DirectXCommon::LoadTexture(const std::string& filePath, bool srgb) {
	DirectX::ScratchImage image{};
	std::wstring filePathW = ConvertString(filePath);

	// 拡張子 (小文字にして比べる)
	std::wstring extension;
	if (const size_t dot = filePathW.find_last_of(L'.'); dot != std::wstring::npos) {
		extension = filePathW.substr(dot);
		for (wchar_t& c : extension) c = static_cast<wchar_t>(towlower(c));
	}
	const bool isDDS = extension == L".dds";

	HRESULT hr = S_OK;
	if (isDDS) {
		// DDS : 形式 (BC1〜BC7 の圧縮・sRGB かどうか・ミップマップ) はファイルに入っているので、そのまま読む
		hr = DirectX::LoadFromDDSFile(filePathW.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, image);
	} else {
		// 色の画像は sRGB として読む。
		// (WIC_FLAGS_FORCE_SRGB は「保存」用のフラグで、読み込みでは効かない。読み込みで sRGB になるのは、
		//  PNG に sRGB / gAMA の情報が入っているときだけ。情報が無い PNG は WIC_FLAGS_DEFAULT_SRGB で sRGB 扱いにする。
		//  これが無いと、ガンマが二重に掛かって色が白っぽく明るくなる)
		// srgb = false : ノーマルマップなど色ではないデータ。sRGB の情報があっても無視して、値をそのまま使う
		hr = DirectX::LoadFromWICFile(filePathW.c_str(),
			srgb ? DirectX::WIC_FLAGS_DEFAULT_SRGB : DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, image);
	}
	if (FAILED(hr)) {
		OutputDebugStringA(("[Texture] 読めませんでした : " + filePath + "\n").c_str());
	}
	assert(SUCCEEDED(hr));

	if (isDDS) {
		// 色かどうかは、PNG と同じ決まりにそろえる (形式は同じで、sRGB の印だけを付け替える。中身はそのまま)
		//   色 (srgb = true)      : sRGB の印が無い形式 (BC1_UNORM など) は sRGB として扱う
		//   色ではない (false)    : sRGB の印があっても外す (ノーマルマップが sRGB で書き出されていたとき)
		const DXGI_FORMAT format = image.GetMetadata().format;
		const DXGI_FORMAT wanted = srgb ? DirectX::MakeSRGB(format) : DirectX::MakeLinear(format);
		if (wanted != format) image.OverrideFormat(wanted);
	}

	// ミップマップを作る。ただし作らないとき :
	//   ・圧縮された形式 (BC1〜BC7) : DirectXTex は圧縮のままミップマップを作れない。ファイルの物をそのまま使う
	//   ・ファイルにミップマップが入っている (DDS)
	//   ・1x1 の画像 (これ以上小さくできないので GenerateMipMaps が失敗する (E_INVALIDARG))
	// 作れなかった場合も、元の画像 (ミップ 1 段) をそのまま使う
	const DirectX::TexMetadata& metadata = image.GetMetadata();
	if (DirectX::IsCompressed(metadata.format) || metadata.mipLevels > 1) {
		return image;
	}
	if (metadata.width > 1 || metadata.height > 1) {
		DirectX::ScratchImage mipImages{};
		hr = DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), metadata,
			DirectX::IsSRGB(metadata.format) ? DirectX::TEX_FILTER_SRGB : DirectX::TEX_FILTER_DEFAULT, 0, mipImages);
		if (SUCCEEDED(hr)) {
			return mipImages;
		}
	}
	return image;
}

Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateTextureResource(const DirectX::TexMetadata& metadata) {
	D3D12_RESOURCE_DESC desc{};
	desc.Width = UINT(metadata.width);
	desc.Height = UINT(metadata.height);
	desc.MipLevels = UINT16(metadata.mipLevels);
	desc.DepthOrArraySize = UINT16(metadata.arraySize);
	desc.Format = metadata.format;
	desc.SampleDesc.Count = 1;
	desc.Dimension = D3D12_RESOURCE_DIMENSION(metadata.dimension);

	D3D12_HEAP_PROPERTIES props{};
	props.Type = D3D12_HEAP_TYPE_DEFAULT;
	props.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
	props.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = device_->CreateCommittedResource(
		&props, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&resource));
	resource->SetName(L"TextureResource");
	assert(SUCCEEDED(hr));
	return resource;
}

Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::UploadTextureData(
	const Microsoft::WRL::ComPtr<ID3D12Resource>& texture,
	const DirectX::ScratchImage& mipImages)
{
	std::vector<D3D12_SUBRESOURCE_DATA> subresources;
	DirectX::PrepareUpload(device_.Get(), mipImages.GetImages(), mipImages.GetImageCount(), mipImages.GetMetadata(), subresources);
	uint64_t size = GetRequiredIntermediateSize(texture.Get(), 0, UINT(subresources.size()));
	Microsoft::WRL::ComPtr<ID3D12Resource> intermediate = CreateBufferResource(size);
	intermediate->SetName(L"TextureUploadBuffer");
	UpdateSubresources(commandList_.Get(), texture.Get(), intermediate.Get(), 0, 0, UINT(subresources.size()), subresources.data());

	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = texture.Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_GENERIC_READ;
	commandList_->ResourceBarrier(1, &barrier);
	return intermediate;
}

Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateDepthStencilTextureResource(int32_t width, int32_t height) {
	D3D12_RESOURCE_DESC desc{};
	desc.Width = width;
	desc.Height = height;
	desc.MipLevels = 1;
	desc.DepthOrArraySize = 1;
	// 型なし (R24G8) で作る : 書くときは D24_UNORM_S8_UINT の DSV、読むとき (ポストエフェクトの奥行き) は R24_UNORM_X8 の SRV
	desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	desc.SampleDesc.Count = 1;
	desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_HEAP_PROPERTIES props{};
	props.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE clear{};
	clear.DepthStencil.Depth = 1.0f;
	clear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = device_->CreateCommittedResource(
		&props, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear, IID_PPV_ARGS(&resource));
	resource->SetName(L"DepthStencilResource");
	assert(SUCCEEDED(hr));
	return resource;
}

D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::CreateTextureSRV(
	const Microsoft::WRL::ComPtr<ID3D12Resource>& textureResource,
	const DirectX::TexMetadata& metadata)
{
	SRVAllocation allocation = srvManager_.Allocate();

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
	srvDesc.Format = metadata.format;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = static_cast<UINT>(metadata.mipLevels);

	device_->CreateShaderResourceView(
		textureResource.Get(),
		&srvDesc,
		allocation.cpuHandle);

	return allocation.gpuHandle;
}

void DirectXCommon::FreeTextureSRV(D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle)
{
	ID3D12DescriptorHeap* heap = descriptorManager_.GetSRVHeap();
	const UINT descriptorSize = descriptorManager_.GetSRVDescriptorSize();
	if (!heap || descriptorSize == 0) return;

	// GPU ハンドルのアドレスから、ヒープ内の番号を逆算する
	const UINT64 start = heap->GetGPUDescriptorHandleForHeapStart().ptr;
	if (gpuHandle.ptr < start) return;
	const UINT64 index = (gpuHandle.ptr - start) / descriptorSize;
	if (index == 0 || index >= descriptorManager_.GetSRVCount()) return;
	// すぐには返さない(このフレームで記録済みの描画が、まだこの番号を使っているかもしれない)。PostDraw で返す
	// (Finalize の後は、もう描画しないので、すぐ返す)
	if (pendingFreesClosed_) srvManager_.Free(static_cast<uint32_t>(index));
	else pendingSrvFrees_.push_back(static_cast<uint32_t>(index));
}

void DirectXCommon::RecycleBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& resource)
{
	if (!resource) return;
	if (!gRecycleOpen) {
		resource.Reset();
		return;
	}
	// 他にも持ち主がいるなら使い直せない (コピーされた WorldTransform など)
	resource->AddRef();
	const ULONG owners = resource->Release();
	DirectXCommon* dx = GetInstance();
	const D3D12_RESOURCE_DESC desc = resource->GetDesc();
	if (owners != 1 || desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER || desc.Width == 0 || desc.Width > kRecycleMaxBytes) {
		resource.Reset();
		return;
	}
	std::lock_guard<std::mutex> lock(dx->recycleMutex_);
	auto& list = dx->recycledBuffers_[desc.Width];
	if (dx->recycleClosed_ || list.size() >= kRecycleMaxPerSize) {
		resource.Reset();
		return;
	}
	list.push_back(RecycledBuffer{ std::move(resource), dx->frameCount_ });
}

void DirectXCommon::ReleaseResourceLater(Microsoft::WRL::ComPtr<ID3D12Resource> resource)
{
	// Finalize の後は、ためずにここで解放する(引数の resource がこの関数を抜けるときに手放される)
	if (resource && !pendingFreesClosed_) pendingReleases_.push_back(std::move(resource));
}

void DirectXCommon::FlushPendingFrees()
{
	for (uint32_t index : pendingSrvFrees_) srvManager_.Free(index);
	pendingSrvFrees_.clear();
	pendingReleases_.clear();
}

Microsoft::WRL::ComPtr<IDxcBlob> DirectXCommon::CompileShader(
	const std::wstring& filePath, const wchar_t* profile)
{
	Log(ConvertString(std::format(L"Begin CompileShader, path:{}, profile:{}\n", filePath, profile)));
	EGGEngine::BootSplash::Tick(ConvertString(filePath));     // 起動画面のゲージを進める (読んでいるシェーダーを出す)

	Microsoft::WRL::ComPtr<IDxcBlobEncoding> shaderSource;
	HRESULT hr = dxcUtils_->LoadFile(filePath.c_str(), nullptr, &shaderSource);
	if (FAILED(hr) || !shaderSource) {
		// シェーダーのファイルが無い (書き出したゲームに EngineResources/Shaders が入っていないなど)。
		// Release では assert が消えて、この先で落ちて dmp だけが残るので、理由を出して終わる
		const std::wstring message = L"シェーダーのファイルが読めませんでした。\n\n" + filePath +
			L"\n\nexe の隣の EngineResources/Shaders フォルダがあるか確かめてください。";
		MessageBoxW(nullptr, message.c_str(), L"EGGEngine", MB_OK | MB_ICONERROR);
		ExitProcess(1);
	}

	DxcBuffer sourceBuffer{ shaderSource->GetBufferPointer(), shaderSource->GetBufferSize(), DXC_CP_UTF8 };

	LPCWSTR arguments[] = { filePath.c_str(), L"-E", L"main", L"-T", profile, L"-Zi", L"-Qembed_debug", L"-Od", L"-Zpr" };

	Microsoft::WRL::ComPtr<IDxcResult> result;
	hr = dxcCompiler_->Compile(&sourceBuffer, arguments, _countof(arguments), includeHandler_.Get(), IID_PPV_ARGS(&result));
	assert(SUCCEEDED(hr));

	// エラーと警告の文 (警告だけのときも入る)
	Microsoft::WRL::ComPtr<IDxcBlobUtf8> shaderError;
	result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&shaderError), nullptr);
	const bool hasMessage = shaderError && shaderError->GetStringLength() != 0;
	HRESULT status = S_OK;
	result->GetStatus(&status);
	if (FAILED(status)) {
		// コンパイルできなかった : どのシェーダーの何行目かを出して止める (出力ウィンドウにも出す)
		const std::string text = hasMessage ? std::string(shaderError->GetStringPointer()) : std::string("(エラーの文がありません)");
		Log(text);
		const std::wstring message = L"シェーダーのコンパイルに失敗しました。\n\n" + filePath + L"\n\n" + ConvertString(text.substr(0, 1500));
		MessageBoxW(nullptr, message.c_str(), L"EGGEngine : Shader", MB_OK | MB_ICONERROR);
		assert(false);
	} else if (hasMessage) {
		// 警告だけ : 動くので止めない (コンパイラーの版によって出たり出なかったりするため)。出力ウィンドウに残す
		Log(ConvertString(std::format(L"[Shader warning] {}\n", filePath)));
		Log(shaderError->GetStringPointer());
	}

	Microsoft::WRL::ComPtr<IDxcBlob> shaderBlob;
	hr = result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
	assert(SUCCEEDED(hr));

	Log(ConvertString(std::format(L"Compile Succeeded, path:{}, profile:{}\n", filePath, profile)));
	return shaderBlob;
}

D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::GetCPUDescriptorHandle(
	ID3D12DescriptorHeap* heap,
	uint32_t descriptorSize, uint32_t index)
{
	D3D12_CPU_DESCRIPTOR_HANDLE handle = heap->GetCPUDescriptorHandleForHeapStart();
	handle.ptr += static_cast<SIZE_T>(descriptorSize) * index;
	return handle;
}

D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::GetGPUDescriptorHandle(
	ID3D12DescriptorHeap* heap,
	uint32_t descriptorSize, uint32_t index)
{
	D3D12_GPU_DESCRIPTOR_HANDLE handle = heap->GetGPUDescriptorHandleForHeapStart();
	handle.ptr += static_cast<UINT64>(descriptorSize) * index;
	return handle;
}

// ============================================================
// private 初期化サブ関数
// ============================================================
void DirectXCommon::InitializeDevice() {
#ifdef _DEBUG
	Microsoft::WRL::ComPtr<ID3D12Debug1> debugController;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
		debugController->EnableDebugLayer();
		debugController->SetEnableGPUBasedValidation(TRUE);
	}
#endif

	HRESULT hr = CreateDXGIFactory(IID_PPV_ARGS(&dxgiFactory_));
	assert(SUCCEEDED(hr));

	Microsoft::WRL::ComPtr<IDXGIAdapter4> useAdapter;
	for (UINT i = 0; dxgiFactory_->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&useAdapter)) != DXGI_ERROR_NOT_FOUND; ++i) {
		DXGI_ADAPTER_DESC3 desc{};
		useAdapter->GetDesc3(&desc);
		if (!(desc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE)) break;
		useAdapter = nullptr;
	}
	assert(useAdapter);

	D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0 };
	for (auto level : levels) {
		if (SUCCEEDED(D3D12CreateDevice(useAdapter.Get(), level, IID_PPV_ARGS(&device_)))) break;
	}
	assert(device_);

#ifdef _DEBUG
	Microsoft::WRL::ComPtr<ID3D12InfoQueue> infoQueue;
	if (SUCCEEDED(device_->QueryInterface(IID_PPV_ARGS(&infoQueue)))) {
		infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, true);
		infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true);
		infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_WARNING, true);
		D3D12_MESSAGE_ID denyIds[] = { D3D12_MESSAGE_ID_RESOURCE_BARRIER_MISMATCHING_COMMAND_LIST_TYPE };
		D3D12_MESSAGE_SEVERITY severities[] = { D3D12_MESSAGE_SEVERITY_INFO };
		D3D12_INFO_QUEUE_FILTER filter{};
		filter.DenyList.NumIDs = _countof(denyIds);
		filter.DenyList.pIDList = denyIds;
		filter.DenyList.NumSeverities = _countof(severities);
		filter.DenyList.pSeverityList = severities;
		infoQueue->PushStorageFilter(&filter);
	}
#endif
}

void DirectXCommon::InitializeCommand() {
	D3D12_COMMAND_QUEUE_DESC desc{};
	HRESULT hr = device_->CreateCommandQueue(&desc, IID_PPV_ARGS(&commandQueue_));
	assert(SUCCEEDED(hr));

	hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator_));
	assert(SUCCEEDED(hr));

	hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator_.Get(), nullptr, IID_PPV_ARGS(&commandList_));
	assert(SUCCEEDED(hr));
}

void DirectXCommon::InitializeFence() {
	HRESULT hr = device_->CreateFence(fenceValue_, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_));
	assert(SUCCEEDED(hr));
	fenceEvent_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);
	assert(fenceEvent_);
}

void DirectXCommon::InitializeDXC() {
	HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils_));
	assert(SUCCEEDED(hr));
	hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler_));
	assert(SUCCEEDED(hr));
	hr = dxcUtils_->CreateDefaultIncludeHandler(&includeHandler_);
	assert(SUCCEEDED(hr));
}

void DirectXCommon::InitializeSwapChain() {
	swapChainDesc_.Width = window_->GetWidth();
	swapChainDesc_.Height = window_->GetHeight();
	swapChainDesc_.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc_.SampleDesc.Count = 1;
	swapChainDesc_.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc_.BufferCount = 2;
	swapChainDesc_.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

	HRESULT hr = dxgiFactory_->CreateSwapChainForHwnd(
		commandQueue_.Get(), window_->GetHwnd(), &swapChainDesc_,
		nullptr, nullptr, reinterpret_cast<IDXGISwapChain1**>(swapChain_.GetAddressOf()));
	assert(SUCCEEDED(hr));
	// Alt + Enter は DXGI の排他フルスクリーンにさせない (WindowApp が枠なしフルスクリーンに切り替える)
	dxgiFactory_->MakeWindowAssociation(window_->GetHwnd(), DXGI_MWA_NO_ALT_ENTER);
}

void DirectXCommon::InitializeDescriptorHeaps()
{
	descriptorManager_.Initialize(device_.Get());

	srvManager_.Initialize(
		descriptorManager_.GetSRVHeap(),
		descriptorManager_.GetSRVDescriptorSize(),
		descriptorManager_.GetSRVCount());   

	rtvManager_.Initialize(
		descriptorManager_.GetRTVHeap(),
		descriptorManager_.GetRTVDescriptorSize(),
		descriptorManager_.GetRTVCount()); 
}

void DirectXCommon::InitializeRenderTargetViews()
{
	HRESULT hr = swapChain_->GetBuffer(0, IID_PPV_ARGS(&swapChainResources_[0]));
	assert(SUCCEEDED(hr));

	hr = swapChain_->GetBuffer(1, IID_PPV_ARGS(&swapChainResources_[1]));
	assert(SUCCEEDED(hr));

	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
	rtvDesc.Format = rtvFormat_;
	rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	ID3D12DescriptorHeap* rtvHeap = descriptorManager_.GetRTVHeap();
	UINT descriptorSize = descriptorManager_.GetRTVDescriptorSize();

	rtvHandles_[0] = GetCPUDescriptorHandle(rtvHeap, descriptorSize, 0);
	device_->CreateRenderTargetView(
		swapChainResources_[0].Get(),
		&rtvDesc,
		rtvHandles_[0]);

	rtvHandles_[1] = GetCPUDescriptorHandle(rtvHeap, descriptorSize, 1);
	device_->CreateRenderTargetView(
		swapChainResources_[1].Get(),
		&rtvDesc,
		rtvHandles_[1]);
}

void DirectXCommon::InitializeDepthStencil() {
	depthStencilResource_ = CreateDepthStencilTextureResource(window_->GetWidth(), window_->GetHeight());

	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	device_->CreateDepthStencilView(
		depthStencilResource_.Get(),
		&dsvDesc,
		GetDSVHandle());
}

void DirectXCommon::InitializePipeline()
{
	D3D12_STATIC_SAMPLER_DESC sampler{};
	sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	sampler.MaxLOD = D3D12_FLOAT32_MAX;
	sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	RootSignatureBuilder builder;
	builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
		.AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)   // PS b0: Material
		.AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX)  // VS b0: World
		.AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL) // PS t0: Texture
		.AddCBV(1, D3D12_SHADER_VISIBILITY_PIXEL)   // PS b1: Light
		.AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX)  // VS b1: ViewProjection
		.AddCBV(2, D3D12_SHADER_VISIBILITY_PIXEL)   // PS b2: Camera (カメラの位置。鏡面反射に使う)
		.AddStaticSampler(sampler);

	object3DPipeline_.rootSignature = builder.Build(device_.Get(), "Object3DRootSignature");

	// --- InputLayout ---
	D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
	inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	D3D12_INPUT_LAYOUT_DESC inputLayout{ inputElements, _countof(inputElements) };

	auto vs = CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");
	auto ps = CompileShader(L"EngineResources/Shaders/Object3D.PS.hlsl", L"ps_6_0");

	D3D12_BLEND_DESC blendDesc{};
	auto& rt = blendDesc.RenderTarget[0];
	rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOp = D3D12_BLEND_OP_ADD;
	rt.SrcBlendAlpha = D3D12_BLEND_ONE;
	rt.DestBlendAlpha = D3D12_BLEND_ZERO;
	rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;

	D3D12_RASTERIZER_DESC rasterDesc{};
	rasterDesc.CullMode = D3D12_CULL_MODE_BACK;
	rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;

	D3D12_DEPTH_STENCIL_DESC dsDesc{};
	dsDesc.DepthEnable = true;
	dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
	dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = object3DPipeline_.rootSignature.Get();
	psoDesc.InputLayout = inputLayout;
	psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	psoDesc.BlendState = blendDesc;
	psoDesc.RasterizerState = rasterDesc;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = rtvFormat_;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.SampleDesc.Count = 1;
	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	psoDesc.DepthStencilState = dsDesc;
	psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

	HRESULT hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&object3DPipeline_.pipelineState));
	assert(SUCCEEDED(hr));
}

void DirectXCommon::InitializeParticlePipeline()
{
	D3D12_STATIC_SAMPLER_DESC sampler{};
	sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	sampler.MaxLOD = D3D12_FLOAT32_MAX;
	sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	RootSignatureBuilder builder;
	builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT)
		.AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL)  // PS b0: Material
		.AddSRV(0, D3D12_SHADER_VISIBILITY_VERTEX) // VS t0: gWorld
		.AddSRV(1, D3D12_SHADER_VISIBILITY_VERTEX) // VS t1: gViewProjection
		.AddSRV(2, D3D12_SHADER_VISIBILITY_VERTEX) // ★追加 VS t2: gParticleColor
		.AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1, D3D12_SHADER_VISIBILITY_PIXEL) // PS t0: Texture
		.AddStaticSampler(sampler);

	particlePipeline_.rootSignature = builder.Build(device_.Get(), "ParticleRootSignature");



	D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
	inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	D3D12_INPUT_LAYOUT_DESC inputLayout{ inputElements, _countof(inputElements) };

	auto vs = CompileShader(L"EngineResources/Shaders/Particle.VS.hlsl", L"vs_6_0");
	auto ps = CompileShader(L"EngineResources/Shaders/Particle.PS.hlsl", L"ps_6_0");

	D3D12_BLEND_DESC blendDesc{};
	auto& rt = blendDesc.RenderTarget[0];
	rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_ONE;
	rt.BlendOp = D3D12_BLEND_OP_ADD;
	rt.SrcBlendAlpha = D3D12_BLEND_ONE;
	rt.DestBlendAlpha = D3D12_BLEND_ZERO;
	rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;

	D3D12_RASTERIZER_DESC rasterDesc{};
	rasterDesc.CullMode = D3D12_CULL_MODE_NONE;
	rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;

	D3D12_DEPTH_STENCIL_DESC dsDesc{};
	dsDesc.DepthEnable = true;
	dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = particlePipeline_.rootSignature.Get();
	psoDesc.InputLayout = inputLayout;
	psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	psoDesc.BlendState = blendDesc;
	psoDesc.RasterizerState = rasterDesc;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = rtvFormat_;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.SampleDesc.Count = 1;
	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	psoDesc.DepthStencilState = dsDesc;
	psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

	HRESULT hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&particlePipeline_.pipelineState));
	assert(SUCCEEDED(hr));

	// ポストプロセスの HDR の描画先 (PostProcess::kHDRFormat) 用。1 を超える明るさが残るので、ブルームで光がにじむ
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R16G16B16A16_FLOAT;
	// HDR の a は「何かを描いた所 = 1」の印 (PostResolve が背景と混ぜるのに使う)。粒の濃さを足していく (背景が空の所でも粒が出る)
	psoDesc.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
	psoDesc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;
	hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&particleHDRPipelineState_));
	assert(SUCCEEDED(hr));

	// 通常の半透明で描く版 (加算だと暗い色が見えないので、煙など暗い色を出したいとき用)。ルートシグネチャは共通
	auto& alphaRt = psoDesc.BlendState.RenderTarget[0];
	alphaRt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	alphaRt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	alphaRt.SrcBlendAlpha = D3D12_BLEND_ONE;
	alphaRt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	particleAlphaPipeline_.rootSignature = particlePipeline_.rootSignature;
	psoDesc.RTVFormats[0] = rtvFormat_;
	hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&particleAlphaPipeline_.pipelineState));
	assert(SUCCEEDED(hr));
	// HDR の描画先用。a は「何かを描いた所 = 1」の印なので、描いた分だけ足していく
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R16G16B16A16_FLOAT;
	alphaRt.DestBlendAlpha = D3D12_BLEND_ONE;
	hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&particleAlphaHDRPipelineState_));
	assert(SUCCEEDED(hr));
}

void DirectXCommon::WaitForGPU() {
	++fenceValue_;
	commandQueue_->Signal(fence_.Get(), fenceValue_);
	if (fence_->GetCompletedValue() < fenceValue_) {
		fence_->SetEventOnCompletion(fenceValue_, fenceEvent_);
		WaitForSingleObject(fenceEvent_, INFINITE);
	}
}

// ============================================================
// static ユーティリティ
// ============================================================
std::wstring DirectXCommon::ConvertString(const std::string& str) {
	if (str.empty()) return {};
	int size = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
	std::wstring result(size, 0);
	MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), result.data(), size);
	return result;
}

std::string DirectXCommon::ConvertString(const std::wstring& str) {
	if (str.empty()) return {};
	int size = WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0, nullptr, nullptr);
	std::string result(size, 0);
	WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), result.data(), size, nullptr, nullptr);
	return result;
}

void DirectXCommon::Log(const std::string& message) {
	OutputDebugStringA(message.c_str());
}



D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::AllocateRTV()
{
	// rtvDescriptorHeap_ は InitializeDescriptorHeaps() で NumDescriptors=2 で作成されている。
	// PostEffect 用に 1 スロット追加が必要なため、
	// InitializeDescriptorHeaps() の RTV ヒープ生成を
	//   CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3, false)
	// に変更すること（2→3）。
	return rtvManager_.Allocate().cpuHandle;
}

D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::AllocateSRV(
	const Microsoft::WRL::ComPtr<ID3D12Resource>& resource,
	DXGI_FORMAT format)
{
	SRVAllocation alloc = srvManager_.Allocate();

	D3D12_RESOURCE_DESC resourceDesc = resource->GetDesc();

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
	srvDesc.Format = format;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = resourceDesc.MipLevels;

	device_->CreateShaderResourceView(
		resource.Get(),
		&srvDesc,
		alloc.cpuHandle);

	return alloc.gpuHandle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::GetDSVHandle() const
{
	return descriptorManager_.GetDSVHeap()->GetCPUDescriptorHandleForHeapStart();
}


HWND DirectXCommon::GetHwnd() const { return window_->GetHwnd(); }

ID3D12DescriptorHeap* DirectXCommon::GetSRVHeap() const { return descriptorManager_.GetSRVHeap(); }
ID3D12DescriptorHeap* DirectXCommon::GetRTVHeap() const { return descriptorManager_.GetRTVHeap(); }
ID3D12DescriptorHeap* DirectXCommon::GetDSVHeap() const { return descriptorManager_.GetDSVHeap(); }

void DirectXCommon::InitializeLinePipeline()
{
	// --- InputLayout (InitializePipeline()と同一) ---
	D3D12_INPUT_ELEMENT_DESC inputElements[3]{};
	inputElements[0] = { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputElements[1] = { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	inputElements[2] = { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 };
	D3D12_INPUT_LAYOUT_DESC inputLayout{ inputElements, _countof(inputElements) };

	// --- シェーダは Object3D 用をそのまま使い回す ---
	auto vs = CompileShader(L"EngineResources/Shaders/Object3D.VS.hlsl", L"vs_6_0");
	auto ps = CompileShader(L"EngineResources/Shaders/Object3D.PS.hlsl", L"ps_6_0");

	D3D12_BLEND_DESC blendDesc{};
	auto& rt = blendDesc.RenderTarget[0];
	rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	rt.BlendOp = D3D12_BLEND_OP_ADD;
	rt.SrcBlendAlpha = D3D12_BLEND_ONE;
	rt.DestBlendAlpha = D3D12_BLEND_ZERO;
	rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;

	D3D12_RASTERIZER_DESC rasterDesc{};
	rasterDesc.CullMode = D3D12_CULL_MODE_NONE; // ラインにカリングは無意味なのでNONEに
	rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;

	D3D12_DEPTH_STENCIL_DESC dsDesc{};
	dsDesc.DepthEnable = true;
	dsDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;     // 深度を書き込まない(他の描画のZに影響させない)
	dsDesc.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;         // 常に手前判定にする(深度テストを実質無視)

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = object3DPipeline_.rootSignature.Get();
	psoDesc.InputLayout = inputLayout;
	psoDesc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	psoDesc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	psoDesc.BlendState = blendDesc;
	psoDesc.RasterizerState = rasterDesc;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = rtvFormat_;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; // ← ここがTRIANGLEとの唯一の違い
	psoDesc.SampleDesc.Count = 1;
	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	psoDesc.DepthStencilState = dsDesc;
	psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

	HRESULT hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&linePipelineState_));
	assert(SUCCEEDED(hr));

	// --- 太線用 ---
	// LINE トポロジの線はハードウェアで 1px にしかならないので、太い線は
	// 「画面に向いた細長い四角形 (三角形 2 枚)」として描く。設定は上と同じで、トポロジだけ三角形
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	hr = device_->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&thickLinePipelineState_));
	assert(SUCCEEDED(hr));
}