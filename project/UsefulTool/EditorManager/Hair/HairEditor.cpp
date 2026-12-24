#include "HairEditor.h"
#include "EventManager.h"
#include "FileSystem.h"
#include "MathUtils.h"
#include "DrawManager.h"
#include "ModelManager.h"
#include "SkinningManager.h"
#include "MyGui.h"

namespace {
    // レイと軸直線（origin + axisDir * t）の最近接パラメータ t を求めるヘルパー
    float ClosestAxisParamFromRay(const Ray& ray, const Vector3& axisOrigin, const Vector3& axisDir) {
        Vector3 w0 = {
            axisOrigin.x - ray.origin.x,
            axisOrigin.y - ray.origin.y,
            axisOrigin.z - ray.origin.z
        };
        float a = Dot(axisDir, axisDir);
        float b = Dot(axisDir, ray.direction);
        float c = Dot(ray.direction, ray.direction);
        float d = Dot(axisDir, w0);
        float e = Dot(ray.direction, w0);

        float denom = a * c - b * b;
        if (std::abs(denom) < 1e-6f) {
            return 0.0f;
        }
        return (b * e - c * d) / denom;
    }
}

// ========================================================
// 【　ここから始まる　～ DataBinding / EventManager ～　】
// ========================================================

HairGuideEditor::~HairGuideEditor() {
    UnregisterUI();
}

void HairGuideEditor::Initialize() {
    if (isUIInitialized_) return;

    EnsureScalpInitialized();
    RegisterInitialBindings();
    RegisterAllEvents();

    isUIInitialized_ = true;
}

void HairGuideEditor::UnregisterUI() {
    if (!isUIInitialized_) return;

    auto* hub = DataBindingHub::GetInstance();
    for (const auto& key : registeredBindKeys_) {
        hub->Unbind(key);
    }
    registeredBindKeys_.clear();

    auto* eventMgr = EventManager::GetInstance();
    for (const auto& [eventName, listenerId] : registeredEvents_) {
        eventMgr->Unsubscribe(eventName, listenerId);
    }
    registeredEvents_.clear();

    isUIInitialized_ = false;
}

void HairGuideEditor::RegisterInitialBindings() {
    auto* hub = DataBindingHub::GetInstance();
    auto bindGetter = [this, hub](const std::string& key, DataBindingHub::ValueGetter getter) {
        hub->BindGetter(key, std::move(getter));
        registeredBindKeys_.push_back(key);
        };
    auto zone = [this]() -> const ZoneStyleSetting& {
        return styleRecipe_.zones[static_cast<size_t>(selectedZone_)];
        };

    bindGetter("Hair.SelectedZoneIndex", [this]() -> BoundValue { return static_cast<float>(selectedZone_); });
    bindGetter("Hair.ZoneLength", [zone]() -> BoundValue { return zone().length; });

    // 基本 5 項目（そのまま正規化 Hermite 値に 1 対 1）
    bindGetter("Hair.H.RootLift", [zone]() -> BoundValue { return zone().hermite.rootOut.y; });
    bindGetter("Hair.H.MidOutward", [zone]() -> BoundValue { return zone().hermite.midPos.y; });
    bindGetter("Hair.H.TipOutward", [zone]() -> BoundValue { return zone().hermite.tipPos.y; });
    bindGetter("Hair.H.TipCurl", [zone]() -> BoundValue { return -zone().hermite.tipIn.y; }); // +内巻き / -外ハネ
    bindGetter("Hair.H.HeadSweep", [zone]() -> BoundValue { return zone().hermite.headSweepZ; });

    // 旧キー互換（既存 JSON の移行完了まで残せる）
    bindGetter("Hair.ZoneVolume", [zone]() -> BoundValue { return zone().hermite.rootOut.y; });
    bindGetter("Hair.ZoneCurl", [zone]() -> BoundValue { return -zone().hermite.tipIn.y; });
    bindGetter("Hair.ZoneforwardSweep", [zone]() -> BoundValue { return zone().hermite.headSweepZ; });

    bindGetter("Hair.GlobalThickness", [this]() -> BoundValue {
        return (hairSystem_ && hairSystem_->GetMaterialParameter())
            ? hairSystem_->GetMaterialParameter()->globalHairThickness : 0.32f;
        });
    bindGetter("Hair.BrushRadius", [this]() -> BoundValue { return stylingBrush_.GetConfig().radius; });
    bindGetter("Hair.BrushStrength", [this]() -> BoundValue { return stylingBrush_.GetConfig().strength; });
}

void HairGuideEditor::ApplyHairPresetColor(const Vector3& tipColor) {
    // 根元は毛先より少し暗めにして立体感を出す
    Vector3 rootColor = {
        tipColor.x * 0.45f,
        tipColor.y * 0.45f,
        tipColor.z * 0.45f
    };

    styleRecipe_.rootColor = rootColor;
    styleRecipe_.tipColor = tipColor;

    charaRootColor_[0] = rootColor.x; charaRootColor_[1] = rootColor.y; charaRootColor_[2] = rootColor.z;
    charaTipColor_[0] = tipColor.x;   charaTipColor_[1] = tipColor.y;   charaTipColor_[2] = tipColor.z;

    ApplyHairColorGradient(rootColor, tipColor);
}

void HairGuideEditor::RegisterAllEvents() {
    auto* eventMgr = EventManager::GetInstance();
    auto* hub = DataBindingHub::GetInstance();

    auto subscribeEvent = [this, eventMgr](const std::string& eventName, auto&& handler) {
        uint64_t id = eventMgr->Subscribe(eventName, std::forward<decltype(handler)>(handler));
        registeredEvents_.emplace_back(eventName, id);
        };

    // プリセット適用（現在の髪色を引き継いで再生成）
    auto applyPreset = [this](HairStyleRecipe newRecipe) {
        if (scalpMesh_.GetTriangles().empty()) {
            BuildScalpFromModelAndTexture("Naira", "HairSectionMask");
        }
        newRecipe.rootColor = styleRecipe_.rootColor;
        newRecipe.tipColor = styleRecipe_.tipColor;
        styleRecipe_ = std::move(newRecipe);
        RegenerateFromRecipe(0);
        };

    // --- 1. 髪型プリセット ---
    subscribeEvent("Hair_ApplyPreset_Bob", [applyPreset](const auto&) {
        applyPreset(HairStyleRecipe::CreatePresetBob());
        });
    subscribeEvent("Hair_ApplyPreset_Long", [applyPreset](const auto&) {
        applyPreset(HairStyleRecipe::CreatePresetLong());
        });
    subscribeEvent("Hair_ApplyPreset_ShortWolf", [applyPreset](const auto&) {
        applyPreset(HairStyleRecipe::CreatePresetShortWolf());
        });
    subscribeEvent("Hair_ApplyPreset_TwinTail", [applyPreset](const auto&) {
        applyPreset(HairStyleRecipe::CreatePresetTwinTail());
        });

    // --- 2. 髪色パレット ---
    subscribeEvent("Hair_SetColor_Black", [this](const auto&) { ApplyHairPresetColor({ 0.10f, 0.10f, 0.12f }); });
    subscribeEvent("Hair_SetColor_DarkBrown", [this](const auto&) { ApplyHairPresetColor({ 0.28f, 0.17f, 0.11f }); });
    subscribeEvent("Hair_SetColor_AshBrown", [this](const auto&) { ApplyHairPresetColor({ 0.48f, 0.40f, 0.34f }); });
    subscribeEvent("Hair_SetColor_Gold", [this](const auto&) { ApplyHairPresetColor({ 0.86f, 0.72f, 0.36f }); });
    subscribeEvent("Hair_SetColor_Silver", [this](const auto&) { ApplyHairPresetColor({ 0.84f, 0.86f, 0.90f }); });
    subscribeEvent("Hair_SetColor_Crimson", [this](const auto&) { ApplyHairPresetColor({ 0.68f, 0.16f, 0.18f }); });
    subscribeEvent("Hair_SetColor_Sakura", [this](const auto&) { ApplyHairPresetColor({ 0.90f, 0.62f, 0.70f }); });
    subscribeEvent("Hair_SetColor_Midnight", [this](const auto&) { ApplyHairPresetColor({ 0.16f, 0.24f, 0.46f }); });

    // --- 3. 画面モード切替（3Dスタイリングブラシの有効化・解除） ---
    subscribeEvent("Hair_EnterDetailMode", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 1; // Update() 内の 3Dスタイリングブラシ操作を有効化
        });
    subscribeEvent("Hair_ExitDetailMode", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 0; // 7ブロック自動生成タブへ戻す
        });

    // --- 4. 7ブロック部位セレクター・正規化 Hermite スライダー ---
    auto ensureScalp = [this]() {
        if (scalpMesh_.GetTriangles().empty()) {
            BuildScalpFromModelAndTexture("Naira", "HairSectionMask");
        }
        };
    auto curZone = [this]() -> ZoneStyleSetting& {
        return styleRecipe_.zones[static_cast<size_t>(selectedZone_)];
        };
    auto subHermite = [&](const std::string& evName, auto setter) {
        subscribeEvent(evName, [this, ensureScalp, curZone, setter](const auto& payload) {
            ensureScalp();
            setter(curZone().hermite, payload.Get<float>("value"));
            RegenerateFromRecipe(0);
            });
        };

    subscribeEvent("Hair_SelectZone", [this](const auto& payload) {
        int idx = static_cast<int>(payload.Get<float>("index"));
        selectedZone_ = static_cast<HairZoneId>(std::clamp(idx, 0, static_cast<int>(HairZoneId::Count) - 1));
        });
    subscribeEvent("Hair_ChangeZoneLength", [this, ensureScalp, curZone](const auto& payload) {
        ensureScalp();
        curZone().length = std::clamp(payload.Get<float>("value"), 0.03f, 0.65f);
        RegenerateFromRecipe(0);
        });

    auto bindHermiteSetter = [this, hub, ensureScalp, curZone](const std::string& key, auto setter) {
        hub->BindSetter(key, [this, ensureScalp, curZone, setter](const BoundValue& val) {
            float v = 0.0f;
            if (const float* pf = std::get_if<float>(&val)) v = *pf;
            else if (const int* pi = std::get_if<int>(&val)) v = static_cast<float>(*pi);
            else return;

            ensureScalp();
            setter(curZone().hermite, v);
            RegenerateFromRecipe(0);
            });
        };

    bindHermiteSetter("Hair.H.RootLift", [](auto& h, float v) { h.rootOut.y = std::clamp(v, 0.00f, 1.20f); });
    bindHermiteSetter("Hair.H.MidOutward", [](auto& h, float v) { h.midPos.y = std::clamp(v, -0.25f, 0.60f); });
    bindHermiteSetter("Hair.H.TipOutward", [](auto& h, float v) { h.tipPos.y = std::clamp(v, -0.40f, 0.60f); });
    bindHermiteSetter("Hair.H.TipCurl", [](auto& h, float v) { h.tipIn.y = -std::clamp(v, -1.20f, 1.20f); });
    bindHermiteSetter("Hair.H.HeadSweep", [](auto& h, float v) { h.headSweepZ = std::clamp(v, -1.00f, 1.00f); });

    // 旧イベント互換
    subHermite("Hair_ChangeZoneVolume", [](auto& h, float v) { h.rootOut.y = std::clamp(v, 0.00f, 1.20f); });
    subHermite("Hair_ChangeZoneCurl", [](auto& h, float v) { h.tipIn.y = -std::clamp(v, -1.20f, 1.20f); });
    subHermite("Hair_ChangeZoneforwardSweep", [](auto& h, float v) { h.headSweepZ = std::clamp(v, -1.00f, 1.00f); });

    // --- 5. 下部3Dブラシツールバー ---
    subscribeEvent("Hair_Brush_Cut", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 1;
        stylingBrush_.GetConfig().mode = HairBrushMode::Cut;
        });
    subscribeEvent("Hair_Brush_Comb", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 1;
        stylingBrush_.GetConfig().mode = HairBrushMode::Comb;
        });
    subscribeEvent("Hair_Brush_Smooth", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 1;
        stylingBrush_.GetConfig().mode = HairBrushMode::Smooth;
        });
    subscribeEvent("Hair_Brush_Inflate", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 1;
        stylingBrush_.GetConfig().mode = HairBrushMode::Volume;
        });
    subscribeEvent("Hair_Brush_Pinch", [this](const auto&) {
        currentMode_ = EditorMode::CharacterMake;
        charaSubTab_ = 1;
        stylingBrush_.GetConfig().mode = HairBrushMode::Pinch;
        });
    subscribeEvent("Hair_Brush_Undo", [this](const auto&) {
        if (!hairSystem_) return;
        // Cut を含むブラシ履歴を優先して戻し、なければコマンド履歴を戻す
        if (!stylingBrush_.Undo(hairSystem_)) {
            Undo();
        }
        });

    // ブラシ半径・強さ・ランダム再生成（UI拡張用）
    subscribeEvent("Hair_Brush_ChangeRadius", [this](const auto& payload) {
        stylingBrush_.GetConfig().radius = std::clamp(payload.Get<float>("value"), 0.010f, 0.120f);
        });
    subscribeEvent("Hair_Brush_ChangeStrength", [this](const auto& payload) {
        stylingBrush_.GetConfig().strength = std::clamp(payload.Get<float>("value"), 0.05f, 1.00f);
        });
    subscribeEvent("Hair_RegenerateRandom", [this](const auto&) {
        if (scalpMesh_.GetTriangles().empty()) {
            BuildScalpFromModelAndTexture("Naira", "HairSectionMask");
        }
        RegenerateFromRecipe(1);
        });
}

