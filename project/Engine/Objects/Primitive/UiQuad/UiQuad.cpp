#include "UiQuad.h"
#include "CameraSystem.h"
#include <algorithm>

void UiQuadDrawer::Initialize(Fngine* engine, uint32_t numInstance) {
    PrimitiveBaseModel::Initialize(engine, numInstance);

    SetCommand = [this]() {
        if (instanceDataList_.empty()) return;

        auto commandList = p_engine_->GetCommand().GetList().GetList().Get();
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        uint32_t count3D = 0;
        for (const auto& inst : instanceDataList_) {
            if (inst.is3D) ++count3D;
            else break;
        }
        uint32_t count2D = static_cast<uint32_t>(instanceDataList_.size()) - count3D;

        // 1. 3D パネルを一括描画（1 DrawCall）
        if (count3D > 0) {
            auto& pso3D = PSOManager::GetInstance()->GetPSO("UiQuad3D");
            commandList->SetGraphicsRootSignature(pso3D.GetRootSignature().GetRS().Get());
            commandList->SetPipelineState(pso3D.GetGPS().Get());
            commandList->SetGraphicsRootDescriptorTable(0, instancingBuffer_->GetSRVHandleGPU());
            commandList->SetGraphicsRoot32BitConstant(1, 0, 0);
            commandList->DrawInstanced(6, count3D, 0, 0);
        }

        // 2. 2D パネルを一括描画（1 DrawCall）
        if (count2D > 0) {
            auto& pso2D = PSOManager::GetInstance()->GetPSO("UiQuad");
            commandList->SetGraphicsRootSignature(pso2D.GetRootSignature().GetRS().Get());
            commandList->SetPipelineState(pso2D.GetGPS().Get());
            commandList->SetGraphicsRootDescriptorTable(0, instancingBuffer_->GetSRVHandleGPU());
            commandList->SetGraphicsRoot32BitConstant(1, count3D, 0);
            commandList->DrawInstanced(6, count2D, 0, 0);
        }
        };
}

void UiQuadDrawer::DrawQuad2D(
    const Vector2& position,
    const Vector2& size,
    const UiQuadStyle& style,
    float rotationRad,
    UiPivot pivot,
    int layer) {
    UiQuadInstanceData inst{};
    inst.WVP = Make2DWVP(position, rotationRad);
    if (pivot == UiPivot::Center) {
        inst.localRect = { -size.x * 0.5f, -size.y * 0.5f, size.x, size.y };
    }
    else {
        inst.localRect = { 0.0f, 0.0f, size.x, size.y };
    }
    Vector4 bottomCol = (style.colorBottom.w < 0.0f) ? style.color : style.colorBottom;
    inst.uvRect = style.uvRect;
    inst.colorTop = style.color;
    inst.colorBottom = bottomCol;
    inst.textureIndex = style.textureIndex;
    inst.borderColor = style.borderColor;
    inst.cornerRadius = style.cornerRadius;
    inst.borderWidth = style.borderWidth;
    inst.layer = layer;
    inst.is3D = false;

    AddInstance(inst);
}

void UiQuadDrawer::DrawQuad3D(
    const WorldTransform& worldTransform,
    const Vector2& size,
    const UiQuadStyle& style,
    UiPivot pivot,
    int layer) {
    DrawQuad3D(worldTransform.GetMatWorld(), size, style, pivot, layer);
}

void UiQuadDrawer::DrawQuad3D(
    const Matrix4x4& worldMatrix,
    const Vector2& size,
    const UiQuadStyle& style,
    UiPivot pivot,
    int layer) {
    auto* camera = CameraSystem::GetInstance()->GetActiveCamera();
    if (!camera) return;

    UiQuadInstanceData inst{};
    inst.WVP = camera->DrawCamera(worldMatrix);
    if (pivot == UiPivot::Center) {
        // 3D空間は Y軸上向きなので height を負にして左上->右下の方向を揃える
        inst.localRect = { -size.x * 0.5f, size.y * 0.5f, size.x, -size.y };
    }
    else {
        inst.localRect = { 0.0f, 0.0f, size.x, -size.y };
    }
    Vector4 bottomCol = (style.colorBottom.w < 0.0f) ? style.color : style.colorBottom;
    inst.uvRect = style.uvRect;
    inst.colorTop = style.color;
    inst.colorBottom = bottomCol;
    inst.textureIndex = style.textureIndex;
    inst.borderColor = style.borderColor;
    inst.cornerRadius = style.cornerRadius;
    inst.borderWidth = style.borderWidth;
    inst.layer = layer;
    inst.is3D = true;

    AddInstance(inst);
}

Matrix4x4 UiQuadDrawer::Make2DWVP(const Vector2& position, float rotationRad) const {
    Matrix4x4 rotMat = Matrix4x4::Make::RotateZ(rotationRad);
    Matrix4x4 transMat = Matrix4x4::Make::Translate({ position.x, position.y, 0.0f });
    Matrix4x4 world2D = Matrix4x4::Multiply(rotMat, transMat);

    Matrix4x4 ortho2D = Matrix4x4::Make::OrthoGraphic(
        0.0f, 0.0f, screenSize_.x, screenSize_.y, 0.0f, 1.0f
    );

    return Matrix4x4::Multiply(world2D, ortho2D);
}

void UiQuadDrawer::SortInstances() {
    std::stable_sort(instanceDataList_.begin(), instanceDataList_.end(),
        [](const UiQuadInstanceData& a, const UiQuadInstanceData& b) {
            if (a.is3D != b.is3D) {
                return a.is3D > b.is3D;
            }
            return a.layer < b.layer;
        });
}

UiQuadInstanceForGPU UiQuadDrawer::ConvertToGPUData(const UiQuadInstanceData& data) {
    UiQuadInstanceForGPU gpu{};
    gpu.WVP = data.WVP;
    gpu.localRect = data.localRect;
    gpu.uvRect = data.uvRect;
    gpu.colorTop = data.colorTop;
    gpu.colorBottom = data.colorBottom;
    gpu.borderColor = data.borderColor;
    gpu.cornerRadius = data.cornerRadius;
    gpu.borderWidth = data.borderWidth;
    gpu.textureIndex = data.textureIndex;
    return gpu;
}