#pragma once
#include "Hair/IHair.h"
#include "Hair/ScalpMesh.h"
#include <vector>
#include <cstdint>

// ============================================================================
//  1. ブラシの種類
// ============================================================================
enum class HairBrushMode : uint8_t {
    Comb = 0,   // 撫でる・流す（ドラッグ方向に曲げる）
    Smooth = 1, // 整える（隣接点と平均化して滑らかにする）
    Volume = 2, // 広げる（外側に膨らませる）
    Pinch = 3,  // まとめる（毛束を内側に寄せる）
    Cut = 4     // 切る（触れた箇所より先の毛先を切り揃える）
};

// ============================================================================
//  2. ブラシ設定パラメータ
// ============================================================================
struct HairBrushConfig {
    HairBrushMode mode = HairBrushMode::Comb;
    float radius = 0.035f;      // ブラシ影響半径（ワールド空間 m）
    float strength = 0.45f;     // ブラシ強さ (0.01 ~ 1.0)
    bool symmetryX = false;      // X軸左右対称モード
    bool preserveLength = true; // 撫でた時に髪の全長が伸び縮みしないよう長さ拘束を保つ
    bool lockRoot = true;       // 根元(index 0)を動かさない
};

// ============================================================================
//  3. Undo / Redo 用のストロークスナップショット
// ============================================================================
struct HairBrushSnapshot {
    std::vector<GuideCurve::ControllerPoint> points;
    std::vector<GuideCurve::GuideInfo> guideInfos;
};

// ============================================================================
//  4. 3Dスタイリングブラシクラス
// ============================================================================
class HairStylingBrush {
public:
    HairStylingBrush() = default;
    ~HairStylingBrush() = default;

    bool UpdateBrush(
        Hair* hairSystem,
        const ScalpSegmentationConfig& scalpConfig,
        const Vector3& rayOrigin,
        const Vector3& rayDir,
        bool isMouseDown,
        bool isMousePressed,
        bool isMouseReleased
    );

    bool HasHoverHit() const { return hasHoverHit_; }
    const Vector3& GetBrushWorldPos() const { return brushWorldPos_; }
    bool IsStroking() const { return isStroking_; }

    // Undo / Redo 操作
    bool CanUndo() const { return !undoStack_.empty(); }
    bool CanRedo() const { return !redoStack_.empty(); }
    bool Undo(Hair* hairSystem);
    bool Redo(Hair* hairSystem);
    void ClearHistory();

    HairBrushConfig& GetConfig() { return config_; }
    const HairBrushConfig& GetConfig() const { return config_; }

private:
    bool RaycastHairGuides(
        Hair* hairSystem,
        const Vector3& rayOrigin,
        const Vector3& rayDir,
        Vector3& outWorldHit,
        Vector3& outRayPlaneNormal
    ) const;

    void ApplyBrushDeformation(
        Hair* hairSystem,
        const ScalpSegmentationConfig& scalpConfig,
        const Vector3& worldCenter,
        const Vector3& worldDelta
    );

    void ApplyScissorsCut(
        Hair* hairSystem,
        const Vector3& worldCenter
    );

    void EnforceGuideSegmentLengths(
        GuideCurve::ControllerPoint* points,
        const GuideCurve::GuideInfo& info,
        const std::vector<float>& originalSegmentLengths
    );

    void RecordUndoSnapshot(Hair* hairSystem);
    void ApplySnapshot(Hair* hairSystem, const HairBrushSnapshot& snapshot);

private:
    HairBrushConfig config_{};

    bool hasHoverHit_ = false;
    bool isStroking_ = false;
    Vector3 brushWorldPos_ = { 0.0f, 0.0f, 0.0f };
    Vector3 prevBrushWorldPos_ = { 0.0f, 0.0f, 0.0f };
    Vector3 strokePlaneNormal_ = { 0.0f, 0.0f, 1.0f };

    std::vector<HairBrushSnapshot> undoStack_;
    std::vector<HairBrushSnapshot> redoStack_;
    static constexpr size_t kMaxHistory = 32;
};