// ========================================================
// 【　ここまで呼んだ　～ DataBinding / EventManager ～　】
// ========================================================

bool HairGuideEditor::BuildScalpFromModelAndTexture(const std::string& modelName, const std::string& textureName) {
    if (modelName.empty() || textureName.empty()) return false;

    ObjectData& objData = ModelManager::GetInstance()->LoadObjectData(modelName);
    const VertexData* verts = objData.GetVertexData();
    uint32_t vertCount = objData.GetVertexCount();
    const uint32_t* inds = objData.GetIndexData();
    uint32_t indCount = objData.GetIndexCount();

    if (!verts || vertCount == 0) {
        Log::View("[HairGuideEditor] モデルの頂点データが見つかりません: " + modelName);
        return false;
    }

    Texture& sectionTex = TextureManager::GetInstance()->GetTexture(textureName);

    // ★ Player::GetHeadMatrix() が "Head" ボーンのワールド行列を返すため、
    // モデルの頂点座標・法線を「Headボーン基準のローカル空間」に変換する
    Matrix4x4 headInvBindMat = Matrix4x4::Make::Identity();
    bool hasHeadBone = false;
    if (auto invBindOpt = SkinningManager::GetInstance()->GetInverseBindPoseMatrix(modelName, "Head")) {
        headInvBindMat = *invBindOpt;
        hasHeadBone = true;
    }

    std::vector<Vector3> positions;
    std::vector<Vector3> normals;
    std::vector<Vector2> uvs;
    positions.reserve(vertCount);
    normals.reserve(vertCount);
    uvs.reserve(vertCount);

    for (uint32_t i = 0; i < vertCount; ++i) {
        Vector4 pos4 = { verts[i].position.x, verts[i].position.y, verts[i].position.z, 1.0f };
        Vector4 nrm4 = { verts[i].normal.x, verts[i].normal.y, verts[i].normal.z, 0.0f };

        if (hasHeadBone) {
            pos4 = Matrix4x4::Transform(headInvBindMat, pos4);
            nrm4 = Matrix4x4::Transform(headInvBindMat, nrm4);
        }
        else {
            // Headボーン情報が見つからない場合のフォールバック（手動オフセット差し引き）
            pos4.x -= charaHeadCenter_.x;
            pos4.y -= charaHeadCenter_.y;
            pos4.z -= charaHeadCenter_.z;
        }

        Vector3 localPos = (std::abs(pos4.w) > 1e-6f)
            ? Vector3{ pos4.x / pos4.w, pos4.y / pos4.w, pos4.z / pos4.w }
        : Vector3{ pos4.x, pos4.y, pos4.z };

        Vector3 localNrm = { nrm4.x, nrm4.y, nrm4.z };
        float nLen = std::sqrt(localNrm.x * localNrm.x + localNrm.y * localNrm.y + localNrm.z * localNrm.z);
        if (nLen > 1e-6f) {
            localNrm.x /= nLen;
            localNrm.y /= nLen;
            localNrm.z /= nLen;
        }

        positions.push_back(localPos);
        normals.push_back(localNrm);
        uvs.push_back(verts[i].texcoord);
    }

    std::vector<uint32_t> indices;
    if (inds && indCount >= 3) {
        indices.assign(inds, inds + indCount);
    }
    else {
        indices.resize(vertCount);
        for (uint32_t i = 0; i < vertCount; ++i) {
            indices[i] = i;
        }
    }

    // Headボーン原点基準に揃えたため、headCenter は {0, 0, 0}（または頭中心までの微小オフセット）にする
    scalpConfig_.headRadius = charaHeadRadius_;
    scalpConfig_.headCenter = { 0.0f, 0.0f, 0.0f };

    if (!scalpMesh_.BuildFromModelAndTexture(positions, normals, uvs, indices, &sectionTex, scalpConfig_)) {
        Log::View("[HairGuideEditor] セクション色の塗られたポリゴンが見つかりませんでした: " + textureName);
        return false;
    }

    isScalpInitialized_ = true;
    RegenerateFromRecipe(0);
    return true;
}

void HairGuideEditor::EnsureScalpInitialized() {
    if (isScalpInitialized_ || !hairSystem_) return;
    scalpConfig_.headRadius = charaHeadRadius_;
    scalpConfig_.headCenter = charaHeadCenter_;
    styleRecipe_ = HairStyleRecipe::CreatePresetBob();
    isScalpInitialized_ = true;
}

void HairGuideEditor::RegenerateFromRecipe(uint32_t seedOffset) {
    if (!hairSystem_) return;
    EnsureScalpInitialized();
    currentHairSeed_ += seedOffset;
    autoGenerator_.GenerateAll(hairSystem_, scalpMesh_, styleRecipe_, currentHairSeed_);
}

void HairGuideEditor::DrawScalpDebug3D() {
    if (!showScalpDebug_ || !hairSystem_) return;
    EnsureScalpInitialized();

    auto* sphereDrawer = DrawManager::GetInstance()->GetSphere();
    auto* lineDrawer = DrawManager::GetInstance()->GetLine();

    for (const auto& v : scalpMesh_.GetVertices()) {
        if (v.density <= 0.01f) continue;

        Vector4 lPos4 = { v.position.x, v.position.y, v.position.z, 1.0f };
        Vector4 wPos4 = Matrix4x4::Transform(hairSystem_->characterMatrix_, lPos4);
        Vector3 wPos = { wPos4.x / wPos4.w, wPos4.y / wPos4.w, wPos4.z / wPos4.w };
        Vector4 zoneCol = ScalpMesh::GetZoneDebugColor(v.zoneId, v.subLayer);

        PrimitiveSphereData pt{};
        pt.worldTransform.Initialize();
        pt.worldTransform.SetTranslation(wPos);
        pt.worldTransform.SetScale({ 0.0032f, 0.0032f, 0.0032f });
        pt.worldTransform.LocalToWorld();
        pt.color = zoneCol;
        sphereDrawer->AddInstance(pt);

        if (showScalpFlow_) {
            Vector4 endLocal4 = {
                v.position.x + v.flowDirection.x * 0.014f,
                v.position.y + v.flowDirection.y * 0.014f,
                v.position.z + v.flowDirection.z * 0.014f,
                1.0f
            };
            Vector4 endWorld4 = Matrix4x4::Transform(hairSystem_->characterMatrix_, endLocal4);
            PrimitiveLineData line{};
            line.startPoint = wPos;
            line.endPoint = { endWorld4.x / endWorld4.w, endWorld4.y / endWorld4.w, endWorld4.z / endWorld4.w };
            line.color = zoneCol;
            lineDrawer->AddInstance(line);
        }
    }
}

