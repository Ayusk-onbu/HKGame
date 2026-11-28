#pragma once
#include "../Base/PrimitiveBaseModel.h"
#include "WorldTransform.h"
#include "TextureManager.h"
#include "VertexData.h"
#include <string>

enum class SPRITE_ANCHOR_TYPE {
	LeftTop,
	RightTop,
	LeftBottom,
	RightBottom,
	LeftMiddle,
	RightMiddle,
	Middle
};

enum class SPRITE_VIEW_TYPE {
	UI,     // 2D正射影 (DrawUI)
	Object  // 3D透視投影 (DrawCamera)
};

// GPUへ送る1インスタンス分のデータ (StructuredBuffer用)
struct SpriteForGPU {
	Matrix4x4 WVP;
	Matrix4x4 World;
	Matrix4x4 uvTransform;
	Vector4 color;
	uint32_t textureIndex; // Bindless用 SRV Index
	float padding[3];      // 16バイトアライメント
};

// 呼び出し側が AddInstance() に渡す設定データ
struct SpriteInstanceData {
	WorldTransform worldTransform;
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	std::string textureName = "GridLine";

	SPRITE_ANCHOR_TYPE anchorType = SPRITE_ANCHOR_TYPE::Middle;
	SPRITE_VIEW_TYPE viewType = SPRITE_VIEW_TYPE::UI;

	bool isFlipX = false;
	bool isFlipY = false;

	// 描画サイズ（{0, 0} のままならテクスチャの元サイズを自動使用）
	Vector2 size = { 0.0f, 0.0f };

	// UV切り出し設定（useCustomUV = false なら画像全体を使用）
	bool useCustomUV = false;
	Vector2 uvLeftTop = { 0.0f, 0.0f };
	Vector2 uvSize = { 0.0f, 0.0f };
};

std::vector<VertexData> MakeSpriteVertices();

std::vector<uint32_t> MakeSpriteIndices();

class SpriteModel
	: public PrimitiveBaseModel<SpriteForGPU, SpriteInstanceData>
{
public:
	void Initialize(Fngine* engine, uint32_t numInstance) override;

private:
	SpriteForGPU ConvertToGPUData(const SpriteInstanceData& data) override;
	Vector2 GetAnchorOffset(SPRITE_ANCHOR_TYPE type) const;

private:
	// 共有の単位Quadメッシュ（0.0 ～ 1.0 の正方形）
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
	D3D12_INDEX_BUFFER_VIEW indexBufferView_{};
};