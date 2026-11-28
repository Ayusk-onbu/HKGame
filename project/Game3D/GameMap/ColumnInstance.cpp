#include "ColumnInstance.h"
#include "DrawManager.h"

void ColumnInstance::Update() {
    DrawImGui(0);
    transform_.LocalToWorld();
    uvTransform_.LocalToWorld();

    ColumnObjectData data;
    data.worldTransform = transform_;
    data.uvTransform = uvTransform_;
    data.color = color_;
    data.colorTextureName = colorTextureName;
    data.normalTextureName = normalTextureName;

    DrawManager::GetInstance()->GetColumn()->AddInstance(data);
}

void ColumnInstance::DrawImGui(int id) {
#ifdef USE_IMGUI
    {
        std::string label = "Column_" + std::to_string(id);
        if (ImGui::TreeNode(label.c_str())) {
            // 位置・回転・スケールの変更
            transform_.DrawImGui();

            uvTransform_.DrawImGui("UV");

            // 色の変更
            ImGui::ColorEdit4("Color", &color_.x);

            ImGui::TreePop();
        }
    }
#endif // USE_IMGUI
}