void HairGuideEditor::ApplyHairColorGradient(const Vector3& rootColor, const Vector3& tipColor) {
    if (!hairSystem_) return;
    auto* cpuData = hairSystem_->GetCPUGuideData();
    auto* guideInfos = hairSystem_->GetCPUGuideInfoData();
    uint32_t guideInfoCount = hairSystem_->GetCPUGuideInfoCount();

    for (uint32_t g = 0; g < guideInfoCount; ++g) {
        uint32_t vCount = guideInfos[g].vertexCount;
        if (vCount == 0) continue;

        uint32_t start = guideInfos[g].vertexStartIndex;
        for (uint32_t p = 0; p < vCount; ++p) {
            float progress = (vCount > 1) ? (static_cast<float>(p) / static_cast<float>(vCount - 1)) : 0.0f;
            cpuData[start + p].color.x = rootColor.x * (1.0f - progress) + tipColor.x * progress;
            cpuData[start + p].color.y = rootColor.y * (1.0f - progress) + tipColor.y * progress;
            cpuData[start + p].color.z = rootColor.z * (1.0f - progress) + tipColor.z * progress;
        }
    }
    hairSystem_->RequestNotifyUpdate();
}

void HairGuideEditor::UpdateAndDraw3DGizmo(const Ray& mouseRay, bool mouseTriggered, bool mouseDown, bool mouseReleased) {
    if (selectedPointIndices_.empty() || !hairSystem_) return;

    auto* cpuData = hairSystem_->GetCPUGuideData();

    // 1. 選択されたすべてのポイントのワールド空間での重心を計算（cpuData[idx].position はワールド座標）
    Vector3 currentWorldCenter = { 0.0f, 0.0f, 0.0f };
    for (int idx : selectedPointIndices_) {
        currentWorldCenter.x += cpuData[idx].position.x;
        currentWorldCenter.y += cpuData[idx].position.y;
        currentWorldCenter.z += cpuData[idx].position.z;
    }
    float invSize = 1.0f / static_cast<float>(selectedPointIndices_.size());
    currentWorldCenter.x *= invSize;
    currentWorldCenter.y *= invSize;
    currentWorldCenter.z *= invSize;

    Vector3 gizmoWorldOrigin = isGizmoUsingLastFrame_ ? gizmoStartCenter_ : currentWorldCenter;

    // 2. X(赤) / Y(緑) / Z(青) 軸ハンドルの描画＆ヒット判定
    const Vector3 axisDirs[3] = {
        { 1.0f, 0.0f, 0.0f },
        { 0.0f, 1.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f }
    };
    const Vector4 axisColors[3] = {
        { 1.0f, 0.2f, 0.2f, 1.0f }, // X: 赤
        { 0.2f, 1.0f, 0.2f, 1.0f }, // Y: 緑
        { 0.2f, 0.5f, 1.0f, 1.0f }  // Z: 青
    };
    const float axisLength = 0.06f;
    const float handleRadius = 0.008f;

    int hoveredAxis = -1;
    float minHitDist = FLT_MAX;

    for (int axis = 0; axis < 3; ++axis) {
        Vector3 handleEnd = {
            gizmoWorldOrigin.x + axisDirs[axis].x * axisLength,
            gizmoWorldOrigin.y + axisDirs[axis].y * axisLength,
            gizmoWorldOrigin.z + axisDirs[axis].z * axisLength
        };

        float hitDist = 0.0f;
        if (MathUtils::IntersectRaySphere(mouseRay, handleEnd, handleRadius * 1.4f, &hitDist)) {
            if (hitDist < minHitDist) {
                minHitDist = hitDist;
                hoveredAxis = axis;
            }
        }

        bool isHighlight = (activeGizmoAxis_ == axis) || (activeGizmoAxis_ == -1 && hoveredAxis == axis);
        Vector4 drawColor = isHighlight ? Vector4{ 1.0f, 1.0f, 0.2f, 1.0f } : axisColors[axis];

        PrimitiveLineData lineData{};
        lineData.startPoint = gizmoWorldOrigin;
        lineData.endPoint = handleEnd;
        lineData.color = drawColor;
        DrawManager::GetInstance()->GetLine()->AddInstance(lineData);

        PrimitiveSphereData tipSphere{};
        tipSphere.worldTransform.Initialize();
        tipSphere.worldTransform.SetTranslation(handleEnd);
        float s = isHighlight ? (handleRadius * 1.25f) : handleRadius;
        tipSphere.worldTransform.SetScale({ s, s, s });
        tipSphere.worldTransform.LocalToWorld();
        tipSphere.color = drawColor;
        DrawManager::GetInstance()->GetSphere()->AddInstance(tipSphere);
    }

    Matrix4x4 invCharMat = Matrix4x4::Inverse(hairSystem_->characterMatrix_);
    auto toHairLocal = [&](const Vector3& wPos) -> Vector3 {
        Vector4 l4 = Matrix4x4::Transform(invCharMat, { wPos.x, wPos.y, wPos.z, 1.0f });
        return (std::abs(l4.w) > 1e-6f)
            ? Vector3{ l4.x / l4.w, l4.y / l4.w, l4.z / l4.w }
        : Vector3{ l4.x, l4.y, l4.z };
        };

    // 3. ドラッグ開始・移動・確定（Undoコマンド発行）
    if (mouseTriggered && !MyGui::GetInstance()->WantCaptureMouse() && hoveredAxis != -1) {
        activeGizmoAxis_ = hoveredAxis;
        gizmoOldPositions_.clear();
        for (int idx : selectedPointIndices_) {
            gizmoOldPositions_[idx] = cpuData[idx].position; // ワールド座標を退避
        }
        gizmoStartCenter_ = currentWorldCenter;

        float t0 = ClosestAxisParamFromRay(mouseRay, gizmoWorldOrigin, axisDirs[activeGizmoAxis_]);
        gizmoDragStartHitWorld_ = {
            gizmoWorldOrigin.x + axisDirs[activeGizmoAxis_].x * t0,
            gizmoWorldOrigin.y + axisDirs[activeGizmoAxis_].y * t0,
            gizmoWorldOrigin.z + axisDirs[activeGizmoAxis_].z * t0
        };
        isGizmoUsingLastFrame_ = true;
    }

    if (activeGizmoAxis_ != -1 && mouseDown) {
        float tNow = ClosestAxisParamFromRay(mouseRay, gizmoStartCenter_, axisDirs[activeGizmoAxis_]);
        Vector3 currentHitWorld = {
            gizmoStartCenter_.x + axisDirs[activeGizmoAxis_].x * tNow,
            gizmoStartCenter_.y + axisDirs[activeGizmoAxis_].y * tNow,
            gizmoStartCenter_.z + axisDirs[activeGizmoAxis_].z * tNow
        };

        Vector3 worldDelta = {
            currentHitWorld.x - gizmoDragStartHitWorld_.x,
            currentHitWorld.y - gizmoDragStartHitWorld_.y,
            currentHitWorld.z - gizmoDragStartHitWorld_.z
        };

        for (int idx : selectedPointIndices_) {
            Vector3 newWorld = {
                gizmoOldPositions_[idx].x + worldDelta.x,
                gizmoOldPositions_[idx].y + worldDelta.y,
                gizmoOldPositions_[idx].z + worldDelta.z
            };
            cpuData[idx].position = newWorld;
            cpuData[idx].homePosition = toHairLocal(newWorld);
            cpuData[idx].velocity = { 0.0f, 0.0f, 0.0f };
        }
        hairSystem_->RequestNotifyUpdate();
    }
    else if (activeGizmoAxis_ != -1 && (mouseReleased || !mouseDown)) {
        std::vector<int> indices;
        std::vector<Vector3> oldPos;
        std::vector<Vector3> newPos;

        for (int idx : selectedPointIndices_) {
            indices.push_back(idx);
            oldPos.push_back(gizmoOldPositions_[idx]);
            newPos.push_back(cpuData[idx].position);

            cpuData[idx].position = gizmoOldPositions_[idx];
            cpuData[idx].homePosition = toHairLocal(gizmoOldPositions_[idx]);
        }

        ExecuteCommand(std::make_unique<HairGuideMoveCommand>(
            hairSystem_, indices, oldPos, newPos
        ));

        activeGizmoAxis_ = -1;
        isGizmoUsingLastFrame_ = false;
    }
}

