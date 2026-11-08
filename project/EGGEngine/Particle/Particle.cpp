#include "Particle.h"
#include "d3dx12.h"   // UpdateSubresources など(DirectXCommon.h からは外したので直接インクルード)
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Renderer/Post/PostProcess.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/Core/Random.h"
#include <algorithm>
#include <cassert>

namespace EGGEngine {

	D3D12_GPU_DESCRIPTOR_HANDLE Particle::dummyTextureSrvHandleGPU_ = {};
	Microsoft::WRL::ComPtr<ID3D12Resource> Particle::dummyTextureResource_;
	bool Particle::dummyTextureInitialized_ = false;

	Particle::~Particle() {
		if (materialResource_) materialResource_->Unmap(0, nullptr);
		if (worldResource_) worldResource_->Unmap(0, nullptr);
		if (viewProjectionResource_) viewProjectionResource_->Unmap(0, nullptr);
		if (colorResource_) colorResource_->Unmap(0, nullptr);
	}

	// ============================================================
	// 静的ファクトリメソッド
	// ============================================================
	std::unique_ptr<Particle> Particle::Create(uint32_t maxInstance, const std::string& textureFilePath)
	{
		assert(maxInstance > 0);

		std::unique_ptr<Particle> particle = std::make_unique<Particle>(PassKey{});
		particle->maxInstance_ = maxInstance;
		particle->transforms_.resize(maxInstance);
		particle->velocities_.resize(maxInstance, Vector3{ 0.0f, 0.0f, 0.0f });
		particle->lifeTimes_.resize(maxInstance, 0.0f);   // デフォルト1秒
		particle->currentTimes_.resize(maxInstance, 0.0f);

		particle->CreateVertexBuffer();
		particle->CreateStructuredBuffers();

		// --- マテリアル定数バッファ ---
		auto* dx = DirectXCommon::GetInstance();
		particle->materialResource_ = dx->CreateBufferResource(sizeof(Material));
		particle->materialResource_->SetName(L"ParticleMaterialConstBuffer");
		particle->materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&particle->materialData_));
		particle->materialData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		particle->materialData_->enableLighting = false;
		particle->materialData_->uvTransform = Matrix4x4::MakeIdentity();

		// --- テクスチャ ---
		if (!textureFilePath.empty()) {
			uint32_t handle = TextureManager::Load(textureFilePath);
			particle->textureSrvHandleGPU_ = TextureManager::GetInstance()->GetGPUSRVHandle(handle);
		} else {
			if (!dummyTextureInitialized_) {
				InitializeDummyTexture();
				dummyTextureInitialized_ = true;
			}
			particle->textureSrvHandleGPU_ = dummyTextureSrvHandleGPU_;
		}

		return particle;
	}

	void Particle::StaticFinalize() {
		dummyTextureResource_.Reset();
		dummyTextureSrvHandleGPU_ = {};
		dummyTextureInitialized_ = false;
	}

	// ============================================================
	// CreateVertexBuffer
	// 原点中心、XY平面上の1x1四角形 (2三角形、6頂点)
	// ============================================================
	void Particle::CreateVertexBuffer()
	{
		const VertexData verts[kVertexCount] = {
			{ { -0.5f,  0.5f, 0.0f, 1.0f },{ 0.0f, 0.0f },{ 0.0f, 0.0f, -1.0f } },
			{ { 0.5f,  0.5f, 0.0f, 1.0f },{ 1.0f, 0.0f },{ 0.0f, 0.0f, -1.0f } },
			{ { -0.5f, -0.5f, 0.0f, 1.0f },{ 0.0f, 1.0f },{ 0.0f, 0.0f, -1.0f } },
			{ { -0.5f, -0.5f, 0.0f, 1.0f },{ 0.0f, 1.0f },{ 0.0f, 0.0f, -1.0f } },
			{ { 0.5f,  0.5f, 0.0f, 1.0f },{ 1.0f, 0.0f },{ 0.0f, 0.0f, -1.0f } },
			{ { 0.5f, -0.5f, 0.0f, 1.0f },{ 1.0f, 1.0f },{ 0.0f, 0.0f, -1.0f } },
		};

		const size_t size = sizeof(VertexData) * kVertexCount;
		auto* dx = DirectXCommon::GetInstance();

		vertexResource_ = dx->CreateBufferResource(size);
		vertexResource_->SetName(L"ParticleVertexBuffer");

		VertexData* mapped = nullptr;
		vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
		std::memcpy(mapped, verts, size);
		vertexResource_->Unmap(0, nullptr); // 以後書き換えないのでUnmapしておく

		vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
		vertexBufferView_.SizeInBytes = UINT(size);
		vertexBufferView_.StrideInBytes = sizeof(VertexData);
	}

	// ============================================================
	// CreateStructuredBuffers
	// gWorld / gViewProjection は Rootディスクリプタ(SRV)として直接バインドするため
	// SRVヒープへの登録は不要 (GetGPUVirtualAddress()をそのまま渡すだけでよい)
	// ============================================================
	void Particle::CreateStructuredBuffers()
	{
		auto* dx = DirectXCommon::GetInstance();

		const size_t worldSize = sizeof(ParticleWorld) * maxInstance_;
		worldResource_ = dx->CreateBufferResource(worldSize);
		worldResource_->SetName(L"ParticleWorldStructuredBuffer");
		worldResource_->Map(0, nullptr, reinterpret_cast<void**>(&worldData_));

		const size_t vpSize = sizeof(ParticleViewProjection) * maxInstance_;
		viewProjectionResource_ = dx->CreateBufferResource(vpSize);
		viewProjectionResource_->SetName(L"ParticleViewProjectionStructuredBuffer");
		viewProjectionResource_->Map(0, nullptr, reinterpret_cast<void**>(&viewProjectionData_));

		// ★追加
		const size_t colorSize = sizeof(ParticleColorData) * maxInstance_;
		colorResource_ = dx->CreateBufferResource(colorSize);
		colorResource_->SetName(L"ParticleColorStructuredBuffer");
		colorResource_->Map(0, nullptr, reinterpret_cast<void**>(&colorData_));

		// 初期値は全て白・不透明にしておく
		for (uint32_t i = 0; i < maxInstance_; ++i) {
			colorData_[i].color = { 1.0f, 1.0f, 1.0f, 1.0f };
		}
	}

	void Particle::SetInstanceColor(uint32_t index, const Vector4& color)
	{
		assert(index < maxInstance_);
		colorData_[index].color = color;
	}

	// ============================================================
	// SetInstanceCount / GetTransform
	// ============================================================
	void Particle::SetInstanceCount(uint32_t count)
	{
		assert(count <= maxInstance_ && "maxInstanceを超えるインスタンス数は設定できません");
		numInstance_ = count;
	}

	void Particle::SetVelocity(uint32_t index, const Vector3& velocity)
	{
		assert(index < maxInstance_);
		velocities_[index] = velocity;
	}

	void Particle::SetLifeTime(uint32_t index, float lifeTime)
	{
		assert(index < maxInstance_);
		lifeTimes_[index] = lifeTime;
		currentTimes_[index] = 0.0f; // 寿命を再設定したら経過時間もリセット
	}

	bool Particle::IsAlive(uint32_t index) const
	{
		assert(index < maxInstance_);
		return currentTimes_[index] < lifeTimes_[index];
	}

	Particle::Transform& Particle::GetTransform(uint32_t index)
	{
		assert(index < maxInstance_);
		return transforms_[index];
	}

	// ============================================================
	// Update
	// ============================================================
	void Particle::Update(const Camera& camera, float deltaTime)
	{
		// ビルボード基準カメラの決定: 明示指定があればそちら、無ければUpdateに渡されたcameraを使う
		const Camera& billboardSource = billboardTargetCamera_ ? *billboardTargetCamera_ : camera;

		Matrix4x4 viewProjectionMatrix = camera.GetViewProjectionMatrix();
		Matrix4x4 billboardRotation = billboardEnabled_
			? ComputeBillboardRotationMatrix(billboardSource)
			: Matrix4x4::MakeIdentity();

		for (uint32_t i = 0; i < numInstance_; ++i) {

			currentTimes_[i] += deltaTime;

			Transform& t = transforms_[i];

			if (currentTimes_[i] < lifeTimes_[i]) {
				t.translate.x += velocities_[i].x * deltaTime;
				t.translate.y += velocities_[i].y * deltaTime;
				t.translate.z += velocities_[i].z * deltaTime;

				float lifeRatio = currentTimes_[i] / lifeTimes_[i];
				float alpha = 1.0f;
				constexpr float kFadeStart = 0.8f;
				if (lifeRatio > kFadeStart) {
					alpha = 1.0f - (lifeRatio - kFadeStart) / (1.0f - kFadeStart);
				}
				colorData_[i].color.w = alpha;
			} else {
				colorData_[i].color.w = 0.0f;
			}

			// Scale → (画面内スピン Z) → ビルボード回転 → Translate
			Matrix4x4 scaleMatrix = Matrix4x4::MakeScaleMatrix(t.scale);
			Matrix4x4 spinMatrix = Matrix4x4::MakeRotateZMatrix(t.rotate.z); // 板の上でのくるくる回転用
			Matrix4x4 translateMatrix = Matrix4x4::MakeTranslateMatrix(t.translate);

			Matrix4x4 worldMatrix = Matrix4x4::Multiply(scaleMatrix, spinMatrix);
			worldMatrix = Matrix4x4::Multiply(worldMatrix, billboardRotation);
			worldMatrix = Matrix4x4::Multiply(worldMatrix, translateMatrix);

			worldData_[i].matWorld = worldMatrix;
			viewProjectionData_[i].viewProjection = viewProjectionMatrix;
		}
	}

	// ============================================================
	// SetInstances : 外で動かしたパーティクルを、そのまま描画用のバッファへ
	// ============================================================
	void Particle::SetInstances(const Camera& camera, const Instance* instances, uint32_t count)
	{
		numInstance_ = (std::min)(count, maxInstance_);
		const Camera& billboardSource = billboardTargetCamera_ ? *billboardTargetCamera_ : camera;
		const Matrix4x4 viewProjectionMatrix = camera.GetViewProjectionMatrix();
		const Matrix4x4 billboardRotation = billboardEnabled_
			? ComputeBillboardRotationMatrix(billboardSource)
			: Matrix4x4::MakeIdentity();
		for (uint32_t i = 0; i < numInstance_; ++i) {
			const Instance& p = instances[i];
			Matrix4x4 world = Matrix4x4::Multiply(Matrix4x4::MakeScaleMatrix(Vector3{ p.size, p.size, p.size }),
				Matrix4x4::MakeRotateZMatrix(p.rotation));
			world = Matrix4x4::Multiply(world, billboardRotation);
			world = Matrix4x4::Multiply(world, Matrix4x4::MakeTranslateMatrix(p.position));
			worldData_[i].matWorld = world;
			viewProjectionData_[i].viewProjection = viewProjectionMatrix;
			colorData_[i].color = p.color;
		}
	}

	// ============================================================
	// Draw
	// ============================================================
	void Particle::Draw()
	{
		if (numInstance_ == 0) return;

		auto* dx = DirectXCommon::GetInstance();
		auto  cmd = dx->GetCommandList();

		// 加算 (既定) か、通常の半透明 (SetAdditiveBlend(false)。暗い色の煙など)
		const auto& pipeline = additiveBlend_ ? dx->GetParticlePipeline() : dx->GetParticleAlphaPipeline();
		cmd->SetGraphicsRootSignature(pipeline.rootSignature.Get());
		// ポストプロセスの HDR に描いている途中なら、HDR の形式の PSO (ブルームでにじむ)
		ID3D12PipelineState* hdrPso = additiveBlend_ ? dx->GetParticleHDRPipelineState() : dx->GetParticleAlphaHDRPipelineState();
		ID3D12PipelineState* pso = PostProcess::IsHDRPass() && hdrPso ? hdrPso : pipeline.pipelineState.Get();
		cmd->SetPipelineState(pso);

		cmd->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootShaderResourceView(1, worldResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootShaderResourceView(2, viewProjectionResource_->GetGPUVirtualAddress());
		cmd->SetGraphicsRootShaderResourceView(3, colorResource_->GetGPUVirtualAddress()); // ★追加
		cmd->SetGraphicsRootDescriptorTable(4, textureSrvHandleGPU_); // ★index 3→4に変更

		cmd->IASetVertexBuffers(0, 1, &vertexBufferView_);
		cmd->DrawInstanced(kVertexCount, numInstance_, 0, 0);

		// 後の描画のために、ルートシグネチャと PSO の両方を Object3D 用に戻す
		// (PSO だけ戻すと、パーティクル用のルートシグネチャ (引数 0〜4) のまま次の描画がされてしまう)
		cmd->SetGraphicsRootSignature(dx->GetObject3DPipeline().rootSignature.Get());
		cmd->SetPipelineState(dx->GetObject3DPipeline().pipelineState.Get());
	}

	void Particle::SetColor(const Vector4& color) {
		assert(materialData_);
		materialData_->color = color;
	}

	// ============================================================
	// InitializeDummyTexture (Model::InitializeDummyTexture と同内容)
	// ============================================================
	void Particle::InitializeDummyTexture()
	{
		auto* dx = DirectXCommon::GetInstance();

		D3D12_HEAP_PROPERTIES defaultHeap{};
		defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;

		D3D12_RESOURCE_DESC texDesc{};
		texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		texDesc.Width = 1;
		texDesc.Height = 1;
		texDesc.DepthOrArraySize = 1;
		texDesc.MipLevels = 1;
		texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		texDesc.SampleDesc.Count = 1;
		texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

		HRESULT hr = dx->GetDevice()->CreateCommittedResource(
			&defaultHeap, D3D12_HEAP_FLAG_NONE, &texDesc,
			D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&dummyTextureResource_));
		assert(SUCCEEDED(hr));

		UINT64 uploadSize = 0;
		dx->GetDevice()->GetCopyableFootprints(&texDesc, 0, 1, 0, nullptr, nullptr, nullptr, &uploadSize);

		D3D12_HEAP_PROPERTIES uploadHeap{};
		uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

		D3D12_RESOURCE_DESC uploadDesc{};
		uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		uploadDesc.Width = uploadSize;
		uploadDesc.Height = 1;
		uploadDesc.DepthOrArraySize = 1;
		uploadDesc.MipLevels = 1;
		uploadDesc.SampleDesc.Count = 1;
		uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

		Microsoft::WRL::ComPtr<ID3D12Resource> uploadResource;
		hr = dx->GetDevice()->CreateCommittedResource(
			&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadResource));
		assert(SUCCEEDED(hr));

		uint8_t whitePixel[4] = { 255, 255, 255, 255 };
		D3D12_SUBRESOURCE_DATA subresource{};
		subresource.pData = whitePixel;
		subresource.RowPitch = 4;
		subresource.SlicePitch = 4;

		auto cmd = dx->GetCommandList();
		UpdateSubresources(cmd.Get(), dummyTextureResource_.Get(), uploadResource.Get(), 0, 0, 1, &subresource);

		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = dummyTextureResource_.Get();
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		cmd->ResourceBarrier(1, &barrier);

		dx->ExecuteCommandsImmediately();

		dummyTextureSrvHandleGPU_ = dx->AllocateSRV(dummyTextureResource_, DXGI_FORMAT_R8G8B8A8_UNORM);
	}

	Matrix4x4 Particle::ComputeBillboardRotationMatrix(const Camera& camera) const
	{
		// カメラのワールド行列 = ビュー行列の逆行列
		Matrix4x4 cameraWorldMatrix = Matrix4x4::Inverse(camera.GetViewMatrix());

		// 平行移動成分を消して回転成分だけを取り出す
		// (Matrix4x4が row-major で translate が m[3][0..2] にある前提)
		cameraWorldMatrix.m[3][0] = 0.0f;
		cameraWorldMatrix.m[3][1] = 0.0f;
		cameraWorldMatrix.m[3][2] = 0.0f;
		cameraWorldMatrix.m[3][3] = 1.0f;

		return cameraWorldMatrix;
	}

	bool Particle::Emit(const Vector3& position,
		const Vector3& velocity,
		float lifeTime,
		const Vector4& color,
		const Vector3& scale)
	{
		for (uint32_t offset = 0; offset < maxInstance_; ++offset) {
			uint32_t index = (nextSearchIndex_ + offset) % maxInstance_;

			if (!IsAlive(index)) {
				Transform& t = transforms_[index];
				t.translate = position;
				t.scale = scale;
				t.rotate = { 0.0f, 0.0f, 0.0f };

				velocities_[index] = velocity;
				lifeTimes_[index] = lifeTime;
				currentTimes_[index] = 0.0f;
				colorData_[index].color = color;

				// ★追加: worldData_(GPUバッファ)もこの場で即更新し、
				// colorData_との食い違い(=間違った位置での一瞬の表示)を防ぐ。
				// ビルボード回転はカメラ情報が無いためここでは反映せず、
				// 次のUpdate()で正しい向きに上書きされる。
				worldData_[index].matWorld =
					Matrix4x4::MakeAffinMatrix(t.scale, t.rotate, t.translate);

				nextSearchIndex_ = (index + 1) % maxInstance_;
				return true;
			}
		}

		return false;
	}

	void Particle::SpawnExplosionParticle(const Vector3& emitterPos, const Vector3& emitterSize,
		const Vector3& explosionVelocityMin, const Vector3& explosionVelocityMax,
		float lifeTimeMin, float lifeTimeMax,
		const int particleCount,
		const Vector4& colorMin, const Vector4& colorMax,
		const Vector3& scaleMin, const Vector3& scaleMax) {

		for (int i = 0; i < particleCount; ++i) {

			Emit(RandomVector3(emitterPos - emitterSize / 2.0f, emitterPos + emitterSize / 2.0f),
				RandomVector3(explosionVelocityMin, explosionVelocityMax),
				RandomFloat(lifeTimeMin, lifeTimeMax),
				RandomVector4(colorMin, colorMax),
				RandomVector3(scaleMin,scaleMax));

		}

	}
}