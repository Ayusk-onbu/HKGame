#include "MtsdfTextDrawer.h"
#include "ResourceFunc.h"
#include "CameraSystem.h"
#include <algorithm>
#include <cmath>

void MtsdfTextDrawer::Initialize(Fngine* engine, uint32_t numInstance) {
    PrimitiveBaseModel::Initialize(engine, numInstance);

    auto device = p_engine_->GetD3D12System().GetDevice().Get();

    // PS用定数バッファ（pxRange / 影設定）
    globalCBResource_ = CreateBufferResource(device, sizeof(TextGlobalCBData));
    globalCBResource_->Map(0, nullptr, reinterpret_cast<void**>(&globalCBData_));
    globalCBData_->pxRange = 6.0f;
    globalCBData_->shadowEnabled = 1.0f;
    globalCBData_->shadowOffset = { -0.0007f, -0.0007f };
    globalCBData_->shadowColor = { 0.0f, 0.0f, 0.0f, 0.5f };

    // MainPass 用描画コマンドの登録
    SetCommand = [this]() {
        if (instanceDataList_.empty()) return;

        auto commandList = p_engine_->GetCommand().GetList().GetList().Get();

        // このフレームで新しく登場した文字があれば GPU テクスチャへ転送
        atlas_.FlushUploads(commandList);

        uint32_t count3D = 0;
        for (const auto& inst : instanceDataList_) {
            if (inst.is3D) {
                ++count3D;
            }
            else {
                break;
            }
        }
        uint32_t count2D = static_cast<uint32_t>(instanceDataList_.size()) - count3D;

        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        // --- 1. 3D ワールドテキストの描画（開始インデックス: 0） ---
        if (count3D > 0) {
            auto& pso3D = PSOManager::GetInstance()->GetPSO("MtsdfText3D");
            commandList->SetGraphicsRootSignature(pso3D.GetRootSignature().GetRS().Get());
            commandList->SetPipelineState(pso3D.GetGPS().Get());

            commandList->SetGraphicsRootDescriptorTable(0, instancingBuffer_->GetSRVHandleGPU());
            commandList->SetGraphicsRootDescriptorTable(1, atlas_.GetHandleGPU());
            commandList->SetGraphicsRoot32BitConstant(2, 0, 0); // gBaseInstanceIndex = 0
            commandList->SetGraphicsRootConstantBufferView(3, globalCBResource_->GetGPUVirtualAddress());

            commandList->DrawInstanced(6, count3D, 0, 0);
        }

        // --- 2. 2D UIテキストの描画（開始インデックス: count3D） ---
        if (count2D > 0) {
            auto& pso2D = PSOManager::GetInstance()->GetPSO("MtsdfText");
            commandList->SetGraphicsRootSignature(pso2D.GetRootSignature().GetRS().Get());
            commandList->SetPipelineState(pso2D.GetGPS().Get());

            commandList->SetGraphicsRootDescriptorTable(0, instancingBuffer_->GetSRVHandleGPU());
            commandList->SetGraphicsRootDescriptorTable(1, atlas_.GetHandleGPU());
            commandList->SetGraphicsRoot32BitConstant(2, count3D, 0); // gBaseInstanceIndex = count3D
            commandList->SetGraphicsRootConstantBufferView(3, globalCBResource_->GetGPUVirtualAddress());

            commandList->DrawInstanced(6, count2D, 0, 0);
        }
        };
}

bool MtsdfTextDrawer::LoadFont(const std::string& fontFilePath, uint32_t atlasSize) {
    bool result = atlas_.Initialize(
        p_engine_->GetD3D12System().GetDevice().Get(),
        fontFilePath,
        atlasSize,
        48.0,
        6.0
    );
    if (result && globalCBData_) {
        globalCBData_->pxRange = atlas_.GetPxRange();
    }
    return result;
}

void MtsdfTextDrawer::DrawText2D(
    const std::string& utf8Text,
    const Vector2& position,
    float fontSize,
    const TextDrawStyle& style,
    float rotationRad,
    TextAlign align) {
    Matrix4x4 wvp = Make2DWVP(position, rotationRad);
    AddTextInternal(utf8Text, wvp, fontSize, style, align, false);
}

void MtsdfTextDrawer::DrawText3D(
    const std::string& utf8Text,
    const WorldTransform& worldTransform,
    float fontSize,
    const TextDrawStyle& style,
    TextAlign align) {
    DrawText3D(utf8Text, worldTransform.GetMatWorld(), fontSize, style, align);
}

void MtsdfTextDrawer::DrawText3D(
    const std::string& utf8Text,
    const Matrix4x4& worldMatrix,
    float fontSize,
    const TextDrawStyle& style,
    TextAlign align) {
    auto* camera = CameraSystem::GetInstance()->GetActiveCamera();
    if (!camera) return;

    Matrix4x4 wvp = camera->DrawCamera(worldMatrix);
    AddTextInternal(utf8Text, wvp, fontSize, style, align, true);
}