void HairGuideEditor::Update() {
    EventManager::GetInstance()->FireEvent(GAMEEVENTID::HairEditor);
    if (!hairSystem_) return;
    auto* cpuData = hairSystem_->GetCPUGuideData();

    // マウス入力の取得
    auto* mouse = &InputManager::GetMouse();
    Vector2 mousePos = mouse->GetClientPosition();
    bool mouseTrigger = mouse->IsButtonTrigger(0);
    bool mousePress = mouse->IsButtonPress(0);
    bool mouseRelease = mouse->IsButtonRelease(0);

    // マウス座標から3D空間のレイを生成
    const float windowWidth = 1280.0f;
    const float windowHeight = 720.0f;
    Matrix4x4 invProjView = Matrix4x4::Inverse(CameraSystem::GetInstance()->GetActiveCamera()->GetViewProjectionMatrix());
    Vector3 camPos = CameraSystem::GetInstance()->GetActiveCamera()->GetTranslation();
    Ray ray = MathUtils::CalculateRayFromScreen(
        mousePos.x, mousePos.y,
        windowWidth, windowHeight,
        invProjView, camPos
    );

    // 7ブロック頭皮デバッグ表示
    DrawScalpDebug3D();

    const Matrix4x4& headMat = hairSystem_->characterMatrix_;
    Matrix4x4 invHeadMat = Matrix4x4::Inverse(headMat);

    auto worldToHeadLocal = [&](const Vector3& wPos) -> Vector3 {
        Vector4 l4 = Matrix4x4::Transform(invHeadMat, { wPos.x, wPos.y, wPos.z, 1.0f });
        return (std::abs(l4.w) > 1e-6f)
            ? Vector3{ l4.x / l4.w, l4.y / l4.w, l4.z / l4.w }
        : Vector3{ l4.x, l4.y, l4.z };
        };
    auto headLocalToWorld = [&](const Vector3& lPos) -> Vector3 {
        Vector4 w4 = Matrix4x4::Transform(headMat, { lPos.x, lPos.y, lPos.z, 1.0f });
        return (std::abs(w4.w) > 1e-6f)
            ? Vector3{ w4.x / w4.w, w4.y / w4.w, w4.z / w4.w }
        : Vector3{ w4.x, w4.y, w4.z };
        };

    // ================================================================
    //  MODE 1 : キャラメイクモード（3Dスタイリングブラシ操作）
    // ================================================================
    if (currentMode_ == EditorMode::CharacterMake && charaSubTab_ == 1) {
        EnsureScalpInitialized();

        bool wasStroking = stylingBrush_.IsStroking();
        uint32_t activeCount = hairSystem_->GetCPUActiveGuideCount();
        for (uint32_t i = 0; i < activeCount; ++i) {
            cpuData[i].position = headLocalToWorld(cpuData[i].homePosition);
        }

        // ストローク開始直前に全頂点の元位置（ワールド座標）を退避
        if (mouseTrigger && !MyGui::GetInstance()->WantCaptureMouse() && stylingBrush_.HasHoverHit()) {
            brushMovedIndices_.clear();
            brushOldPositions_.clear();
            brushMovedIndices_.reserve(activeCount);
            brushOldPositions_.reserve(activeCount);
            for (uint32_t i = 0; i < activeCount; ++i) {
                brushMovedIndices_.push_back(static_cast<int>(i));
                brushOldPositions_.push_back(cpuData[i].position);
            }
        }

        // HairStylingBrush は position が Headローカル座標であることを前提に Ray と characterMatrix_ を計算するため、
        // UpdateBrush 呼び出し中だけ position を Headローカル空間へ変換し、完了後にワールド空間へ戻す
        if (!MyGui::GetInstance()->WantCaptureMouse() || wasStroking) {
            stylingBrush_.UpdateBrush(
                hairSystem_,
                scalpConfig_,
                ray.origin,
                ray.direction,
                mousePress,
                mouseTrigger,
                mouseRelease
            );

            if (stylingBrush_.IsStroking()) {
                uint32_t postCount = hairSystem_->GetCPUActiveGuideCount();
                for (uint32_t i = 0; i < postCount; ++i) {
                    cpuData[i].velocity = { 0.0f, 0.0f, 0.0f };
                }
                hairSystem_->RequestNotifyUpdate();
            }
        }

        // ストローク完了時に既存の ExecuteCommand へ Undo コマンドを積む（Cut 以外の変形時）
        if (wasStroking && !stylingBrush_.IsStroking() && !brushMovedIndices_.empty()
            && stylingBrush_.GetConfig().mode != HairBrushMode::Cut) {

            std::vector<int> changedIndices;
            std::vector<Vector3> oldPosList;
            std::vector<Vector3> newPosList;

            for (size_t k = 0; k < brushMovedIndices_.size(); ++k) {
                int idx = brushMovedIndices_[k];
                const Vector3& curP = cpuData[idx].position;
                const Vector3& oldP = brushOldPositions_[k];
                float dx = curP.x - oldP.x;
                float dy = curP.y - oldP.y;
                float dz = curP.z - oldP.z;
                if (dx * dx + dy * dy + dz * dz > 1e-10f) {
                    changedIndices.push_back(idx);
                    oldPosList.push_back(oldP);
                    newPosList.push_back(curP);
                }
            }

            if (!changedIndices.empty()) {
                ExecuteCommand(std::make_unique<HairGuideMoveCommand>(
                    hairSystem_, changedIndices, oldPosList, newPosList
                ));
            }
            brushMovedIndices_.clear();
            brushOldPositions_.clear();
        }

        // 3D ビュー上にブラシカーソル球を描画
        if (stylingBrush_.HasHoverHit()) {
            const auto& bCfg = stylingBrush_.GetConfig();
            Vector4 cursorCol = { 0.25f, 0.85f, 1.0f, 0.35f };
            if (bCfg.mode == HairBrushMode::Smooth) cursorCol = { 0.35f, 1.0f, 0.55f, 0.35f };
            if (bCfg.mode == HairBrushMode::Volume) cursorCol = { 1.0f, 0.80f, 0.25f, 0.35f };
            if (bCfg.mode == HairBrushMode::Pinch)  cursorCol = { 0.75f, 0.45f, 1.0f, 0.35f };
            if (bCfg.mode == HairBrushMode::Cut)    cursorCol = { 1.0f, 0.25f, 0.30f, 0.45f };

            auto drawCursor = [&](const Vector3& wPos, float alphaMul) {
                PrimitiveSphereData s{};
                s.worldTransform.Initialize();
                s.worldTransform.SetTranslation(wPos);
                s.worldTransform.SetScale({ bCfg.radius, bCfg.radius, bCfg.radius });
                s.worldTransform.LocalToWorld();
                s.color = { cursorCol.x, cursorCol.y, cursorCol.z, cursorCol.w * alphaMul };
                DrawManager::GetInstance()->GetSphere()->AddInstance(s);
                };

            drawCursor(stylingBrush_.GetBrushWorldPos(), stylingBrush_.IsStroking() ? 1.4f : 1.0f);

            if (bCfg.symmetryX) {
                Vector3 bLocal = worldToHeadLocal(stylingBrush_.GetBrushWorldPos());
                bLocal.x = -bLocal.x;
                drawCursor(headLocalToWorld(bLocal), 0.55f);
            }
        }
    }

    // ================================================================
    //  MODE 2 : 詳細エディタモード（制御点・3Dギズモ表示＆操作）
    // ================================================================
    if (currentMode_ == EditorMode::AdvancedEdit) {
        if (isDrawPoint_) {
            float defaultScale = 0.005f;
            float highlightScale = 0.008f;

            auto* guideInfoData = hairSystem_->GetCPUGuideInfoData();
            uint32_t guideInfoCount = hairSystem_->GetCPUGuideInfoCount();

            struct GuideRange {
                uint32_t start = 0;
                uint32_t end = 0;
                Vector4 color;
                bool isValid = false;
            };

            GuideRange targetRanges[4];
            auto setupRange = [&](int slot, int guideIndex, Vector4 color) {
                if (guideIndex >= 0 && guideIndex < static_cast<int>(guideInfoCount)) {
                    const auto& info = guideInfoData[guideIndex];
                    if (info.vertexCount > 0) {
                        targetRanges[slot].start = info.vertexStartIndex;
                        targetRanges[slot].end = info.vertexStartIndex + info.vertexCount;
                        targetRanges[slot].color = color;
                        targetRanges[slot].isValid = true;
                    }
                }
                };

            setupRange(0, selectedGuideIndex_, { 1.0f, 0.85f, 0.0f,  1.0f });
            setupRange(1, selectedGuideIndices_[0], { 1.0f, 0.25f, 0.25f, 1.0f });
            setupRange(2, selectedGuideIndices_[1], { 0.25f, 1.0f, 0.25f, 1.0f });
            setupRange(3, selectedGuideIndices_[2], { 0.25f, 0.65f, 1.0f, 1.0f });

            for (uint32_t i = 0; i < hairSystem_->GetCPUActiveGuideCount(); ++i) {
                Vector4 pointColor = { 1.0f, 1.0f, 1.0f, 1.0f };
                float pointScale = defaultScale;

                for (int selIdx : selectedPointIndices_) {
                    if (static_cast<uint32_t>(selIdx) == i) {
                        pointColor = { 0.1f, 0.95f, 1.0f, 1.0f };
                        pointScale = highlightScale * 1.15f;
                        break;
                    }
                }

                if (pointScale == defaultScale) {
                    for (int r = 0; r < 4; ++r) {
                        if (targetRanges[r].isValid && i >= targetRanges[r].start && i < targetRanges[r].end) {
                            pointColor = targetRanges[r].color;
                            pointScale = highlightScale;
                            break;
                        }
                    }
                }

                PrimitiveSphereData data;
                data.worldTransform.Initialize();
                // cpuData[i].position は既にワールド座標なのでそのまま使用
                data.worldTransform.SetTranslation(cpuData[i].position);
                data.worldTransform.SetScale({ pointScale, pointScale, pointScale });
                data.worldTransform.LocalToWorld();
                data.color = pointColor;
                DrawManager::GetInstance()->GetSphere()->AddInstance(data);
            }
        }

        // 自前 3D 移動ギズモの更新＆描画
        UpdateAndDraw3DGizmo(ray, mouseTrigger, mousePress, mouseRelease);

        // ギズモを掴んでいないときの制御点ピッキング
        if (mouseTrigger && !MyGui::GetInstance()->WantCaptureMouse() && activeGizmoAxis_ == -1) {
            int closestPoint = -1;
            float minDistance = FLT_MAX;
            float hitDist = 0.0f;
            float clickRadius = 0.006f;

            uint32_t count = hairSystem_->GetCPUActiveGuideCount();
            for (uint32_t i = 0; i < count; ++i) {
                if (MathUtils::IntersectRaySphere(ray, cpuData[i].position, clickRadius, &hitDist)) {
                    if (hitDist < minDistance) {
                        minDistance = hitDist;
                        closestPoint = static_cast<int>(i);
                    }
                }
            }

            if (closestPoint != -1) {
                selectedPointIndices_.clear();

                if (InputManager::GetKey().PressKey(DIK_LCONTROL)) {
                    for (uint32_t i = 0; i < count; ++i) {
                        selectedPointIndices_.push_back(static_cast<int>(i));
                    }
                }
                else if (InputManager::GetKey().PressKey(DIK_LSHIFT)) {
                    auto* guideInfoData = hairSystem_->GetCPUGuideInfoData();
                    uint32_t guideInfoCount = hairSystem_->GetCPUGuideInfoCount();

                    for (uint32_t guideIndex = 0; guideIndex < guideInfoCount; ++guideIndex) {
                        const auto& info = guideInfoData[guideIndex];
                        if (info.vertexCount == 0) continue;

                        uint32_t startIndex = info.vertexStartIndex;
                        uint32_t endIndex = startIndex + info.vertexCount;
                        if (closestPoint >= static_cast<int>(startIndex) && closestPoint < static_cast<int>(endIndex)) {
                            for (uint32_t i = startIndex; i < endIndex; ++i) {
                                selectedPointIndices_.push_back(static_cast<int>(i));
                            }
                            selectedGuideIndex_ = static_cast<int>(guideIndex);
                            break;
                        }
                    }
                }
                else {
                    selectedPointIndices_.push_back(closestPoint);
                }
            }
            else {
                selectedPointIndices_.clear();
            }
        }

        // 新規ガイド生成プレビュー線の描画（newGuidePos は Headローカル空間）
        PrimitiveSphereData directionData;
        directionData.worldTransform.Initialize();
        Vector3 worldPos = headLocalToWorld(newGuidePos);

        directionData.worldTransform.SetTranslation(worldPos);
        directionData.worldTransform.SetScale({ 0.005f, 0.005f, 0.005f });
        directionData.worldTransform.LocalToWorld();
        directionData.color = { 1.0f, 0.0f, 1.0f, 1.0f };
        DrawManager::GetInstance()->GetSphere()->AddInstance(directionData);

        PrimitiveLineData lineData;
        lineData.startPoint = worldPos;
        Vector3 endLocal = newGuidePos + newGuideDir * newGuideLength;
        lineData.endPoint = headLocalToWorld(endLocal);
        lineData.color = { 1.0f, 0.0f, 1.0f, 1.0f };
        DrawManager::GetInstance()->GetLine()->AddInstance(lineData);
    }

    if (isEditingSpline_ && hermiteEditor_) {
        hermiteEditor_->Update();
    }
}

