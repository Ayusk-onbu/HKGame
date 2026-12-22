#include "SpriteModel.h"
#include "CameraSystem.h"
#include "ModelManager.h"

std::vector<VertexData> MakeSpriteVertices() {
	return {
		{ { 0.0f, 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } },
		// 左上
		{ { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } },
		// 右下
		{ { 1.0f, 1.0f, 0.0f, 1.0f }, { 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } },
		// 右上
		{ { 1.0f, 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } },
	};
}

std::vector<uint32_t> MakeSpriteIndices() {
	return{
		0, 1, 2,
		1, 3, 2
	};
}

void SpriteModel::Initialize(Fngine* engine, uint32_t numInstance) {
	PrimitiveBaseModel::Initialize(engine, numInstance);

	useModelName_ = "Sprite";

	SetCommand = [this]() {
		if (instanceDataList_.empty()) return;
		auto commandList = p_engine_->GetCommand().GetList().GetList();
		auto& object = ModelManager::GetInstance()->LoadObjectData(useModelName_);

		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		auto& pso = PSOManager::GetInstance()->GetPSO("SpriteInstanced");
		commandList->SetGraphicsRootSignature(pso.GetRootSignature().GetRS().Get());
		commandList->SetPipelineState(pso.GetGPS().Get());

		commandList->IASetVertexBuffers(0, 1, &object.GetVertexBufferView());
		commandList->IASetIndexBuffer(&object.GetIndexBufferView());

		commandList->SetGraphicsRootDescriptorTable(0, instancingBuffer_->GetSRVHandleGPU());

		commandList->DrawIndexedInstanced(object.GetIndexCount(), UINT(instanceDataList_.size()), 0, 0, 0);
		};
}

Vector2 SpriteModel::GetAnchorOffset(SPRITE_ANCHOR_TYPE type) const {
	switch (type) {
	case SPRITE_ANCHOR_TYPE::LeftTop:     return { 0.0f, 0.0f };
	case SPRITE_ANCHOR_TYPE::LeftBottom:  return { 0.0f, 1.0f };
	case SPRITE_ANCHOR_TYPE::LeftMiddle:  return { 0.0f, 0.5f };
	case SPRITE_ANCHOR_TYPE::RightTop:    return { 1.0f, 0.0f };
	case SPRITE_ANCHOR_TYPE::RightBottom: return { 1.0f, 1.0f };
	case SPRITE_ANCHOR_TYPE::RightMiddle: return { 1.0f, 0.5f };
	case SPRITE_ANCHOR_TYPE::Middle:
	default:                              return { 0.5f, 0.5f };
	}
}

SpriteForGPU SpriteModel::ConvertToGPUData(const SpriteInstanceData& data) {
	SpriteForGPU gpuData{};

	const auto& tex = TextureManager::GetInstance()->GetTexture(data.textureName);
	Vector2 texSize = tex.GetSize();

	// 描画サイズの決定（未指定ならテクスチャの元サイズを使用）
	Vector2 drawSize = (data.size.x > 0.0f && data.size.y > 0.0f) ? data.size : texSize;

	// アンカーオフセットとサイズ・フリップをローカル行列に焼き込む
	Vector2 anchor = GetAnchorOffset(data.anchorType);
	float scaleX = drawSize.x * (data.isFlipX ? -1.0f : 1.0f);
	float scaleY = drawSize.y * (data.isFlipY ? -1.0f : 1.0f);

	// アンカー基準にずらしてから拡大するローカル行列
	Matrix4x4 anchorOffsetMat = Matrix4x4::Make::Translate({ -anchor.x, -anchor.y, 0.0f });
	Matrix4x4 sizeScaleMat = Matrix4x4::Make::Scale({ scaleX, scaleY, 1.0f });
	Matrix4x4 localSpriteMat = Matrix4x4::Multiply(anchorOffsetMat, sizeScaleMat);

	// ユーザーの WorldTransform と合成
	Matrix4x4 finalWorld = Matrix4x4::Multiply(localSpriteMat, data.worldTransform.GetMatWorld());

	// UI (2D) か Object (3D) かで行列を分岐
	auto* camera = CameraSystem::GetInstance()->GetActiveCamera();
	gpuData.WVP = (data.viewType == SPRITE_VIEW_TYPE::UI)
		? camera->DrawUI(finalWorld)
		: camera->DrawCamera(finalWorld);

	gpuData.World = finalWorld;
	gpuData.color = data.color;
	gpuData.textureIndex = tex.GetSrvIndex();

	// 4. UV切り出し行列の計算（頂点バッファを書き換えずにUV矩形を実現）
	if (data.useCustomUV && texSize.x > 0.0f && texSize.y > 0.0f) {
		float uScale = data.uvSize.x / texSize.x;
		float vScale = data.uvSize.y / texSize.y;
		float uOffset = data.uvLeftTop.x / texSize.x;
		float vOffset = data.uvLeftTop.y / texSize.y;

		Matrix4x4 uvScaleMat = Matrix4x4::Make::Scale({ uScale, vScale, 1.0f });
		Matrix4x4 uvTransMat = Matrix4x4::Make::Translate({ uOffset, vOffset, 0.0f });
		gpuData.uvTransform = Matrix4x4::Multiply(uvScaleMat, uvTransMat);
	}
	else {
		gpuData.uvTransform = Matrix4x4::Make::Identity();
	}

	return gpuData;
}