void MtsdfTextDrawer::AddTextInternal(
    const std::string& utf8Text,
    const Matrix4x4& wvp,
    float fontSize,
    const TextDrawStyle& style,
    TextAlign align,
    bool is3D) {
    auto codepoints = MtsdfFont::DecodeUtf8(utf8Text);
    if (codepoints.empty()) return;

    // 1. 事前に文字をキャッシュ登録しつつ、各行の横幅を計算（中央揃え・右揃え用）
    std::vector<float> lineWidths;
    float currentLineWidth = 0.0f;
    for (char32_t cp : codepoints) {
        if (cp == U'\r') continue;
        if (cp == U'\n') {
            lineWidths.push_back(currentLineWidth);
            currentLineWidth = 0.0f;
            continue;
        }
        const CachedGlyph* glyph = atlas_.GetOrAddGlyph(cp);
        if (glyph) {
            currentLineWidth += glyph->advance * fontSize;
        }
    }
    lineWidths.push_back(currentLineWidth);

    const auto& metrics = atlas_.GetFontMetrics();
    const float lineStep = static_cast<float>(metrics.lineHeight) * fontSize * style.lineSpacing;

    auto calcLineStartX = [&](size_t lineIndex) -> float {
        float w = (lineIndex < lineWidths.size()) ? lineWidths[lineIndex] : 0.0f;
        if (align == TextAlign::Center) return -w * 0.5f;
        if (align == TextAlign::Right)  return -w;
        return 0.0f;
        };

    size_t lineIdx = 0;
    float penX = calcLineStartX(lineIdx);

    // 2D(Y下向き) と 3D(Y上向き) で垂直基準を調整
    // 2D: 指定座標(0,0)が1行目の上端になるよう ascender 分だけ下げる
    // 3D: 指定座標(0,0,0)がベースライン(足元)基準
    float baselineY = is3D ? 0.0f : (static_cast<float>(metrics.ascender) * fontSize);

    for (char32_t cp : codepoints) {
        if (cp == U'\r') continue;
        if (cp == U'\n') {
            ++lineIdx;
            penX = calcLineStartX(lineIdx);
            baselineY += is3D ? -lineStep : lineStep;
            continue;
        }

        const CachedGlyph* glyph = atlas_.GetOrAddGlyph(cp);
        if (!glyph) continue;

        if (!glyph->isWhitespace) {
            float left = penX + glyph->planeLeft * fontSize;
            float right = penX + glyph->planeRight * fontSize;
            float top = 0.0f;
            float bottom = 0.0f;

            if (is3D) {
                // 3D空間は Y軸上向き
                top = baselineY + glyph->planeTop * fontSize;
                bottom = baselineY + glyph->planeBottom * fontSize;
            }
            else {
                // 2Dスクリーンは Y軸下向き
                top = baselineY - glyph->planeTop * fontSize;
                bottom = baselineY - glyph->planeBottom * fontSize;
            }

            GlyphInstanceData inst{};
            inst.WVP = wvp;
            inst.localRect = { left, top, right - left, bottom - top };
            inst.uvRect = { glyph->u0, glyph->v0, glyph->u1, glyph->v1 };
            inst.color = style.color;
            inst.outlineColor = style.outlineColor;
            inst.outlineWidth = style.outlineWidth;
            inst.is3D = is3D;

            AddInstance(inst);
        }

        penX += glyph->advance * fontSize;
    }
}

Matrix4x4 MtsdfTextDrawer::Make2DWVP(const Vector2& position, float rotationRad) const {
    Matrix4x4 rotMat = Matrix4x4::Make::RotateZ(rotationRad);
    Matrix4x4 transMat = Matrix4x4::Make::Translate({ position.x, position.y, 0.0f });
    Matrix4x4 world2D = Matrix4x4::Multiply(rotMat, transMat);

    Matrix4x4 ortho2D = Matrix4x4::Make::OrthoGraphic(
        0.0f, 0.0f, screenSize_.x, screenSize_.y, 0.0f, 1.0f
    );

    return Matrix4x4::Multiply(world2D, ortho2D);
}

void MtsdfTextDrawer::SetScreenSize(float width, float height) {
    screenSize_ = { width, height };
}

void MtsdfTextDrawer::SetDropShadow(bool enabled, const Vector4& color, const Vector2& uvOffset) {
    if (globalCBData_) {
        globalCBData_->shadowEnabled = enabled ? 1.0f : 0.0f;
        globalCBData_->shadowColor = color;
        globalCBData_->shadowOffset = uvOffset;
    }
}

void MtsdfTextDrawer::SortInstances() {
    // 3D(true) を先頭に、2D(false) を後ろにまとめる（同グループ内の描画順は維持）
    std::stable_partition(instanceDataList_.begin(), instanceDataList_.end(),
        [](const GlyphInstanceData& item) {
            return item.is3D;
        });
}

GlyphInstanceForGPU MtsdfTextDrawer::ConvertToGPUData(const GlyphInstanceData& data) {
    GlyphInstanceForGPU gpu{};
    gpu.WVP = data.WVP;
    gpu.localRect = data.localRect;
    gpu.uvRect = data.uvRect;
    gpu.color = data.color;
    gpu.outlineColor = data.outlineColor;
    gpu.outlineWidth = data.outlineWidth;
    return gpu;
}

float MtsdfTextDrawer::MeasureTextWidth(const std::string& utf8Text, float fontSize) {
    auto codepoints = MtsdfFont::DecodeUtf8(utf8Text);
    float maxWidth = 0.0f;
    float currentWidth = 0.0f;

    for (char32_t cp : codepoints) {
        if (cp == U'\r') continue;
        if (cp == U'\n') {
            maxWidth = (std::max)(maxWidth, currentWidth);
            currentWidth = 0.0f;
            continue;
        }
        const CachedGlyph* glyph = atlas_.GetOrAddGlyph(cp);
        if (glyph) {
            currentWidth += glyph->advance * fontSize;
        }
    }
    return (std::max)(maxWidth, currentWidth);
}