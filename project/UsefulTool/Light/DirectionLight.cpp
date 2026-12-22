#include "DirectionLight.h"
#include "Fngine.h"
#include "ImGuiManager.h"

void DirectionalLightManager::Initialize(uint32_t maxLights) {
    dataList_ = std::make_unique<Structured<DirectionalLight>>(p_engine_);
    dataList_->Initialize(maxLights);
    activeCount_ = 0;
}

void DirectionalLightManager::DrawUI() {
#ifdef USE_IMGUI
	if (!dataList_) return;

	uint32_t maxLights = dataList_->GetNumElements();
	ImGui::Text("Active Lights: %u / %u", activeCount_, maxLights);

	// ライト追加ボタン（上限未満のとき有効）
	if (activeCount_ < maxLights) {
		if (ImGui::Button("+ Add Directional Light")) {
			AddLight();
		}
	}
	else {
		ImGui::TextDisabled("Max light capacity reached.");
	}

	ImGui::Separator();

	DirectionalLight* lights = dataList_->GetMappedData();

	// 登録されているライトを一覧表示
	for (uint32_t i = 0; i < activeCount_; ++i) {
		// ImGuiのID衝突を防ぐためインデックスをPush
		ImGui::PushID(static_cast<int>(i));

		std::string label = "Directional Light [" + std::to_string(i) + "]";
		if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {

			// 色 (RGBA)
			ImGui::ColorEdit4("Color", &lights[i].color.x);

			// 向き (XYZ)
			if (ImGui::DragFloat3("Direction", &lights[i].direction.x, 0.01f, -1.0f, 1.0f)) {
				// ゼロベクトルにならないようにしつつ正規化したい場合はここで処理可能
			}
			ImGui::SameLine();
			if (ImGui::Button("Normalize")) {
				float len = std::sqrt(
					lights[i].direction.x * lights[i].direction.x +
					lights[i].direction.y * lights[i].direction.y +
					lights[i].direction.z * lights[i].direction.z
				);
				if (len > 0.0001f) {
					lights[i].direction.x /= len;
					lights[i].direction.y /= len;
					lights[i].direction.z /= len;
				}
				else {
					lights[i].direction = { 0.0f, -1.0f, 0.0f };
				}
			}

			// 輝度
			ImGui::DragFloat("Intensity", &lights[i].intensity, 0.05f, 0.0f, 20.0f);

			// シャドウ種類（コンボボックスで分かりやすく選択）
			const char* shadowTypes[] = { "0: None (影なし)", "1: Hard Shadow", "2: Soft / RT Shadow" };
			ImGui::Combo("Shadow Type", &lights[i].shadowType, shadowTypes, IM_ARRAYSIZE(shadowTypes));

			ImGui::TreePop();
		}

		ImGui::PopID();
	}
#endif // USE_IMGUI
}

// ライトの追加
uint32_t DirectionalLightManager::AddLight(const DirectionalLight& light) {
    if (activeCount_ >= dataList_->GetNumElements()) {
        return UINT32_MAX; // キャパシティオーバー
    }

    uint32_t index = activeCount_;
    // 戻り値の T* ポインタ経由で配列のように直接設定
    dataList_->GetMappedData()[index] = light;
    activeCount_++;

    return index;
}

uint32_t DirectionalLightManager::AddLight() {
    if (activeCount_ >= dataList_->GetNumElements()) {
        return UINT32_MAX; // キャパシティオーバー
    }

    DirectionalLight data;
    data.direction = {};
    data.color = { 1.0f,1.0f,1.0f,1.0f };
    data.intensity = 1.0f;
    data.shadowType = 2;

    uint32_t index = activeCount_;
    // 戻り値の T* ポインタ経由で配列のように直接設定
    dataList_->GetMappedData()[index] = data;
    activeCount_++;

    return index;
}

// 既存ライトの更新（参照を取得して直接編集）
const DirectionalLight& DirectionalLightManager::GetLight(uint32_t index) {
    return dataList_->GetMappedData()[index];
}

// CommandList へ描画設定（SRVのバインド）
void DirectionalLightManager::BindResource(uint32_t rootParameterIndex) {
    auto commandList = p_engine_->GetCommand().GetList().GetList().Get();

    commandList->SetGraphicsRootDescriptorTable(
        rootParameterIndex,
        dataList_->GetSRVHandleGPU()
    );

    commandList->SetGraphicsRoot32BitConstant(rootParameterIndex + 1, activeCount_, 0);
}

void DirectionalLightManager::BindComputeResource(uint32_t srvSlot, uint32_t countSlot) {
    auto commandList = p_engine_->GetCommand().GetList().GetList().Get();

    commandList->SetComputeRootDescriptorTable(
        srvSlot,
        dataList_->GetSRVHandleGPU()
    );

    commandList->SetComputeRoot32BitConstant(countSlot, activeCount_, 0);
}