#pragma once
#include <wrl.h>
#include "ResourceFunc.h"
#include "D3D12System.h"
#include "Structured.h"

struct DirectionalLight {
	Vector4 color;// ライトの色
	Vector3 direction;// ライトの向き
	float intensity;// 輝度
	int shadowType;// シャドウの種類
};

// LightはLightManagerに持たせてそいつをSingletonで扱う
class DirectionalLightManager
{
public:
	DirectionalLightManager(Fngine* engine) : p_engine_(engine){}
	//DirectionalLightManager() = default;
	~DirectionalLightManager() = default;

public:
	// 初期化処理
	void Initialize(uint32_t maxCounts);

	void DrawUI();

	// Resourceとして使用する
	void BindResource(uint32_t slot);

	void BindComputeResource(uint32_t srvSlot, uint32_t countSlot);

	// 使用するLightの追加
	uint32_t AddLight(const DirectionalLight& light);

	uint32_t AddLight();

	const DirectionalLight& GetLight(uint32_t index);

	uint32_t GetActiveCount()const { return activeCount_; }
private:
	// エンジン
	Fngine* p_engine_;

	// データ
	std::unique_ptr<Structured<DirectionalLight>>dataList_;

	// カウント
	uint32_t activeCount_ = 0;
}; 