////////////////////////////////
//
// 【 UIに関する関数 】
//
////////////////////////////////
void HairGuideEditor::DrawUI() {
    if (!hairSystem_) return;

    auto* gui = MyGui::GetInstance();
    auto* cpuData = hairSystem_->GetCPUGuideData();
    // ================================================================
    //  モード切り替えタブ（キャラメイク / 詳細エディタ）
    // ================================================================
    std::string charaBtnLabel = (currentMode_ == EditorMode::CharacterMake) ? "[ キャラメイク ]" : "キャラメイク";
    std::string advBtnLabel = (currentMode_ == EditorMode::AdvancedEdit) ? "[ 詳細エディタ ]" : "詳細エディタ";

    if (gui->Button(charaBtnLabel, { 165.0f, 28.0f })) {
        currentMode_ = EditorMode::CharacterMake;
    }
    gui->SameLine();
    if (gui->Button(advBtnLabel, { 165.0f, 28.0f })) {
        currentMode_ = EditorMode::AdvancedEdit;
    }

    gui->Separator();

    // ================================================================
    //  MODE 1 : キャラメイクモード（7ブロック生成 ＋ 3Dブラシ）
    // ================================================================
    if (currentMode_ == EditorMode::CharacterMake) {
        EnsureScalpInitialized();

        // サブモード切替（7ブロック自動生成 vs 3Dスタイリングブラシ）
        if (gui->Button(charaSubTab_ == 0 ? "[ 1. 7ブロック自動生成 ]" : "1. 7ブロック自動生成", { 165.0f, 26.0f })) {
            charaSubTab_ = 0;
        }
        gui->SameLine();
        if (gui->Button(charaSubTab_ == 1 ? "[ 2. 3Dブラシ調整 ]" : "2. 3Dブラシ調整", { 165.0f, 26.0f })) {
            charaSubTab_ = 1;
        }
        gui->Separator();

        // ------------------------------------------------------------
        // サブタブ 0 : 7ブロック分割プロシージャル髪生成
        // ------------------------------------------------------------
        if (charaSubTab_ == 0) {
            if (gui->CollapsingHeader("0. キャラモデル ＆ 7セクションTexture設定", true)) {
                std::vector<std::string> modelNames = ModelManager::GetInstance()->GetModelNames();
                std::vector<std::string> texNames = TextureManager::GetInstance()->GetTextureNames();

                if (!modelNames.empty() && !texNames.empty()) {
                    if (selectedScalpModelIndex_ >= static_cast<int>(modelNames.size())) selectedScalpModelIndex_ = 0;
                    if (selectedSectionTexIndex_ >= static_cast<int>(texNames.size())) selectedSectionTexIndex_ = 0;

                    gui->Combo("キャラモデル", &selectedScalpModelIndex_, modelNames);
                    gui->Combo("セクションTexture", &selectedSectionTexIndex_, texNames);

                    if (gui->Button("モデルとTextureから髪を生成", { -1.0f, 26.0f })) {
                        BuildScalpFromModelAndTexture(
                            modelNames[selectedScalpModelIndex_],
                            "HairSectionMask"
                        );
                    }
                }
                else {
                    gui->Text("ModelManager または TextureManager にデータが未登録です");
                }
            }

            if (gui->CollapsingHeader("2. 7ブロック個別カット・太さ・本数・頂点数設定", true)) {
                static const std::vector<std::string> kZoneNames = {
                    "0: 前髪 (Bangs)",
                    "1: 顔まわり (Face Framing)",
                    "2: 左サイド (Side Left)",
                    "3: 右サイド (Side Right)",
                    "4: トップ (Top / Crown)",
                    "5: バック (Back)",
                    "6: 襟足 (Nape)"
                };
                int zoneIdx = static_cast<int>(selectedZone_);
                if (gui->Combo("編集ブロック", &zoneIdx, kZoneNames)) {
                    selectedZone_ = static_cast<HairZoneId>(zoneIdx);
                }

                auto& zSet = styleRecipe_.zones[static_cast<size_t>(selectedZone_)];
                bool zoneChanged = false;

                if (gui->Checkbox("このブロックから生やす", &zSet.enabled)) zoneChanged = true;
                if (gui->SliderFloat("長さ (表面 / Over)", &zSet.length, 0.03f, 0.65f, "%.2f")) zoneChanged = true;
                if (gui->SliderFloat("内側比率 (Under層)", &zSet.underLengthRatio, 0.10f, 1.20f, "%.2f")) zoneChanged = true;
                //if (gui->SliderFloat("根元の立ち上がり", &zSet.volume, -0.05f, 0.05f, "%.3f")) zoneChanged = true;
                //if (gui->SliderFloat("毛先カール (+内巻/-外ハネ)", &zSet.curlStrength, -0.60f, 0.60f, "%.2f")) zoneChanged = true;
                //if (gui->SliderFloat("前後流し (+前/-後)", &zSet.forwardSweep, -0.50f, 0.50f, "%.2f")) zoneChanged = true;
                if (gui->SliderFloat("密度倍率", &zSet.densityScale, 0.0f, 1.50f, "%.2f")) zoneChanged = true;

                gui->Separator();
                if (gui->SliderFloat("根元の太さ (Root Radius)", &zSet.rootRadius, 0.001f, 0.040f, "%.4f")) zoneChanged = true;
                if (gui->SliderFloat("毛先の太さ (Tip Radius)", &zSet.tipRadius, 0.0002f, 0.020f, "%.4f")) zoneChanged = true;

                gui->Separator();
                int secGuideCount = static_cast<int>(zSet.guideCount);
                int secStrandCount = static_cast<int>(zSet.childStrandCount);
                if (gui->SliderInt("ブロック別 ガイド本数", &secGuideCount, 1, 64)) {
                    zSet.guideCount = static_cast<uint32_t>(secGuideCount);
                    zoneChanged = true;
                }
                if (gui->SliderInt("ブロック別 子髪本数", &secStrandCount, 0, 5000)) {
                    zSet.childStrandCount = static_cast<uint32_t>(secStrandCount);
                    zoneChanged = true;
                }

                gui->Separator();
                int secGuideVerts = static_cast<int>(zSet.guideVertexCount);
                int secChildVerts = static_cast<int>(zSet.childVertexCount);
                if (gui->SliderInt("ブロック別 ガイド頂点数 (上限64)", &secGuideVerts, 2, 64)) {
                    zSet.guideVertexCount = static_cast<uint32_t>(secGuideVerts);
                    zoneChanged = true;
                }
                if (gui->SliderInt("ブロック別 子髪頂点数", &secChildVerts, 2, 128)) {
                    zSet.childVertexCount = static_cast<uint32_t>(secChildVerts);
                    zoneChanged = true;
                }

                if (selectedZone_ == HairZoneId::Side_Left || selectedZone_ == HairZoneId::Side_Right) {
                    if (gui->Button("左右サイドの設定をミラーコピー", { -1.0f, 24.0f })) {
                        if (selectedZone_ == HairZoneId::Side_Left) styleRecipe_.zones[3] = styleRecipe_.zones[2];
                        else styleRecipe_.zones[2] = styleRecipe_.zones[3];
                        zoneChanged = true;
                    }
                }

                if (zoneChanged) {
                    RegenerateFromRecipe(0);
                }
            }

            if (gui->CollapsingHeader("3. 全体一括・髪色設定", true)) {
                uint32_t totalGuides = 0;
                uint32_t totalStrands = 0;
                for (size_t z = 0; z < static_cast<size_t>(HairZoneId::Count); ++z) {
                    if (styleRecipe_.zones[z].enabled) {
                        totalGuides += styleRecipe_.zones[z].guideCount;
                        totalStrands += styleRecipe_.zones[z].childStrandCount;
                    }
                }
                gui->Text("全ブロック合計: ガイド " + std::to_string(totalGuides) + "本 / 子髪 " + std::to_string(totalStrands) + "本");

                int guideVertCnt = static_cast<int>(styleRecipe_.guideVertexCount);
                int childVertCnt = static_cast<int>(styleRecipe_.childVertexCount);
                bool countChanged = false;

                if (gui->SliderInt("全ブロック一括 ガイド頂点数", &guideVertCnt, 4, 64)) {
                    styleRecipe_.guideVertexCount = static_cast<uint32_t>(guideVertCnt);
                    for (size_t z = 0; z < static_cast<size_t>(HairZoneId::Count); ++z) {
                        styleRecipe_.zones[z].guideVertexCount = static_cast<uint32_t>(guideVertCnt);
                    }
                    countChanged = true;
                }
                if (gui->SliderInt("全ブロック一括 子髪頂点数", &childVertCnt, 4, 64)) {
                    styleRecipe_.childVertexCount = static_cast<uint32_t>(childVertCnt);
                    for (size_t z = 0; z < static_cast<size_t>(HairZoneId::Count); ++z) {
                        styleRecipe_.zones[z].childVertexCount = static_cast<uint32_t>(childVertCnt);
                    }
                    countChanged = true;
                }

                gui->Separator();

                float rCol[3] = { styleRecipe_.rootColor.x, styleRecipe_.rootColor.y, styleRecipe_.rootColor.z };
                float tCol[3] = { styleRecipe_.tipColor.x,  styleRecipe_.tipColor.y,  styleRecipe_.tipColor.z };
                bool colChanged = false;

                if (gui->ColorEdit3("根元の髪色", rCol, true)) {
                    styleRecipe_.rootColor = { rCol[0], rCol[1], rCol[2] };
                    colChanged = true;
                }
                if (gui->ColorEdit3("毛先の髪色", tCol, true)) {
                    styleRecipe_.tipColor = { tCol[0], tCol[1], tCol[2] };
                    colChanged = true;
                }

                if (colChanged || countChanged) {
                    RegenerateFromRecipe(0);
                }

                if (gui->Button("ランダム配置を変更して再生成", { -1.0f, 26.0f })) {
                    RegenerateFromRecipe(1);
                }
            }
        }
        // ------------------------------------------------------------
        // サブタブ 1 : 3Dスタイリングブラシ（撫でる・整える・カット）
        // ------------------------------------------------------------
        else {
            auto& bCfg = stylingBrush_.GetConfig();
            static const std::vector<std::string> kBrushModeNames = {
                "撫でる・流す (Comb)",
                "滑らかに整える (Smooth)",
                "膨らませる (Volume)",
                "毛束をまとめる (Pinch)",
                "ハサミで切る (Cut)"
            };
            int modeIdx = static_cast<int>(bCfg.mode);
            if (gui->Combo("ブラシ種類", &modeIdx, kBrushModeNames)) {
                bCfg.mode = static_cast<HairBrushMode>(modeIdx);
            }

            gui->SliderFloat("ブラシ半径", &bCfg.radius, 0.010f, 0.120f, "%.3f");
            gui->SliderFloat("ブラシ強さ", &bCfg.strength, 0.05f, 1.00f, "%.2f");
            gui->Checkbox("左右対称 (X軸ミラー)", &bCfg.symmetryX);
            gui->Checkbox("髪の全長を維持する", &bCfg.preserveLength);
            gui->Checkbox("頭皮の根元を固定する", &bCfg.lockRoot);
        }

        // ------------------------------------------------------------
        // 共通：質感・天使の輪・物理パラメータ ＆ スカルプ可視化
        // ------------------------------------------------------------
        if (gui->CollapsingHeader("4. 全体太さ・質感・物理設定", false)) {
            if (auto* matParam = hairSystem_->GetMaterialParameter()) {
                gui->SliderFloat("全体太さ倍率", &matParam->globalHairThickness, 0.05f, 1.50f, "%.2f");
                gui->SliderFloat("毛束の広がり", &matParam->globalSpreadRadius, 0.00f, 0.25f, "%.3f");
                gui->SliderFloat("天使の輪シフト", &matParam->shift, -0.50f, 0.50f, "%.2f");
                gui->SliderFloat("ラフネス (粗さ)", &matParam->roughness, 0.05f, 1.00f, "%.2f");
                gui->SliderFloat("スペキュラ (光沢)", &matParam->specular, 0.00f, 3.00f, "%.2f");
                gui->Separator();
                gui->SliderFloat("髪の硬さ (Stiffness)", &matParam->stiffness, 1.0f, 120.0f, "%.1f");
                gui->SliderFloat("形状復元力", &matParam->restoringForce, 1.0f, 120.0f, "%.1f");
                gui->SliderFloat("減衰 (Damping)", &matParam->damping, 0.50f, 0.999f, "%.3f");
            }
        }

        gui->Checkbox("7ブロック頭皮を表示", &showScalpDebug_);
        gui->SameLine();
        gui->Checkbox("毛流れベクトルを表示", &showScalpFlow_);
    }
    // ================================================================
    //  MODE 2 : 詳細エディタモード（制御点・ガイド・子髪編集）
    // ================================================================
    else {
        if (gui->Button(isDrawPoint_ ? "制御点表示: ON" : "制御点表示: OFF", { -1.0f, 26.0f })) {
            isDrawPoint_ = !isDrawPoint_;
        }

        if (!selectedPointIndices_.empty()) {
            gui->Text("選択中の制御点数: " + std::to_string(selectedPointIndices_.size()));
            gui->Separator();

            auto& firstPoint = cpuData[selectedPointIndices_[0]];
            bool isEdited = false;

            float tempRadius = firstPoint.radius;
            float tempColor[3] = { firstPoint.color.x, firstPoint.color.y, firstPoint.color.z };
            float tempWeight = firstPoint.physicsWeight;

            if (gui->SliderFloat("制御点の太さ (Radius)", &tempRadius, 0.0005f, 0.05f, "%.4f")) isEdited = true;
            if (gui->ColorEdit3("制御点の色", tempColor, false)) isEdited = true;
            if (gui->SliderFloat("物理の効き具合", &tempWeight, 0.0f, 1.0f, "%.2f")) isEdited = true;

            if (isEdited) {
                for (int idx : selectedPointIndices_) {
                    cpuData[idx].radius = tempRadius;
                    cpuData[idx].color = { tempColor[0], tempColor[1], tempColor[2] };
                    cpuData[idx].physicsWeight = tempWeight;
                }
                hairSystem_->RequestNotifyUpdate();
            }
        }

        if (gui->CollapsingHeader("選択ガイドの個別操作", true)) {
            uint32_t totalGuideCount = hairSystem_->GetCPUGuideInfoCount();
            auto* guideInfos = hairSystem_->GetCPUGuideInfoData();

            int guideMaxCount = 0;
            for (uint32_t i = 0; i < totalGuideCount; ++i) {
                if (guideInfos[i].vertexCount > 0) guideMaxCount++;
            }

            if (guideMaxCount > 0) {
                gui->SliderInt("対象ガイド番号", &selectedGuideIndex_, 0, guideMaxCount - 1);

                if (selectedGuideIndex_ >= 0 && selectedGuideIndex_ < static_cast<int>(totalGuideCount)) {
                    const auto& activeGuide = guideInfos[selectedGuideIndex_];
                    gui->Text("現在の頂点数: " + std::to_string(activeGuide.vertexCount));

                    if (gui->Button("+ 毛先に頂点を追加", { 160.0f, 26.0f })) {
                        hairSystem_->AddVertexToGuide(static_cast<uint32_t>(selectedGuideIndex_));
                    }
                    gui->SameLine();
                    if (activeGuide.vertexCount > 2) {
                        if (gui->Button("- 毛先の頂点を削除", { 160.0f, 26.0f })) {
                            hairSystem_->RemoveVertexFromGuide(static_cast<uint32_t>(selectedGuideIndex_));
                        }
                    }

                    static float mirrorAxisX = 0.0f;
                    gui->DragFloat("反転軸 (X座標)", &mirrorAxisX, 0.01f, -10.0f, 10.0f, "%.3f");
                    if (gui->Button("選択ガイドを左右反転コピー", { -1.0f, 26.0f })) {
                        CreateMirrorGuide(static_cast<uint32_t>(selectedGuideIndex_), mirrorAxisX);
                    }
                }
            }
        }

        if (gui->CollapsingHeader("子ストランドの手動追加", false)) {
            static float childOffset[2] = { 0.03f, 0.0f };
            static int childVertexCount = 16;
            static float childLengthScale = 1.0f;
            static float childTwistAngle = 0.0f;
            static float childClumpForce = 0.0f;
            static int generateCount = 10;
            static float spreadRadius = 0.05f;

            if (gui->Button(blendMode_ ? "モード: 3ガイド補間" : "モード: 単一ガイド追従", { -1.0f, 26.0f })) {
                blendMode_ = !blendMode_;
            }

            int guideMaxCount = 0;
            for (uint32_t i = 0; i < hairSystem_->GetCPUGuideInfoCount(); ++i) {
                if (hairSystem_->GetCPUGuideInfoData()[i].vertexCount > 0) guideMaxCount++;
            }

            if (guideMaxCount > 0) {
                if (blendMode_) {
                    gui->SliderInt("親ガイド 1", &selectedGuideIndices_[0], 0, guideMaxCount - 1);
                    gui->SliderInt("親ガイド 2", &selectedGuideIndices_[1], 0, guideMaxCount - 1);
                    gui->SliderInt("親ガイド 3", &selectedGuideIndices_[2], 0, guideMaxCount - 1);
                }
                else {
                    gui->SliderInt("親ガイド", &selectedGuideIndices_[0], 0, guideMaxCount - 1);
                }
            }

            gui->DragFloat2("基準オフセット", childOffset, 0.002f, -0.2f, 0.2f, "%.3f");
            gui->SliderInt("子髪の頂点数", &childVertexCount, 2, 128);
            gui->SliderFloat("長さスケール", &childLengthScale, 0.1f, 2.0f, "%.2f");
            gui->SliderFloat("ねじれ角度", &childTwistAngle, -3.14f, 3.14f, "%.2f");
            gui->SliderFloat("束感の強さ", &childClumpForce, 0.0f, 1.0f, "%.2f");
            gui->SliderInt("追加生成する本数", &generateCount, 1, 500);
            if (!blendMode_) {
                gui->SliderFloat("配置の広がり半径", &spreadRadius, 0.0f, 0.2f, "%.3f");
            }

            if (gui->Button("子ストランドを生成", { -1.0f, 28.0f })) {
                auto& random = RandomUtils::GetInstance()->GetHighRandom();
                for (int i = 0; i < generateCount; ++i) {
                    Vector2 currentOffset = { childOffset[0], childOffset[1] };
                    if (!blendMode_) {
                        weights_[0] = 1.0f; weights_[1] = 0.0f; weights_[2] = 0.0f;
                        float angle = random.GetFloat(0.0f, 3.14159265f * 2.0f);
                        float radius = std::sqrt(random.GetFloat(0.0f, 1.0f)) * spreadRadius;
                        currentOffset.x += std::cos(angle) * radius;
                        currentOffset.y += std::sin(angle) * radius;
                    }
                    else {
                        float r1 = std::sqrt(random.GetFloat(0.0f, 1.0f));
                        float r2 = random.GetFloat(0.0f, 1.0f);
                        weights_[0] = 1.0f - r1;
                        weights_[1] = r1 * (1.0f - r2);
                        weights_[2] = r1 * r2;
                        currentOffset = { 0.0f, 0.0f };
                    }
                    AddChildStrand(
                        selectedGuideIndices_, weights_, currentOffset,
                        static_cast<uint32_t>(childVertexCount),
                        childLengthScale, childTwistAngle, childClumpForce
                    );
                }
            }
        }
    }

    // ================================================================
    //  共通フッター : JSON セーブ ＆ ロード（Releaseビルド対応）
    // ================================================================
    gui->Separator();
    if (gui->Button("髪型データを保存 (JSON)", { 165.0f, 28.0f })) {
        std::string savePath = FileSystem::ShowSaveFileDialogJson();
        if (!savePath.empty()) {
            hairSystem_->SaveToFile(savePath);
        }
    }
    gui->SameLine();
    if (gui->Button("髪型データを読込 (JSON)", { 165.0f, 28.0f })) {
        std::string openPath = FileSystem::ShowOpenFileDialogJson();
        if (!openPath.empty()) {
            if (hairSystem_->LoadFromFile(openPath)) {
                selectedGuideIndices_[0] = 0;
                selectedGuideIndices_[1] = -1;
                selectedGuideIndices_[2] = -1;
                selectedPointIndices_ = { 0 };
            }
        }
    }
}

