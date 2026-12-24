#pragma once
#include "../IEditor.h"
#include "Hair/IHair.h"
#include "Hair/ScalpMesh.h"
#include "HairAutoGenerator.h"
#include "HairStylingBrush.h"
#include "HairEditorCommand.h"
#include "../Hermite/HermiteEditor.h"
#include "../../../Common/MathUtils/Ray/Ray.h"
#include "DataBindingHub.h"
#include <map>

class HairGuideEditor :
    public BaseEditor<GuideCurve::ControllerPoint>
{
private:
    enum class EditorMode {
        CharacterMake = 0, // ユーザー向けキャラメイクモード（7ブロック生成＋3Dブラシ）
        AdvancedEdit = 1  // 詳細ガイド＆ストランド編集モード
    };

    Hair* hairSystem_ = nullptr;
    EditorMode currentMode_ = EditorMode::CharacterMake;

    // --- キャラメイク用パラメータ ---
    int hairStylePreset_ = 0; // 0: ボブ, 1: ロング, 2: ショートウルフ, 3: ツインテール
    float charaHeadRadius_ = 0.11f;
    Vector3 charaHeadCenter_ = { 0.0f, 0.08f, 0.0f };
    float charaBangLength_ = 0.11f;
    float charaSideLength_ = 0.22f;
    float charaBackLength_ = 0.18f;
    float charaRootColor_[3] = { 0.12f, 0.08f, 0.06f };
    float charaTipColor_[3] = { 0.42f, 0.28f, 0.20f };

    // --- 7ブロック自動生成 ＆ 3Dスタイリングブラシ統合用 ---
    ScalpSegmentationConfig scalpConfig_{};
    ScalpMesh scalpMesh_{};
    HairAutoGenerator autoGenerator_{};
    HairStyleRecipe styleRecipe_{};
    HairStylingBrush stylingBrush_{};

    int charaSubTab_ = 0; // 0: 7ブロック自動生成, 1: 3Dスタイリングブラシ
    HairZoneId selectedZone_ = HairZoneId::Bangs;
    uint32_t currentHairSeed_ = 12345;
    bool isScalpInitialized_ = false;
    bool showScalpDebug_ = false;
    bool showScalpFlow_ = false;

    // ブラシストローク開始時の座標スナップショット（既存の ExecuteCommand に渡す用）
    std::vector<int> brushMovedIndices_;
    std::vector<Vector3> brushOldPositions_;

    // --- 詳細編集用パラメータ ---
    int selectedGuideIndices_[3] = { 0, -1, -1 };
    bool blendMode_ = false;
    std::vector<int> selectedPointIndices_ = { 0 };
    float weights_[3] = { 1.0f, 0.0f, 0.0f };

    int selectedGuideIndex_ = 0;
    int selectedVertexIndexWithinGuide_ = -1;
    float mirrorAxisX_ = 0.0f;

    int selectedScalpModelIndex_ = 0;
    int selectedSectionTexIndex_ = 0;

    // --- 自前 3D 移動ギズモ用（Release対応） ---
    int activeGizmoAxis_ = -1; // -1: なし, 0: X軸, 1: Y軸, 2: Z軸
    bool isGizmoUsingLastFrame_ = false;
    std::map<int, Vector3> gizmoOldPositions_;
    Vector3 gizmoStartCenter_ = { 0.0f, 0.0f, 0.0f };
    Vector3 gizmoDragStartHitWorld_ = { 0.0f, 0.0f, 0.0f };
    bool isDrawPoint_ = true;

    bool isUIInitialized_ = false;
    std::vector<std::string>registeredBindKeys_;
    // std::vector<std::string>registeredEventNames_;
    std::vector<std::pair<std::string, uint64_t>> registeredEvents_;

private:
    Vector3 newGuidePos = { 0.0f, 0.19f, 0.0f };
    Vector3 newGuideDir = { 0.0f, 0.0f, 1.0f };
    float newGuideLength = 0.4f;
    float newGuideRootRad = 0.015f;
    float newGuideTipRad = 0.002f;
    float newGuideRootCol[3] = { 0.1f, 0.05f, 0.02f };
    float newGuideTipCol[3] = { 0.5f, 0.3f,  0.15f };

private:
    void AddGuide(const Vector3& rootPosition, const Vector3& direction, float totalLength,
        float rootRadius, float tipRadius, const Vector3& rootColor, const Vector3& tipColor);
    int addGuideNum_ = 8;

    void AddGuideFromSpline(const std::vector<MathUtils::Spline::Node<Vector3>*>& splineNodes,
        float rootRadius, float tipRadius, const Vector3& rootColor, const Vector3& tipColor);

    bool CreateMirrorGuide(uint32_t sourceGuideIndex, float mirrorAxisX = 0.0f);

    // キャラメイク用ヘルパー：現在の髪色グラデーションを全ガイドへ適用
    void ApplyHairColorGradient(const Vector3& rootColor, const Vector3& tipColor);
    
    // 自前 3D 移動ギズモの描画＆ドラッグ更新
    void UpdateAndDraw3DGizmo(const Ray& mouseRay, bool mouseTriggered, bool mouseDown, bool mouseReleased);

    // 7ブロック＆3Dブラシ用ヘルパー
    void EnsureScalpInitialized();
    void RegenerateFromRecipe(uint32_t seedOffset = 0);
    void DrawScalpDebug3D();
    bool BuildScalpFromModelAndTexture(const std::string& modelName, const std::string& textureName);

    std::unique_ptr<HermiteEditor> hermiteEditor_ = nullptr;
    bool isEditingSpline_ = false;

private:
    void AddChildStrand(int parentGuideIds[3],
        float parentWeights[3],
        const Vector2& offset,
        uint32_t vertexCount,
        float lengthScale,
        float twistAngle,
        float clumpForce
    );

    void ApplyHairPresetColor(const Vector3& tipColor);

    // ===========================
    // 【 DataBinfやらEventやら 】
    // ===========================
public:
    void Initialize();

    void RegisterInitialBindings();

    void RegisterAllEvents();

    void UnregisterUI();

public:
    HairGuideEditor(Hair* hair) : BaseEditor("Hair Guide Editor"), hairSystem_(hair) {
        Initialize();
    }
    ~HairGuideEditor();

    void Update() override;
    void DrawUI() override;

    bool SaveHairSaveData(const std::string& filename, const Strands::HairSaveData& saveData);
    bool LoadHairSaveData(const std::string& filename, Strands::HairSaveData& outSaveData);
    bool SaveToFile(const std::string& filename);
    bool LoadFromFile(const std::string& filename, Fngine* engine);

    // データをJSON形式のテキストとして書き出す関数
    void SaveHairDataToJson(const std::string& filePath, GuideCurve::ControllerPoint* data, uint32_t count) {
        if (filePath.empty() || !data || count == 0) return;

        std::ofstream ofs(filePath);
        if (!ofs.is_open()) return;

        ofs << std::setprecision(6) << std::fixed;
        ofs << "[\n";

        for (uint32_t i = 0; i < count; ++i) {
            const auto& p = data[i];

            ofs << "  {\n";
            ofs << "    \"position\": {\"x\": " << p.position.x << ", \"y\": " << p.position.y << ", \"z\": " << p.position.z << "},\n";
            ofs << "    \"radius\": " << p.radius << ",\n";
            ofs << "    \"color\": {\"x\": " << p.color.x << ", \"y\": " << p.color.y << ", \"z\": " << p.color.z << "},\n";
            ofs << "    \"nextToLength\": " << p.nextToLength << ",\n";
            ofs << "    \"homePosition\": {\"x\": " << p.homePosition.x << ", \"y\": " << p.homePosition.y << ", \"z\": " << p.homePosition.z << "},\n";
            ofs << "    \"physicsWeight\": " << p.physicsWeight << "\n";
            ofs << "  }";

            if (i < count - 1) {
                ofs << ",";
            }
            ofs << "\n";
        }

        ofs << "]\n";
        ofs.close();
    }

    // JSONテキストファイルを解析して、Mappedメモリに流し込む関数
    void LoadHairDataFromJson(const std::string& filePath, GuideCurve::ControllerPoint* data, uint32_t maxCount, Hair* hairSystem) {
        if (filePath.empty() || !data || maxCount == 0) return;

        std::ifstream ifs(filePath);
        if (!ifs.is_open()) return;

        std::string line;
        uint32_t index = 0;
        bool inObject = false;

        GuideCurve::ControllerPoint tempPoint = {};

        while (std::getline(ifs, line) && index < maxCount) {
            if (line.find("{") != std::string::npos &&
                line.find("\"position\"") == std::string::npos &&
                line.find("\"color\"") == std::string::npos &&
                line.find("\"homePosition\"") == std::string::npos) {

                inObject = true;
                tempPoint = {};
            }

            if (inObject) {
                size_t pos_pos = line.find("\"position\":");
                if (pos_pos != std::string::npos) {
                    float x = 0, y = 0, z = 0;
                    if (sscanf_s(line.c_str() + pos_pos, "\"position\": {\"x\": %f, \"y\": %f, \"z\": %f}", &x, &y, &z) == 3) {
                        tempPoint.position = { x, y, z };
                    }
                }

                size_t pos_rad = line.find("\"radius\":");
                if (pos_rad != std::string::npos) {
                    float r = 0;
                    if (sscanf_s(line.c_str() + pos_rad, "\"radius\": %f", &r) == 1) {
                        tempPoint.radius = r;
                    }
                }

                size_t pos_col = line.find("\"color\":");
                if (pos_col != std::string::npos) {
                    float x = 0, y = 0, z = 0;
                    if (sscanf_s(line.c_str() + pos_col, "\"color\": {\"x\": %f, \"y\": %f, \"z\": %f}", &x, &y, &z) == 3) {
                        tempPoint.color = { x, y, z };
                    }
                }

                size_t pos_len = line.find("\"nextToLength\":");
                if (pos_len != std::string::npos) {
                    float len = 0;
                    if (sscanf_s(line.c_str() + pos_len, "\"nextToLength\": %f", &len) == 1) {
                        tempPoint.nextToLength = len;
                    }
                }

                size_t pos_home = line.find("\"homePosition\":");
                if (pos_home != std::string::npos) {
                    float x = 0, y = 0, z = 0;
                    if (sscanf_s(line.c_str() + pos_home, "\"homePosition\": {\"x\": %f, \"y\": %f, \"z\": %f}", &x, &y, &z) == 3) {
                        tempPoint.homePosition = { x, y, z };
                    }
                }

                size_t pos_weight = line.find("\"physicsWeight\":");
                if (pos_weight != std::string::npos) {
                    float w = 0;
                    if (sscanf_s(line.c_str() + pos_weight, "\"physicsWeight\": %f", &w) == 1) {
                        tempPoint.physicsWeight = w;
                    }
                }
            }

            if (line.find("}") != std::string::npos &&
                line.find("\"position\"") == std::string::npos &&
                line.find("\"color\"") == std::string::npos &&
                line.find("\"homePosition\"") == std::string::npos) {

                if (inObject) {
                    data[index] = tempPoint;
                    index++;
                    inObject = false;
                }
            }
        }

        ifs.close();

        if (index > 0) {
            hairSystem->RequestNotifyUpdate();
        }
    }
};