#include "LineRenderer.h"
#include "DirectXTex.h"
#include "EGGEngine/Camera/Camera.h"
#include "EGGEngine/DirectXCommon/DirectXCommon.h"
#include "EGGEngine/Light/Light.h"
#include "EGGEngine/Renderer/Renderer.h"
#include "EGGEngine/TextureManager/TextureManager.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>

namespace EGGEngine {

	namespace {
		// 定数バッファのアドレスは 256 バイト単位でないといけないので、描画 1 回分の色をこの間隔で並べる
		constexpr size_t kMaterialStride = 256;
		static_assert(sizeof(Material) <= kMaterialStride);

		// これより手前 (クリップ座標の w がこれ未満) はカメラの後ろとみなして切り落とす
		constexpr float kMinClipW = 1e-3f;

		constexpr float kTwoPi = 6.28318530718f;

		struct ClipPos { float x, y, z, w; };

		// 行ベクトル × 行列 (エンジンの Matrix4x4 の並び)。w で割らずにクリップ座標のまま返す
		ClipPos ToClip(const Vector3& p, const Matrix4x4& m) {
			return {
				p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0],
				p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1],
				p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2],
				p.x * m.m[0][3] + p.y * m.m[1][3] + p.z * m.m[2][3] + m.m[3][3],
			};
		}

		ClipPos Lerp(const ClipPos& a, const ClipPos& b, float t) {
			return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
		}

		VertexData MakeVertex(const ClipPos& p) {
			VertexData v{};
			v.position = { p.x, p.y, p.z, p.w };
			v.texcoord = { 0.0f, 0.0f };
			v.normal = { 0.0f, 0.0f, -1.0f };
			return v;
		}

		bool IsThick(float thickness) { return thickness > LineRenderer::kThinLineThreshold; }

		// 同じ描画にまとめてよいか (太さの種類と色が同じ)
		bool SameBatch(const Vector4& ca, float ta, const Vector4& cb, float tb) {
			return IsThick(ta) == IsThick(tb) && ca.x == cb.x && ca.y == cb.y && ca.z == cb.z && ca.w == cb.w;
		}
	}

	LineRenderer* LineRenderer::GetInstance() {
		static LineRenderer instance;
		return &instance;
	}

	LineRenderer::LineRenderer() = default;
	LineRenderer::~LineRenderer() = default;

	// ============================================================
	// Initialize / Finalize
	// ============================================================
	void LineRenderer::Initialize(size_t maxVertices, size_t maxBatches) {
		if (initialized_) return;
		auto* dx = DirectXCommon::GetInstance();
		maxVertices_ = maxVertices;
		maxBatches_ = maxBatches;

		vertexResource_ = dx->CreateBufferResource(sizeof(VertexData) * maxVertices_);
		vertexResource_->SetName(L"LineRendererVertexBuffer");
		vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

		materialResource_ = dx->CreateBufferResource(kMaterialStride * maxBatches_);
		materialResource_->SetName(L"LineRendererMaterialBuffer");
		materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));

		identityResource_ = dx->CreateBufferResource(kMaterialStride);
		identityResource_->SetName(L"LineRendererIdentityBuffer");
		Matrix4x4* identity = nullptr;
		identityResource_->Map(0, nullptr, reinterpret_cast<void**>(&identity));
		identity[0] = Matrix4x4::MakeIdentity();   // World (と ViewProjection)
		identity[1] = Matrix4x4::MakeIdentity();   // World の逆転置行列 (法線用)
		identityResource_->Unmap(0, nullptr);

		light_ = std::make_unique<Light>();
		light_->Initialize();

		// 1x1 の白いテクスチャ (シェーダは「マテリアルの色 × テクスチャ」なので、白なら色そのものになる)
		DirectX::ScratchImage white;
		if (SUCCEEDED(white.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 1))) {
			std::memset(white.GetImage(0, 0, 0)->pixels, 0xFF, 4);
			whiteTexture_ = TextureManager::CreateFromImage(white, "<line-renderer-white>");
		}

		initialized_ = true;
	}

	void LineRenderer::Finalize() {
		if (!initialized_) return;
		if (vertexResource_) vertexResource_->Unmap(0, nullptr);
		if (materialResource_) materialResource_->Unmap(0, nullptr);
		vertexResource_.Reset();
		materialResource_.Reset();
		identityResource_.Reset();
		vertexData_ = nullptr;
		materialData_ = nullptr;
		light_.reset();
		lines_.clear();
		initialized_ = false;
	}

	// ============================================================
	// カメラ
	// ============================================================
	void LineRenderer::SetCamera(const Camera& camera) {
		SetViewProjection(camera.GetViewProjectionMatrix());
	}

	void LineRenderer::SetViewProjection(const Matrix4x4& viewProjection) {
		viewProjection_ = viewProjection;
		hasCamera_ = true;
	}

	// ============================================================
	// 線をためる
	// ============================================================
	void LineRenderer::AddLine(const Vector3& start, const Vector3& end, const Vector4& color, float thickness) {
		if (!enabled_) return;
		lines_.push_back({ start, end, color, thickness });
	}

	void LineRenderer::AddBox(const Vector3& min, const Vector3& max, const Vector4& color, float thickness) {
		// 角の番号 i の bit0 / bit1 / bit2 = x / y / z が max 側か
		Vector3 corners[8];
		for (int i = 0; i < 8; ++i) {
			corners[i] = { (i & 1) ? max.x : min.x, (i & 2) ? max.y : min.y, (i & 4) ? max.z : min.z };
		}
		static const int kEdges[12][2] = {
			{ 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 },   // 手前 (z = min)
			{ 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 },   // 奥 (z = max)
			{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },   // 手前と奥をつなぐ辺
		};
		for (const auto& e : kEdges) AddLine(corners[e[0]], corners[e[1]], color, thickness);
	}

	void LineRenderer::AddBox(const Matrix4x4& world, const Vector3& center, const Vector3& size, const Vector4& color, float thickness) {
		const Vector3 h{ size.x * 0.5f, size.y * 0.5f, size.z * 0.5f };
		Vector3 corners[8];
		for (int i = 0; i < 8; ++i) {
			const Vector3 local{
				center.x + ((i & 1) ? h.x : -h.x),
				center.y + ((i & 2) ? h.y : -h.y),
				center.z + ((i & 4) ? h.z : -h.z) };
			corners[i] = Matrix4x4::Transform(local, world);
		}
		static const int kEdges[12][2] = {
			{ 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 },
			{ 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 },
			{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
		};
		for (const auto& e : kEdges) AddLine(corners[e[0]], corners[e[1]], color, thickness);
	}

	void LineRenderer::AddArc(const Vector3& center, const Vector3& axisU, const Vector3& axisV, float radius,
		float angleFrom, float angleTo, const Vector4& color, float thickness, int segments) {
		segments = (std::max)(segments, 1);
		Vector3 previous = center + axisU * (std::cos(angleFrom) * radius) + axisV * (std::sin(angleFrom) * radius);
		for (int i = 1; i <= segments; ++i) {
			const float angle = angleFrom + (angleTo - angleFrom) * static_cast<float>(i) / static_cast<float>(segments);
			const Vector3 point = center + axisU * (std::cos(angle) * radius) + axisV * (std::sin(angle) * radius);
			AddLine(previous, point, color, thickness);
			previous = point;
		}
	}

	void LineRenderer::AddCircle(const Vector3& center, const Vector3& axisU, const Vector3& axisV, float radius,
		const Vector4& color, float thickness, int segments) {
		AddArc(center, axisU, axisV, radius, 0.0f, kTwoPi, color, thickness, (std::max)(segments, 3));
	}

	void LineRenderer::AddSphere(const Vector3& center, float radius, const Vector4& color, float thickness, int segments) {
		const Vector3 x{ 1.0f, 0.0f, 0.0f }, y{ 0.0f, 1.0f, 0.0f }, z{ 0.0f, 0.0f, 1.0f };
		AddCircle(center, x, y, radius, color, thickness, segments);   // XY 平面
		AddCircle(center, x, z, radius, color, thickness, segments);   // XZ 平面
		AddCircle(center, y, z, radius, color, thickness, segments);   // YZ 平面
	}

	void LineRenderer::AddCapsule(const Vector3& start, const Vector3& end, float radius, const Vector4& color,
		float thickness, int segments) {
		const Vector3 axis = end - start;
		const float length = Vector3::Length(axis);
		if (length < 1e-5f) {   // 長さが無ければただの球
			AddSphere(start, radius, color, thickness, segments);
			return;
		}

		// 軸方向 w と、それに直交する u / v を作る
		const Vector3 w = axis / length;
		const Vector3 helper = (std::abs(w.y) < 0.99f) ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
		const Vector3 u = Vector3::Normalize(Vector3::Cross(helper, w));
		const Vector3 v = Vector3::Cross(w, u);

		const int half = (std::max)(segments / 2, 2);
		constexpr float kPi = kTwoPi * 0.5f;

		// 両端の輪
		AddCircle(start, u, v, radius, color, thickness, segments);
		AddCircle(end, u, v, radius, color, thickness, segments);

		// 側面の 4 本
		const Vector3 sides[4] = { u, -u, v, -v };
		for (const Vector3& s : sides) AddLine(start + s * radius, end + s * radius, color, thickness);

		// 両端の半球 (u 方向と v 方向の 2 枚の半円ずつ)
		//   end 側は +w に膨らむ半円、start 側は -w に膨らむ半円
		AddArc(end, u, w, radius, 0.0f, kPi, color, thickness, half);
		AddArc(end, v, w, radius, 0.0f, kPi, color, thickness, half);
		AddArc(start, u, -w, radius, 0.0f, kPi, color, thickness, half);
		AddArc(start, v, -w, radius, 0.0f, kPi, color, thickness, half);
	}

	// ============================================================
	// BuildVertices ― 線 1 本 → クリップ座標の頂点
	//   太線は、画面上で線に垂直な向きへ thickness / 2 ピクセルずつ広げた四角形にする。
	//   ピクセル → NDC の変換で幅を決めてから w を掛け戻すので、遠近に関係なく同じ太さになる
	// ============================================================
	size_t LineRenderer::BuildVertices(const LineCommand& line, VertexData* out) const {
		ClipPos a = ToClip(line.start, viewProjection_);
		ClipPos b = ToClip(line.end, viewProjection_);

		// カメラの後ろに出た分を切り落とす
		if (a.w < kMinClipW && b.w < kMinClipW) return 0;
		if (a.w < kMinClipW) a = Lerp(a, b, (kMinClipW - a.w) / (b.w - a.w));
		else if (b.w < kMinClipW) b = Lerp(b, a, (kMinClipW - b.w) / (a.w - b.w));

		if (!IsThick(line.thickness)) {
			out[0] = MakeVertex(a);
			out[1] = MakeVertex(b);
			return 2;
		}

		const RenderTexture& target = Renderer::GetInstance()->GetSceneTexture();
		const float width = static_cast<float>((std::max)(target.GetWidth(), 1u));
		const float height = static_cast<float>((std::max)(target.GetHeight(), 1u));

		// 画面上 (ピクセル) での線の向き
		const float ax = a.x / a.w, ay = a.y / a.w;
		const float bx = b.x / b.w, by = b.y / b.w;
		float dx = (bx - ax) * width * 0.5f;
		float dy = (by - ay) * height * 0.5f;
		const float lengthPx = std::sqrt(dx * dx + dy * dy);
		if (lengthPx > 1e-6f) { dx /= lengthPx; dy /= lengthPx; } else { dx = 1.0f; dy = 0.0f; }

		// 半分の太さ (ピクセル) を NDC に直した、横方向 (side) と線の向き (along) のずらし量。
		// 線の向きにも少し伸ばして、つなぎ目に隙間ができないようにする
		const float halfPx = line.thickness * 0.5f;
		const float sideX = -dy * halfPx * 2.0f / width, sideY = dx * halfPx * 2.0f / height;
		const float alongX = dx * halfPx * 2.0f / width, alongY = dy * halfPx * 2.0f / height;

		auto offset = [](const ClipPos& p, float ndcX, float ndcY) {
			return ClipPos{ p.x + ndcX * p.w, p.y + ndcY * p.w, p.z, p.w };
		};
		const ClipPos a0 = offset(a, -alongX - sideX, -alongY - sideY);
		const ClipPos a1 = offset(a, -alongX + sideX, -alongY + sideY);
		const ClipPos b0 = offset(b, alongX - sideX, alongY - sideY);
		const ClipPos b1 = offset(b, alongX + sideX, alongY + sideY);

		out[0] = MakeVertex(a0); out[1] = MakeVertex(a1); out[2] = MakeVertex(b1);
		out[3] = MakeVertex(a0); out[4] = MakeVertex(b1); out[5] = MakeVertex(b0);
		return 6;
	}

	// ============================================================
	// Flush ― 色と太さの種類ごとにまとめて描く
	// ============================================================
	void LineRenderer::Flush() {
		if (!initialized_ || !hasCamera_ || lines_.empty()) {
			lines_.clear();
			hasCamera_ = false;
			return;
		}

		// 同じ色・同じ太さの種類が並ぶように並べ替える (順番が変わっても見た目は同じ)
		std::vector<size_t> order(lines_.size());
		std::iota(order.begin(), order.end(), size_t{ 0 });
		std::stable_sort(order.begin(), order.end(), [&](size_t l, size_t r) {
			const LineCommand& a = lines_[l];
			const LineCommand& b = lines_[r];
			if (IsThick(a.thickness) != IsThick(b.thickness)) return IsThick(a.thickness) < IsThick(b.thickness);
			if (a.color.x != b.color.x) return a.color.x < b.color.x;
			if (a.color.y != b.color.y) return a.color.y < b.color.y;
			if (a.color.z != b.color.z) return a.color.z < b.color.z;
			return a.color.w < b.color.w;
		});

		auto* dx = DirectXCommon::GetInstance();
		auto cmd = dx->GetCommandList();
		const auto& pipeline = dx->GetObject3DPipeline();

		D3D12_VERTEX_BUFFER_VIEW vbv{};
		vbv.BufferLocation = vertexResource_->GetGPUVirtualAddress();
		vbv.SizeInBytes = static_cast<UINT>(sizeof(VertexData) * maxVertices_);
		vbv.StrideInBytes = sizeof(VertexData);

		cmd->SetGraphicsRootSignature(pipeline.rootSignature.Get());
		cmd->IASetVertexBuffers(0, 1, &vbv);
		cmd->SetGraphicsRootConstantBufferView(1, identityResource_->GetGPUVirtualAddress());   // World
		cmd->SetGraphicsRootDescriptorTable(2, TextureManager::GetInstance()->GetGPUSRVHandle(whiteTexture_));
		cmd->SetGraphicsRootConstantBufferView(3, light_->GetConstBuffer()->GetGPUVirtualAddress());
		cmd->SetGraphicsRootConstantBufferView(4, identityResource_->GetGPUVirtualAddress());   // ViewProjection
		cmd->SetGraphicsRootConstantBufferView(5, identityResource_->GetGPUVirtualAddress());   // PS b2: Camera (鏡面反射用のカメラ位置)

		size_t vertexCount = 0;
		size_t batchCount = 0;
		bool overflow = false;
		size_t i = 0;
		while (i < order.size()) {
			// [i, end) が同じ色・同じ太さの種類
			const LineCommand& first = lines_[order[i]];
			size_t end = i + 1;
			while (end < order.size() && SameBatch(first.color, first.thickness, lines_[order[end]].color, lines_[order[end]].thickness)) ++end;

			if (batchCount >= maxBatches_) { overflow = true; break; }

			const size_t batchStart = vertexCount;
			for (size_t k = i; k < end; ++k) {
				if (vertexCount + 6 > maxVertices_) { overflow = true; break; }
				vertexCount += BuildVertices(lines_[order[k]], vertexData_ + vertexCount);
			}

			const size_t batchVertices = vertexCount - batchStart;
			if (batchVertices > 0) {
				// この描画の色 (ライティングなし、UV 変換なし)
				Material* material = reinterpret_cast<Material*>(materialData_ + kMaterialStride * batchCount);
				*material = Material{};
				material->color = first.color;
				material->enableLighting = 0;
				material->uvTransform = Matrix4x4::MakeIdentity();

				const bool thick = IsThick(first.thickness);
				cmd->SetPipelineState(thick ? dx->GetThickLinePipelineState().Get() : dx->GetLinePipelineState().Get());
				cmd->IASetPrimitiveTopology(thick ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST : D3D_PRIMITIVE_TOPOLOGY_LINELIST);
				cmd->SetGraphicsRootConstantBufferView(0,
					materialResource_->GetGPUVirtualAddress() + kMaterialStride * batchCount);
				cmd->DrawInstanced(static_cast<UINT>(batchVertices), 1, static_cast<UINT>(batchStart), 0);
				++batchCount;
			}
			if (overflow) break;
			i = end;
		}

		// 後の描画のために、いつもの Object3D 用の設定に戻しておく
		cmd->SetPipelineState(pipeline.pipelineState.Get());
		cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (overflow && !warnedOverflow_) {
			std::printf("[LineRenderer] 1 フレームに描ける線の上限を超えたので、一部を描いていません (頂点 %zu / 描画 %zu)\n",
				maxVertices_, maxBatches_);
			warnedOverflow_ = true;
		}

		lines_.clear();
		hasCamera_ = false;
	}

} // namespace EGGEngine