void HairGuideEditor::AddGuide(const Vector3& rootPosition, const Vector3& direction, float totalLength,
    float rootRadius, float tipRadius, const Vector3& rootColor, const Vector3& tipColor) {
    if (addGuideNum_ < 2) {
        Log::View("Invalid guide count. Please set a value greater than 1.");
        return;
    }

    auto* guideInfoData = hairSystem_->GetCPUGuideInfoData();
    int targetGuideIndex = -1;
    uint32_t nextVertexStartIndex = 0;

    for (uint32_t i = 0; i < hairSystem_->GetCPUGuideInfoCount(); ++i) {
        if (guideInfoData[i].vertexCount == 0) {
            targetGuideIndex = i;
            break;
        }
        nextVertexStartIndex = guideInfoData[i].vertexStartIndex + guideInfoData[i].vertexCount;
    }

    if (targetGuideIndex == -1) {
        Log::View("Guide limit reached. Cannot add more guides.");
        return;
    }

    GuideCurve::GuideInfo info;
    info.vertexStartIndex = nextVertexStartIndex;
    info.vertexCount = static_cast<uint32_t>(addGuideNum_);

    auto cpuData = hairSystem_->GetCPUGuideData();
    float segmentLength = totalLength / (addGuideNum_ - 1);
    Vector3 normDir = Normalize(direction);

    for (int i = 0; i < addGuideNum_; ++i)
    {
        float t = static_cast<float>(i) / static_cast<float>(addGuideNum_ - 1);

        GuideCurve::ControllerPoint p;
        p.position = rootPosition + normDir * (segmentLength * i);
        p.homePosition = p.position;
        p.radius = Lerp(rootRadius, tipRadius, t);
        p.color = Lerp(rootColor, tipColor, t);
        p.nextToLength = (i == addGuideNum_ - 1) ? 0.0f : segmentLength;
        p.physicsWeight = t;

        cpuData[info.vertexStartIndex + i] = p;
    }

    guideInfoData[targetGuideIndex] = info;

    hairSystem_->RequestNotifyUpdate();
    hairSystem_->MarkGuideTopologyDirty();
}

