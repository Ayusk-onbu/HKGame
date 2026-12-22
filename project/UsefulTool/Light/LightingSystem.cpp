#include "LightingSystem.h"
#include "Fngine.h"

void LightingSystem::Initialize(Fngine* engine) {
	p_engine_ = engine;

	// 作成
	directionalLights_ = std::make_unique<DirectionalLightManager>(p_engine_);
	directionalLights_->Initialize(3);
	DirectionalLight defaultLight{};
	defaultLight.color = { 1.0f, 1.0f, 1.0f, 1.0f };
	defaultLight.direction = { -0.23f, -1.0f, 0.36f }; // 光の進む向き（後述のHLSLで反転して使用）
	defaultLight.intensity = 1.0f;
	defaultLight.shadowType = 2;
	directionalLights_->AddLight(defaultLight);
}

void LightingSystem::DrawUI() {
#ifdef USE_IMGUI
	if (ImGui::Begin("Lighting System")) {
		if (directionalLights_) {
			if (ImGui::CollapsingHeader("Directional Lights", ImGuiTreeNodeFlags_DefaultOpen)) {
				directionalLights_->DrawUI();
			}
		}

		// 将来 PointLightManager や SpotLightManager を追加したらここに並べる
	}
	ImGui::End();
#endif // USE_IMGUI
}