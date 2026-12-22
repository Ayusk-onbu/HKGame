#pragma once
#include "Component.h"
#include "ActionNode.h"
#include <memory>
#include <string>

class ActionComponent : public Component {
public:
    ActionComponent() = default;
    virtual ~ActionComponent() = default;

    // 既存の DataBindingHub 連携をそのまま維持！
    void OnRegisterBindings() override {
        if (!master_) return;
        BindData("Action", [this]() { return GetCurrentActionName(); });
        BindData("ActionID", [this]() { return currentNode_ ? currentNode_->id : -1; });
        BindData("ActionTime", [this]() { return elapsedTime_; });
        BindData("CanMove", [this]() { return IsMovementAllowed(); });
        BindData("SpeedMult", [this]() { return GetSpeedMultiplier(); });
    }

    void Update(float deltaTime) override;
    void DrawUI() override;
    std::string GetComponentName() const override { return "ActionComponent"; }
    json Serialize() const override;
    void Deserialize(const json& j) override;

    // --- ノードグラフの構築 API ---
    void AddNode(const ActionNode& node, bool isRoot = true);
    void RemoveNode(int id);
    void ClearNodes();
    ActionNode* GetNode(int id);

    // 強制的に指定IDのノードへ遷移（ノックバックや死亡など割り込み用）
    void ForceTransition(int nodeId);
    // 現在の行動を強制終了して自由状態（ルート評価）へ戻す
    void StopCurrentAction();

    // --- 外部（MovementComponent 等）からの参照用インターフェース ---
    bool IsMovementAllowed() const {
        return currentNode_ ? currentNode_->allowMovement : true;
    }

    float GetSpeedMultiplier() const {
        return currentNode_ ? currentNode_->speedMultiplier : 1.0f;
    }

    std::string GetCurrentActionName() const {
        return currentNode_ ? currentNode_->name : "None/Free";
    }

    int GetCurrentActionId() const {
        return currentNode_ ? currentNode_->id : -1;
    }

private:
    void EnterNode(ActionNode* nextNode, const CommandState& input);
    void ExitCurrentNode(const CommandState& input);

private:
    std::unordered_map<int, ActionNode> nodes_; // ID -> ノード本体
    std::vector<int> rootNodeIds_;              // 自由状態から評価される入口ノードID群

    ActionNode* currentNode_ = nullptr;
    float elapsedTime_ = 0.0f;
    float lastBestScore_ = 0.0f;                // ImGui デバッグ表示用
    int selectedNodeId_ = -1;       // グラフ上で選択中のノードID
    int connectingFromId_ = -1;     // ピン接続ドラッグ中の開始ノードID
    float canvasScrollX_ = 0.0f;    // キャンバスのパンオフセットX
    float canvasScrollY_ = 0.0f;    // キャンバスのパンオフセットY
};