void HairGuideEditor::AddGuideFromSpline(const std::vector<MathUtils::Spline::Node<Vector3>*>& splineNodePtrs,
    float rootRadius, float tipRadius, const Vector3& rootColor, const Vector3& tipColor) {
    if (addGuideNum_ < 2) {
        Log::View("Invalid guide count. Please set a value greater than 1.");
        return;
    }
    if (splineNodePtrs.size() < 2) {
        Log::View("Spline must have at least 2 nodes to generate a guide.");
        return;
    }

    std::vector<MathUtils::Spline::Node<Vector3>> splineNodes;
    splineNodes.reserve(splineNodePtrs.size());
    for (const auto* nodePtr : splineNodePtrs) {
        if (nodePtr) {
            splineNodes.push_back(*nodePtr);
        }
    }

    auto* guideInfoData = hairSystem_->GetCPUGuideInfoData();
    int targetGuideIndex = -1;
    uint32_t nextVertexStartIndex = 0;

    for (uint32_t i = 0; i < hairSystem_->GetCPUGuideInfoCount(); ++i) {
        if (guideInfoData[i].vertexCount == 0) {
            targetGuideIndex = i;
            break;
        }
        nextVertexStartIndex = guideInfoData[i].vertexStartIndex + guideInfoData[i].vertexCount;
    }

    if (targetGuideIndex == -1) {
        Log::View("Guide limit reached. Cannot add more guides.");
        return;
    }

    Matrix4x4 invCharMatrix = Matrix4x4::Inverse(hairSystem_->characterMatrix_);

    GuideCurve::GuideInfo info;
    info.vertexStartIndex = nextVertexStartIndex;
    info.vertexCount = static_cast<uint32_t>(addGuideNum_);

    std::vector<GuideCurve::ControllerPoint> newPoints(addGuideNum_);

    for (int i = 0; i < addGuideNum_; ++i)
    {
        float t = static_cast<float>(i) / static_cast<float>(addGuideNum_ - 1);

        GuideCurve::ControllerPoint p;
        Vector3 worldPos = MathUtils::Spline::GetPointSpline(splineNodes, t);
        p.position = Matrix4x4::Transform(worldPos, invCharMatrix);
        p.homePosition = p.position;

        p.radius = rootRadius * (1.0f - t) + tipRadius * t;
        p.color.x = rootColor.x * (1.0f - t) + tipColor.x * t;
        p.color.y = rootColor.y * (1.0f - t) + tipColor.y * t;
        p.color.z = rootColor.z * (1.0f - t) + tipColor.z * t;

        if (i < addGuideNum_ - 1) {
            float nextT = static_cast<float>(i + 1) / static_cast<float>(addGuideNum_ - 1);
            Vector3 nextWorldPos = MathUtils::Spline::GetPointSpline(splineNodes, nextT);
            Vector3 nextLocalPos = Matrix4x4::Transform(nextWorldPos, invCharMatrix);
            p.nextToLength = Length(nextLocalPos - p.position);
        }
        else {
            p.nextToLength = 0.0f;
        }

        p.physicsWeight = t;
        newPoints[i] = p;
    }

    GuideCurve::GuideInfo oldInfo = guideInfoData[targetGuideIndex];
    auto command = std::make_unique<AddGuideCommand>(
        hairSystem_, targetGuideIndex, oldInfo, info, newPoints
    );
    ExecuteCommand(std::move(command));
}

void HairGuideEditor::AddChildStrand(
    int parentGuideIds[3],
    float parentWeights[3],
    const Vector2& offset,
    uint32_t vertexCount,
    float lengthScale,
    float twistAngle,
    float clumpForce
) {
    if (vertexCount < 2) {
        Log::View("Invalid strand vertex count. Please set a value greater than 1.");
        return;
    }

    auto strandInfoData = hairSystem_->GetCPUStrandInfoData();
    auto childStrandData = hairSystem_->GetCPUChildStrandData();
    auto segmentData = hairSystem_->GetCPUSegmentData();
    int maxStrandCount = hairSystem_->GetCPUStrandInfoCount();

    int targetStrandIndex = -1;
    uint32_t nextVertexStartIndex = 0;
    uint32_t nextAABBStartIndex = 0;

    for (int i = 0; i < maxStrandCount; ++i) {
        if (strandInfoData[i].vertexCount == 0) {
            targetStrandIndex = i;
            break;
        }
        nextVertexStartIndex = strandInfoData[i].vertexStartIndex + strandInfoData[i].vertexCount;
        nextAABBStartIndex = strandInfoData[i].aabbStartIndex + (strandInfoData[i].vertexCount - 1);
    }

    if (targetStrandIndex == -1) {
        Log::View("Strand limit reached. Cannot add more child strands.");
        return;
    }

    Strands::StrandInfo info;
    info.vertexStartIndex = nextVertexStartIndex;
    info.vertexCount = vertexCount;
    info.aabbStartIndex = nextAABBStartIndex;

    Strands::ChildStrand child;
    child.parentGuideIds[0] = parentGuideIds[0];
    child.parentGuideIds[1] = parentGuideIds[1];
    child.parentGuideIds[2] = parentGuideIds[2];
    child.blendMode = blendMode_;
    child.weights[0] = parentWeights[0];
    child.weights[1] = parentWeights[1];
    child.weights[2] = parentWeights[2];
    child.offset = offset;
    child.lengthScale = lengthScale;
    child.twistAngle = twistAngle;
    child.clumpForce = clumpForce;
    child.waveAmplitude = 0.0f;
    child.waveFrequency = 0.0f;
    child.noise = 0.0f;

    uint32_t segmentCount = info.vertexCount - 1;
    std::vector<Strands::SegmentData> newSegments(segmentCount);
    for (uint32_t j = 0; j < segmentCount; ++j) {
        Strands::SegmentData seg;
        seg.v0_Index = info.vertexStartIndex + j;
        seg.v1_Index = info.vertexStartIndex + j + 1;
        newSegments[j] = seg;
    }

    Strands::StrandInfo oldInfo = strandInfoData[targetStrandIndex];

    auto command = std::make_unique<AddChildStrandCommand>(
        hairSystem_,
        targetStrandIndex,
        oldInfo,
        info,
        child,
        newSegments
    );
    ExecuteCommand(std::move(command));
}

bool HairGuideEditor::SaveHairSaveData(const std::string& filename, const Strands::HairSaveData& saveData) {
    std::ofstream ofs(filename, std::ios::binary);
    if (!ofs.is_open()) {
        std::cerr << "Failed to open file for saving: " << filename << std::endl;
        return false;
    }

    ofs.write(reinterpret_cast<const char*>(&saveData.physicsConfig), sizeof(saveData.physicsConfig));
    ofs.write(reinterpret_cast<const char*>(&saveData.makeConfig), sizeof(saveData.makeConfig));
    ofs.write(reinterpret_cast<const char*>(&saveData.hairConfig), sizeof(saveData.hairConfig));

    uint32_t pointsCount = static_cast<uint32_t>(saveData.points.size());
    ofs.write(reinterpret_cast<const char*>(&pointsCount), sizeof(pointsCount));
    if (pointsCount > 0) {
        ofs.write(reinterpret_cast<const char*>(saveData.points.data()), pointsCount * sizeof(GuideCurve::ControllerPoint));
    }

    uint32_t guideInfoCount = static_cast<uint32_t>(saveData.guideInfo.size());
    ofs.write(reinterpret_cast<const char*>(&guideInfoCount), sizeof(guideInfoCount));
    if (guideInfoCount > 0) {
        ofs.write(reinterpret_cast<const char*>(saveData.guideInfo.data()), guideInfoCount * sizeof(GuideCurve::GuideInfo));
    }

    uint32_t childStrandsCount = static_cast<uint32_t>(saveData.childStrands.size());
    ofs.write(reinterpret_cast<const char*>(&childStrandsCount), sizeof(childStrandsCount));
    if (childStrandsCount > 0) {
        ofs.write(reinterpret_cast<const char*>(saveData.childStrands.data()), childStrandsCount * sizeof(Strands::ChildStrand));
    }

    uint32_t strandInfosCount = static_cast<uint32_t>(saveData.strandInfos.size());
    ofs.write(reinterpret_cast<const char*>(&strandInfosCount), sizeof(strandInfosCount));
    if (strandInfosCount > 0) {
        ofs.write(reinterpret_cast<const char*>(saveData.strandInfos.data()), strandInfosCount * sizeof(Strands::StrandInfo));
    }

    uint32_t segmentsCount = static_cast<uint32_t>(saveData.segments.size());
    ofs.write(reinterpret_cast<const char*>(&segmentsCount), sizeof(segmentsCount));
    if (segmentsCount > 0) {
        ofs.write(reinterpret_cast<const char*>(saveData.segments.data()), segmentsCount * sizeof(Strands::SegmentData));
    }

    ofs.close();
    return true;
}

bool HairGuideEditor::LoadHairSaveData(const std::string& filename, Strands::HairSaveData& outSaveData) {
    std::ifstream ifs(filename, std::ios::binary);
    if (!ifs.is_open()) {
        std::cerr << "Failed to open file for loading: " << filename << std::endl;
        return false;
    }

    ifs.read(reinterpret_cast<char*>(&outSaveData.physicsConfig), sizeof(outSaveData.physicsConfig));
    ifs.read(reinterpret_cast<char*>(&outSaveData.makeConfig), sizeof(outSaveData.makeConfig));
    ifs.read(reinterpret_cast<char*>(&outSaveData.hairConfig), sizeof(outSaveData.hairConfig));

    uint32_t pointsCount = 0;
    ifs.read(reinterpret_cast<char*>(&pointsCount), sizeof(pointsCount));
    outSaveData.points.resize(pointsCount);
    if (pointsCount > 0) {
        ifs.read(reinterpret_cast<char*>(outSaveData.points.data()), pointsCount * sizeof(GuideCurve::ControllerPoint));
    }

    uint32_t guideInfoCount = 0;
    ifs.read(reinterpret_cast<char*>(&guideInfoCount), sizeof(guideInfoCount));
    outSaveData.guideInfo.resize(guideInfoCount);
    if (guideInfoCount > 0) {
        ifs.read(reinterpret_cast<char*>(outSaveData.guideInfo.data()), guideInfoCount * sizeof(GuideCurve::GuideInfo));
    }

    uint32_t childStrandsCount = 0;
    ifs.read(reinterpret_cast<char*>(&childStrandsCount), sizeof(childStrandsCount));
    outSaveData.childStrands.resize(childStrandsCount);
    if (childStrandsCount > 0) {
        ifs.read(reinterpret_cast<char*>(outSaveData.childStrands.data()), childStrandsCount * sizeof(Strands::ChildStrand));
    }

    uint32_t strandInfosCount = 0;
    ifs.read(reinterpret_cast<char*>(&strandInfosCount), sizeof(strandInfosCount));
    outSaveData.strandInfos.resize(strandInfosCount);
    if (strandInfosCount > 0) {
        ifs.read(reinterpret_cast<char*>(outSaveData.strandInfos.data()), strandInfosCount * sizeof(Strands::StrandInfo));
    }

    uint32_t segmentsCount = 0;
    ifs.read(reinterpret_cast<char*>(&segmentsCount), sizeof(segmentsCount));
    outSaveData.segments.resize(segmentsCount);
    if (segmentsCount > 0) {
        ifs.read(reinterpret_cast<char*>(outSaveData.segments.data()), segmentsCount * sizeof(Strands::SegmentData));
    }

    ifs.close();
    return true;
}

bool HairGuideEditor::SaveToFile(const std::string& filename) {
    if (!hairSystem_) return false;

    Strands::HairSaveData saveData{};
    if (auto* config = hairSystem_->GetCPUGuideConfig()) {
        saveData.hairConfig = *config;
    }

    uint32_t guideCount = hairSystem_->GetCPUGuideCount();
    auto* guideData = hairSystem_->GetCPUGuideData();
    if (guideCount > 0 && guideData) {
        saveData.points.assign(guideData, guideData + guideCount);
    }

    uint32_t guideInfoCount = hairSystem_->GetCPUGuideInfoCount();
    auto* guideInfoData = hairSystem_->GetCPUGuideInfoData();
    if (guideInfoCount > 0 && guideInfoData) {
        saveData.guideInfo.assign(guideInfoData, guideInfoData + guideInfoCount);
    }

    uint32_t strandCount = hairSystem_->GetCPUStrandInfoCount();
    auto* strandInfoData = hairSystem_->GetCPUStrandInfoData();
    auto* childStrandData = hairSystem_->GetCPUChildStrandData();

    if (strandCount > 0) {
        if (strandInfoData) {
            saveData.strandInfos.assign(strandInfoData, strandInfoData + strandCount);
        }
        if (childStrandData) {
            saveData.childStrands.assign(childStrandData, childStrandData + strandCount);
        }
    }

    uint32_t totalSegments = 0;
    for (const auto& info : saveData.strandInfos) {
        if (info.vertexCount > 1) {
            totalSegments += (info.vertexCount - 1);
        }
    }
    auto* segmentData = hairSystem_->GetCPUSegmentData();
    if (totalSegments > 0 && segmentData) {
        saveData.segments.assign(segmentData, segmentData + totalSegments);
    }

    std::ofstream ofs(filename, std::ios::binary);
    if (!ofs.is_open()) {
        std::cerr << "Failed to open file for saving: " << filename << std::endl;
        return false;
    }

    ofs.write(reinterpret_cast<const char*>(&saveData.physicsConfig), sizeof(saveData.physicsConfig));
    ofs.write(reinterpret_cast<const char*>(&saveData.makeConfig), sizeof(saveData.makeConfig));
    ofs.write(reinterpret_cast<const char*>(&saveData.hairConfig), sizeof(saveData.hairConfig));

    auto writeVector = [&ofs](const auto& vec) {
        uint32_t count = static_cast<uint32_t>(vec.size());
        ofs.write(reinterpret_cast<const char*>(&count), sizeof(count));
        if (count > 0) {
            using ElementType = typename std::decay_t<decltype(vec)>::value_type;
            ofs.write(reinterpret_cast<const char*>(vec.data()), count * sizeof(ElementType));
        }
        };

    writeVector(saveData.points);
    writeVector(saveData.guideInfo);
    writeVector(saveData.childStrands);
    writeVector(saveData.strandInfos);
    writeVector(saveData.segments);

    ofs.close();
    return true;
}

bool HairGuideEditor::LoadFromFile(const std::string& filename, Fngine* engine) {
    if (!hairSystem_ || !engine) return false;

    Strands::HairSaveData loadedData{};

    std::ifstream ifs(filename, std::ios::binary);
    if (!ifs.is_open()) {
        std::cerr << "Failed to open file for loading: " << filename << std::endl;
        return false;
    }

    ifs.read(reinterpret_cast<char*>(&loadedData.physicsConfig), sizeof(loadedData.physicsConfig));
    ifs.read(reinterpret_cast<char*>(&loadedData.makeConfig), sizeof(loadedData.makeConfig));
    ifs.read(reinterpret_cast<char*>(&loadedData.hairConfig), sizeof(loadedData.hairConfig));

    auto readVector = [&ifs](auto& vec) {
        uint32_t count = 0;
        ifs.read(reinterpret_cast<char*>(&count), sizeof(count));
        vec.resize(count);
        if (count > 0) {
            using ElementType = typename std::decay_t<decltype(vec)>::value_type;
            ifs.read(reinterpret_cast<char*>(vec.data()), count * sizeof(ElementType));
        }
        };

    readVector(loadedData.points);
    readVector(loadedData.guideInfo);
    readVector(loadedData.childStrands);
    readVector(loadedData.strandInfos);
    readVector(loadedData.segments);

    ifs.close();

    hairSystem_->Initialize(engine, true, loadedData);

    selectedGuideIndices_[0] = 0;
    selectedGuideIndices_[1] = -1;
    selectedGuideIndices_[2] = -1;
    selectedPointIndices_ = { 0 };

    return true;
}

bool HairGuideEditor::CreateMirrorGuide(uint32_t sourceGuideIndex, float mirrorAxisX) {
    if (!hairSystem_) return false;

    auto* guideInfos = hairSystem_->GetCPUGuideInfoData();
    auto* points = hairSystem_->GetCPUGuideData();
    uint32_t totalGuideCount = hairSystem_->GetCPUGuideInfoCount();

    if (sourceGuideIndex >= totalGuideCount) return false;
    const auto& srcInfo = guideInfos[sourceGuideIndex];
    if (srcInfo.vertexCount == 0) return false;

    int targetGuideIndex = -1;
    for (uint32_t g = 0; g < totalGuideCount; ++g) {
        if (guideInfos[g].vertexCount == 0) {
            targetGuideIndex = static_cast<int>(g);
            break;
        }
    }

    if (targetGuideIndex < 0) return false;

    uint32_t totalActivePoints = hairSystem_->GetCPUActiveGuideCount();
    uint32_t maxCapacity = hairSystem_->GetCPUGuideCount();
    if (totalActivePoints + srcInfo.vertexCount > maxCapacity) return false;

    uint32_t newStartIndex = totalActivePoints;

    for (uint32_t i = 0; i < srcInfo.vertexCount; ++i) {
        const auto& srcPoint = points[srcInfo.vertexStartIndex + i];
        GuideCurve::ControllerPoint mirrorPoint = srcPoint;

        mirrorPoint.position.x = mirrorAxisX - (srcPoint.position.x - mirrorAxisX);
        mirrorPoint.homePosition.x = mirrorAxisX - (srcPoint.homePosition.x - mirrorAxisX);

        points[newStartIndex + i] = mirrorPoint;
    }

    guideInfos[targetGuideIndex].vertexStartIndex = newStartIndex;
    guideInfos[targetGuideIndex].vertexCount = srcInfo.vertexCount;

    hairSystem_->RequestNotifyUpdate();
    hairSystem_->MarkGuideTopologyDirty();
    return true;
}