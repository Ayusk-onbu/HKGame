#include "Action.h"
#include "DynamicObject.h"
#include "../../Controller/Controller.h"
#include "../../Skinning/SkinningComponent.h"
#include "../../Physics/ColliderComponent.h"
#include "../../Status/DamageSource.h"
#include "ActionLogicRegistry.h"
#include "EventManager.h"
#include "ImGuiManager.h"
#include <algorithm>

void ActionComponent::AddNode(const ActionNode& node, bool isRoot) {
    nodes_[node.id] = node;
    if (isRoot) {
        if (std::find(rootNodeIds_.begin(), rootNodeIds_.end(), node.id) == rootNodeIds_.end()) {
            rootNodeIds_.push_back(node.id);
        }
    }
}

void ActionComponent::RemoveNode(int id) {
    if (currentNode_ && currentNode_->id == id) {
        StopCurrentAction();
    }
    nodes_.erase(id);
    std::erase(rootNodeIds_, id);
    // 他ノードの nextNodeIds からも掃除
    for (auto& [_, n] : nodes_) {
        std::erase(n.nextNodeIds, id);
    }
}

void ActionComponent::ClearNodes() {
    StopCurrentAction();
    nodes_.clear();
    rootNodeIds_.clear();
}

ActionNode* ActionComponent::GetNode(int id) {
    auto it = nodes_.find(id);
    return (it != nodes_.end()) ? &it->second : nullptr;
}

void ActionComponent::ForceTransition(int nodeId) {
    CommandState emptyInput{};
    if (auto* ctrl = master_ ? master_->GetComponent<ControllerComponent>() : nullptr) {
        emptyInput = ctrl->GetCommand();
    }
    if (ActionNode* target = GetNode(nodeId)) {
        EnterNode(target, emptyInput);
    }
}

void ActionComponent::StopCurrentAction() {
    CommandState emptyInput{};
    ExitCurrentNode(emptyInput);
}

void ActionComponent::EnterNode(ActionNode* nextNode, const CommandState& input) {
    if (!nextNode || !master_) return;

    ExitCurrentNode(input);

    currentNode_ = nextNode;
    elapsedTime_ = 0.0f;

    // 1. 既存コンポーネントとの自動連携
    if (!currentNode_->animName.empty()) {
        if (auto* skin = master_->GetComponent<SkinningComponent>()) {
            skin->PlayAnimation(currentNode_->animName, currentNode_->animLoop);
        }
    }
    if (currentNode_->resetHitHistory) {
        if (auto* col = master_->GetComponent<ColliderComponent>()) {
            col->ResetHitHistory();
        }
    }
    if (auto* dmg = master_->GetComponent<DamageSourceComponent>()) {
        dmg->SetMotionMultiplier(currentNode_->motionMultiplier);
    }
    if (!currentNode_->onEnterEvent.empty()) {
        DynamicEventPayload payload;
        payload.Set("senderName", master_->GetName());
        payload.Set("actionName", currentNode_->name);
        EventManager::GetInstance()->FireDynamicEvent(currentNode_->onEnterEvent, payload);
    }

    // 2. ActionLogicRegistry から OnEnter 関数を引いて実行
    if (!currentNode_->enterFuncName.empty()) {
        if (auto enterFunc = ActionLogicRegistry::GetInstance()->GetEnter(currentNode_->enterFuncName)) {
            ActionContext ctx{ master_, currentNode_, input, 0.0f, 0.0f, 0.0f, true };
            enterFunc(ctx);
        }
    }
}

void ActionComponent::ExitCurrentNode(const CommandState& input) {
    if (!currentNode_ || !master_) return;

    if (!currentNode_->onExitEvent.empty()) {
        DynamicEventPayload payload;
        payload.Set("senderName", master_->GetName());
        payload.Set("actionName", currentNode_->name);
        EventManager::GetInstance()->FireDynamicEvent(currentNode_->onExitEvent, payload);
    }

    // ActionLogicRegistry から OnExit 関数を引いて実行
    if (!currentNode_->exitFuncName.empty()) {
        if (auto exitFunc = ActionLogicRegistry::GetInstance()->GetExit(currentNode_->exitFuncName)) {
            float normTime = (currentNode_->duration > 0.0f)
                ? std::clamp(elapsedTime_ / currentNode_->duration, 0.0f, 1.0f)
                : 0.0f;
            ActionContext ctx{ master_, currentNode_, input, 0.0f, elapsedTime_, normTime, true };
            exitFunc(ctx);
        }
    }

    currentNode_ = nullptr;
    elapsedTime_ = 0.0f;
}

void ActionComponent::Update(float deltaTime) {
    if (!master_) return;

    // 脳みそ (ControllerComponent) から最新コマンドを取得
    CommandState input{};
    if (auto* ctrl = master_->GetComponent<ControllerComponent>()) {
        input = ctrl->GetCommand();
    }

    // 評価候補となるノードIDリストを構築
    std::vector<int> candidateIds;
    if (currentNode_ == nullptr) {
        // 自由状態：ルートノード群すべてが候補
        candidateIds = rootNodeIds_;
    }
    else {
        // 実行中：まず「自分自身（継続）」を候補に入れる
        candidateIds.push_back(currentNode_->id);

        // キャンセル可能時間を過ぎていれば、接続先の nextNodeIds も候補に加える！
        if (elapsedTime_ >= currentNode_->cancelableTime) {
            for (int nextId : currentNode_->nextNodeIds) {
                candidateIds.push_back(nextId);
            }
        }
    }

    // 3. 候補の中から最も評価値（スコア）が高いノードを選出
    ActionNode* bestNode = nullptr;
    float bestScore = 0.0f;

    for (int id : candidateIds) {
        ActionNode* candidate = GetNode(id);
        if (!candidate) continue;

        bool isSelf = (candidate == currentNode_);
        float normTime = (candidate->duration > 0.0f && isSelf)
            ? std::clamp(elapsedTime_ / candidate->duration, 0.0f, 1.0f)
            : 0.0f;

        ActionContext ctx{
            master_,
            candidate,
            input,
            deltaTime,
            isSelf ? elapsedTime_ : 0.0f,
            normTime,
            isSelf
        };

        float score = candidate->Evaluate(ctx);
        if (score > bestScore) {
            bestScore = score;
            bestNode = candidate;
        }
    }

    lastBestScore_ = bestScore;

    // 選ばれたノードが現在のノードと異なるなら遷移（Exit -> Enter）
    if (bestNode != currentNode_) {
        if (bestNode != nullptr) {
            EnterNode(bestNode, input);
        }
        else {
            ExitCurrentNode(input);
        }
    }

    // 現在のアクションを実行・更新
    if (currentNode_) {
        elapsedTime_ += deltaTime;

        float normTime = (currentNode_->duration > 0.0f)
            ? std::clamp(elapsedTime_ / currentNode_->duration, 0.0f, 1.0f)
            : 0.0f;

        ActionContext execCtx{
            master_,
            currentNode_,
            input,
            deltaTime,
            elapsedTime_,
            normTime,
            true
        };

        ActionStatus status = ActionStatus::Running;
        if (!currentNode_->updateFuncName.empty()) {
            if (auto updateFunc = ActionLogicRegistry::GetInstance()->GetUpdate(currentNode_->updateFuncName)) {
                status = updateFunc(execCtx);
            }
        }
        else if (currentNode_->duration > 0.0f && elapsedTime_ >= currentNode_->duration) {
            status = ActionStatus::Success;
        }

        if (status == ActionStatus::Success || status == ActionStatus::Failure) {
            ExitCurrentNode(input);
        }
    }
}

json ActionComponent::Serialize() const {
    json j;
    j["rootNodeIds"] = rootNodeIds_;
    json nodesArr = json::array();
    for (const auto& [id, node] : nodes_) {
        nodesArr.push_back({
            {"id", node.id},
            {"name", node.name},
            {"nextNodeIds", node.nextNodeIds},
            {"evalFuncName", node.evalFuncName},
            {"enterFuncName", node.enterFuncName},
            {"updateFuncName", node.updateFuncName},
            {"exitFuncName", node.exitFuncName},
            {"param1", node.param1},
            {"param2", node.param2},
            {"paramStr", node.paramStr},
            {"duration", node.duration},
            {"cancelableTime", node.cancelableTime},
            {"activeBonus", node.activeBonus},
            {"baseScore", node.baseScore},
            {"allowMovement", node.allowMovement},
            {"speedMultiplier", node.speedMultiplier},
            {"animName", node.animName},
            {"animLoop", node.animLoop},
            {"motionMultiplier", node.motionMultiplier},
            {"resetHitHistory", node.resetHitHistory},
            {"onEnterEvent", node.onEnterEvent},
            {"onExitEvent", node.onExitEvent}
            });
    }
    j["nodes"] = nodesArr;
    return j;
}

void ActionComponent::Deserialize(const json& j) {
    ClearNodes();
    if (j.contains("rootNodeIds")) {
        rootNodeIds_ = j["rootNodeIds"].get<std::vector<int>>();
    }
    if (j.contains("nodes") && j["nodes"].is_array()) {
        for (const auto& nj : j["nodes"]) {
            ActionNode node;
            node.id = nj.value("id", 0);
            node.name = nj.value("name", "Action");
            if (nj.contains("nextNodeIds")) node.nextNodeIds = nj["nextNodeIds"].get<std::vector<int>>();
            node.evalFuncName = nj.value("evalFuncName", "");
            node.enterFuncName = nj.value("enterFuncName", "");
            node.updateFuncName = nj.value("updateFuncName", "");
            node.exitFuncName = nj.value("exitFuncName", "");
            node.param1 = nj.value("param1", 0.0f);
            node.param2 = nj.value("param2", 0.0f);
            node.paramStr = nj.value("paramStr", "");
            node.duration = nj.value("duration", 0.5f);
            node.cancelableTime = nj.value("cancelableTime", 0.25f);
            node.activeBonus = nj.value("activeBonus", 0.25f);
            node.baseScore = nj.value("baseScore", 0.0f);
            node.allowMovement = nj.value("allowMovement", false);
            node.speedMultiplier = nj.value("speedMultiplier", 1.0f);
            node.animName = nj.value("animName", "");
            node.animLoop = nj.value("animLoop", false);
            node.motionMultiplier = nj.value("motionMultiplier", 1.0f);
            node.resetHitHistory = nj.value("resetHitHistory", false);
            node.onEnterEvent = nj.value("onEnterEvent", "");
            node.onExitEvent = nj.value("onExitEvent", "");
            nodes_[node.id] = node;
        }
    }
}

void ActionComponent::DrawUI() {
#ifdef USE_IMGUI
    if (!ImGui::TreeNode("Action Component (Utility Graph)")) {
        return;
    }

    // --- ヘッダーステータスバー ---
    ImGui::Text("Current: [%d] %s", GetCurrentActionId(), GetCurrentActionName().c_str());
    ImGui::SameLine(260.0f);
    ImGui::Text("Time: %.2fs | BestScore: %.2f", elapsedTime_, lastBestScore_);
    ImGui::SameLine(490.0f);
    ImGui::TextColored(
        IsMovementAllowed() ? ImVec4(0.4f, 0.9f, 0.4f, 1.0f) : ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
        "Move: %s (x%.1f)", IsMovementAllowed() ? "ON" : "LOCK", GetSpeedMultiplier()
    );

    // --- ツールバー（新規追加・停止・整列） ---
    static int newNodeId = 1;
    static char newNodeName[64] = "NewAction";
    static bool newNodeIsRoot = true;

    ImGui::SetNextItemWidth(65.0f);
    ImGui::InputInt("ID##NewNode", &newNodeId, 0);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputText("Name##NewNode", newNodeName, sizeof(newNodeName));
    ImGui::SameLine();
    ImGui::Checkbox("Root", &newNodeIsRoot);
    ImGui::SameLine();
    if (ImGui::Button("+ Add Node")) {
        while (nodes_.find(newNodeId) != nodes_.end()) newNodeId++;
        ActionNode newNode;
        newNode.id = newNodeId;
        newNode.name = newNodeName;
        newNode.hasEditorPos = true;
        newNode.editorPosX = 40.0f - canvasScrollX_ + (nodes_.size() % 4) * 210.0f;
        newNode.editorPosY = 40.0f - canvasScrollY_ + (nodes_.size() / 4) * 120.0f;
        AddNode(newNode, newNodeIsRoot);
        selectedNodeId_ = newNodeId;
        newNodeId++;
    }
    ImGui::SameLine();
    if (ImGui::Button("Auto Layout")) {
        // ルートノードを左列、派生ノードを右列に自動整列
        int col0 = 0, col1 = 0;
        for (auto& [id, node] : nodes_) {
            bool isRoot = (std::find(rootNodeIds_.begin(), rootNodeIds_.end(), id) != rootNodeIds_.end());
            node.hasEditorPos = true;
            if (isRoot) {
                node.editorPosX = 40.0f;
                node.editorPosY = 30.0f + col0++ * 115.0f;
            }
            else {
                node.editorPosX = 310.0f;
                node.editorPosY = 30.0f + col1++ * 115.0f;
            }
        }
        canvasScrollX_ = 0.0f;
        canvasScrollY_ = 0.0f;
    }
    if (currentNode_) {
        ImGui::SameLine();
        if (ImGui::Button("Stop Action")) {
            StopCurrentAction();
        }
    }

    // 初回表示時に未配置ノードがあれば自動配置
    {
        int idx = 0;
        for (auto& [id, node] : nodes_) {
            if (!node.hasEditorPos) {
                bool isRoot = (std::find(rootNodeIds_.begin(), rootNodeIds_.end(), id) != rootNodeIds_.end());
                node.editorPosX = isRoot ? 40.0f : 310.0f;
                node.editorPosY = 30.0f + idx * 110.0f;
                node.hasEditorPos = true;
            }
            idx++;
        }
    }

    // =========================================================
    // 1. ビジュアルノードグラフキャンバス
    // =========================================================
    ImGui::TextDisabled("Graph View: [Left-Drag] Move Node  [Right-Pin Drag] Connect  [Middle-Drag] Pan");
    ImVec2 canvasSize(ImGui::GetContentRegionAvail().x, 340.0f);
    ImGui::BeginChild("ActionNodeCanvas", canvasSize, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
    ImVec2 canvasEnd(canvasOrigin.x + canvasSize.x, canvasOrigin.y + canvasSize.y);

    // 背景グリッド描画
    drawList->AddRectFilled(canvasOrigin, canvasEnd, IM_COL32(22, 25, 32, 255));
    const float gridStep = 32.0f;
    for (float x = fmodf(canvasScrollX_, gridStep); x < canvasSize.x; x += gridStep) {
        drawList->AddLine(ImVec2(canvasOrigin.x + x, canvasOrigin.y), ImVec2(canvasOrigin.x + x, canvasEnd.y), IM_COL32(40, 45, 56, 180));
    }
    for (float y = fmodf(canvasScrollY_, gridStep); y < canvasSize.y; y += gridStep) {
        drawList->AddLine(ImVec2(canvasOrigin.x, canvasOrigin.y + y), ImVec2(canvasEnd.x, canvasOrigin.y + y), IM_COL32(40, 45, 56, 180));
    }

    // 中ボタンドラッグでキャンバスパン
    if (ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        ImVec2 delta = ImGui::GetIO().MouseDelta;
        canvasScrollX_ += delta.x;
        canvasScrollY_ += delta.y;
    }

    const float nodeW = 185.0f;
    const float nodeH = 88.0f;

    // 評価候補リストの判定用
    CommandState previewInput{};
    if (auto* ctrl = master_ ? master_->GetComponent<ControllerComponent>() : nullptr) {
        previewInput = ctrl->GetCommand();
    }
    bool canBranchNow = (currentNode_ == nullptr) || (elapsedTime_ >= currentNode_->cancelableTime);

    // --- 遷移ライン（ベジェ曲線＋矢印）を先に描画 ---
    for (const auto& [id, node] : nodes_) {
        ImVec2 p1(
            canvasOrigin.x + canvasScrollX_ + node.editorPosX + nodeW,
            canvasOrigin.y + canvasScrollY_ + node.editorPosY + nodeH * 0.5f
        );

        for (int nextId : node.nextNodeIds) {
            ActionNode* target = GetNode(nextId);
            if (!target) continue;

            ImVec2 p2(
                canvasOrigin.x + canvasScrollX_ + target->editorPosX,
                canvasOrigin.y + canvasScrollY_ + target->editorPosY + nodeH * 0.5f
            );

            bool isActiveEdge = (currentNode_ && currentNode_->id == id);
            ImU32 lineCol = isActiveEdge
                ? (canBranchNow ? IM_COL32(255, 210, 60, 255) : IM_COL32(100, 180, 255, 220))
                : IM_COL32(130, 145, 170, 160);
            float thickness = isActiveEdge ? 3.0f : 2.0f;

            float tangent = (std::max)(45.0f, fabsf(p2.x - p1.x) * 0.45f);
            ImVec2 cp1(p1.x + tangent, p1.y);
            ImVec2 cp2(p2.x - tangent, p2.y);
            drawList->AddBezierCubic(p1, cp1, cp2, p2, lineCol, thickness);

            // 矢じり（三角形）
            ImVec2 tip = p2;
            drawList->AddTriangleFilled(
                tip,
                ImVec2(tip.x - 9.0f, tip.y - 5.0f),
                ImVec2(tip.x - 9.0f, tip.y + 5.0f),
                lineCol
            );
        }
    }

    // ピン接続ドラッグ中のプレビュー線
    if (connectingFromId_ != -1) {
        if (ActionNode* fromNode = GetNode(connectingFromId_)) {
            ImVec2 startPin(
                canvasOrigin.x + canvasScrollX_ + fromNode->editorPosX + nodeW,
                canvasOrigin.y + canvasScrollY_ + fromNode->editorPosY + nodeH * 0.5f
            );
            ImVec2 mousePos = ImGui::GetMousePos();
            drawList->AddBezierCubic(
                startPin,
                ImVec2(startPin.x + 50.0f, startPin.y),
                ImVec2(mousePos.x - 50.0f, mousePos.y),
                mousePos,
                IM_COL32(255, 220, 80, 255), 2.5f
            );
        }
    }

    // --- 各ノードカードの描画とインタラクション ---
    std::vector<int> sortedIds;
    for (const auto& [id, _] : nodes_) sortedIds.push_back(id);
    std::sort(sortedIds.begin(), sortedIds.end());

    for (int id : sortedIds) {
        auto& node = nodes_[id];
        ImGui::PushID(id);

        ImVec2 nMin(canvasOrigin.x + canvasScrollX_ + node.editorPosX, canvasOrigin.y + canvasScrollY_ + node.editorPosY);
        ImVec2 nMax(nMin.x + nodeW, nMin.y + nodeH);

        bool isRunning = (currentNode_ && currentNode_->id == id);
        bool isSelected = (selectedNodeId_ == id);
        bool isRoot = (std::find(rootNodeIds_.begin(), rootNodeIds_.end(), id) != rootNodeIds_.end());

        // 候補判定＆現在スコア計算
        bool isCandidate = false;
        if (currentNode_ == nullptr && isRoot) isCandidate = true;
        else if (currentNode_ != nullptr && canBranchNow) {
            isCandidate = (std::find(currentNode_->nextNodeIds.begin(), currentNode_->nextNodeIds.end(), id) != currentNode_->nextNodeIds.end());
        }

        ActionContext evalCtx{ master_, &node, previewInput, 0.0f, isRunning ? elapsedTime_ : 0.0f, 0.0f, isRunning };
        float liveScore = node.Evaluate(evalCtx);

        // ピン座標（左：入力 / 右：出力）
        ImVec2 inPinPos(nMin.x, nMin.y + nodeH * 0.5f);
        ImVec2 outPinPos(nMax.x, nMin.y + nodeH * 0.5f);

        // 出力ピンのドラッグ判定
        ImGui::SetCursorScreenPos(ImVec2(outPinPos.x - 8.0f, outPinPos.y - 8.0f));
        ImGui::InvisibleButton("##OutPin", ImVec2(16.0f, 16.0f));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            connectingFromId_ = id;
        }

        // ノード本体のドラッグ＆クリック判定
        ImGui::SetCursorScreenPos(nMin);
        ImGui::InvisibleButton("##NodeBody", ImVec2(nodeW - 10.0f, nodeH));
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            selectedNodeId_ = id;
        }
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && connectingFromId_ == -1) {
            ImVec2 delta = ImGui::GetIO().MouseDelta;
            node.editorPosX += delta.x;
            node.editorPosY += delta.y;
        }
        // ピン接続ドロップ判定
        if (connectingFromId_ != -1 && connectingFromId_ != id && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            if (ImGui::IsMouseHoveringRect(nMin, nMax)) {
                if (ActionNode* fromNode = GetNode(connectingFromId_)) {
                    if (std::find(fromNode->nextNodeIds.begin(), fromNode->nextNodeIds.end(), id) == fromNode->nextNodeIds.end()) {
                        fromNode->nextNodeIds.push_back(id);
                    }
                }
            }
        }

        // カード背景・ヘッダー・枠線描画
        ImU32 bodyBg = isRunning ? IM_COL32(28, 62, 42, 245) : IM_COL32(36, 41, 52, 240);
        ImU32 headerBg = isRunning ? IM_COL32(45, 145, 80, 255)
            : (isRoot ? IM_COL32(48, 92, 155, 255) : IM_COL32(62, 68, 84, 255));
        ImU32 borderCol = isSelected ? IM_COL32(255, 255, 255, 255)
            : (isRunning ? IM_COL32(80, 255, 130, 255)
                : (isCandidate && liveScore > 0.0f ? IM_COL32(255, 210, 60, 255) : IM_COL32(95, 105, 125, 220)));
        float borderThick = (isSelected || isRunning) ? 2.5f : 1.5f;

        drawList->AddRectFilled(nMin, nMax, bodyBg, 6.0f);
        drawList->AddRectFilled(nMin, ImVec2(nMax.x, nMin.y + 24.0f), headerBg, 6.0f, ImDrawFlags_RoundCornersTop);
        drawList->AddRect(nMin, nMax, borderCol, 6.0f, 0, borderThick);

        // ヘッダーテキスト（ID + 名前 + ROOTバッジ）
        char titleBuf[96];
        snprintf(titleBuf, sizeof(titleBuf), "[%d] %s%s", id, node.name.c_str(), isRoot ? " [R]" : "");
        drawList->AddText(ImVec2(nMin.x + 8.0f, nMin.y + 5.0f), IM_COL32(255, 255, 255, 255), titleBuf);

        // ボディ情報（評価関数名 & リアルタイムスコア）
        const char* evalLabel = node.evalFuncName.empty() ? "(No Eval)" : node.evalFuncName.c_str();
        drawList->AddText(ImVec2(nMin.x + 8.0f, nMin.y + 30.0f), IM_COL32(195, 205, 220, 255), evalLabel);

        char scoreBuf[64];
        snprintf(scoreBuf, sizeof(scoreBuf), "Score: %.2f  Dur: %.2fs", liveScore, node.duration);
        ImU32 scoreCol = (liveScore > 0.0f) ? IM_COL32(130, 240, 150, 255) : IM_COL32(140, 145, 155, 255);
        drawList->AddText(ImVec2(nMin.x + 8.0f, nMin.y + 48.0f), scoreCol, scoreBuf);

        // 実行中プログレスバー（キャンセル可能ラインも表示）
        if (node.duration > 0.0f) {
            ImVec2 barMin(nMin.x + 8.0f, nMax.y - 14.0f);
            ImVec2 barMax(nMax.x - 8.0f, nMax.y - 7.0f);
            float barW = barMax.x - barMin.x;
            drawList->AddRectFilled(barMin, barMax, IM_COL32(20, 22, 28, 255), 2.0f);

            if (isRunning) {
                float progress = std::clamp(elapsedTime_ / node.duration, 0.0f, 1.0f);
                drawList->AddRectFilled(barMin, ImVec2(barMin.x + barW * progress, barMax.y), IM_COL32(80, 240, 120, 255), 2.0f);
            }
            // キャンセル可能タイミングの縦マーカー（黄線）
            float cancelRatio = std::clamp(node.cancelableTime / node.duration, 0.0f, 1.0f);
            float cancelX = barMin.x + barW * cancelRatio;
            drawList->AddLine(ImVec2(cancelX, barMin.y - 2.0f), ImVec2(cancelX, barMax.y + 2.0f), IM_COL32(255, 210, 60, 255), 1.5f);
        }

        // 入出力ピン円描画
        drawList->AddCircleFilled(inPinPos, 5.0f, IM_COL32(180, 195, 220, 255));
        drawList->AddCircleFilled(outPinPos, 5.5f, IM_COL32(255, 200, 70, 255));

        ImGui::PopID();
    }

    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        connectingFromId_ = -1;
    }

    ImGui::EndChild();

    // =========================================================
    // 2. 選択中ノードの詳細インスペクタ
    // =========================================================
    ImGui::Separator();
    ActionNode* selectedNode = GetNode(selectedNodeId_);
    if (!selectedNode) {
        ImGui::TextDisabled("Click any node in the graph above to edit its properties.");
        ImGui::TreePop();
        return;
    }

    auto* reg = ActionLogicRegistry::GetInstance();
    int id = selectedNode->id;
    bool isRoot = (std::find(rootNodeIds_.begin(), rootNodeIds_.end(), id) != rootNodeIds_.end());

    ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "Selected Node: [%d] %s", id, selectedNode->name.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Force Trigger")) {
        ForceTransition(id);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete Node")) {
        RemoveNode(id);
        selectedNodeId_ = -1;
        ImGui::TreePop();
        return;
    }

    char nameBuf[64]{};
    strncpy_s(nameBuf, selectedNode->name.c_str(), sizeof(nameBuf) - 1);
    if (ImGui::InputText("Action Name", nameBuf, sizeof(nameBuf))) {
        selectedNode->name = nameBuf;
    }
    if (ImGui::Checkbox("Is Root Entry", &isRoot)) {
        if (isRoot) rootNodeIds_.push_back(id);
        else std::erase(rootNodeIds_, id);
    }

    ImGui::Separator();
    reg->DrawFuncPicker("Evaluate Func", selectedNode->evalFuncName, reg->GetEvalNames());
    reg->DrawFuncPicker("OnEnter Func", selectedNode->enterFuncName, reg->GetEnterNames());
    reg->DrawFuncPicker("OnUpdate Func", selectedNode->updateFuncName, reg->GetUpdateNames());
    reg->DrawFuncPicker("OnExit Func", selectedNode->exitFuncName, reg->GetExitNames());

    ImGui::DragFloat("Param 1", &selectedNode->param1, 0.1f);
    ImGui::DragFloat("Param 2", &selectedNode->param2, 0.1f);
    char paramBuf[128]{};
    strncpy_s(paramBuf, selectedNode->paramStr.c_str(), sizeof(paramBuf) - 1);
    if (ImGui::InputText("Param Str", paramBuf, sizeof(paramBuf))) {
        selectedNode->paramStr = paramBuf;
    }

    ImGui::Separator();
    ImGui::DragFloat("Duration", &selectedNode->duration, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("Cancelable Time", &selectedNode->cancelableTime, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("Base Score", &selectedNode->baseScore, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("Active Bonus", &selectedNode->activeBonus, 0.05f, 0.0f, 5.0f);
    ImGui::Checkbox("Allow Movement", &selectedNode->allowMovement);
    ImGui::DragFloat("Speed Multiplier", &selectedNode->speedMultiplier, 0.05f, 0.0f, 3.0f);

    ImGui::Separator();
    char animBuf[64]{};
    strncpy_s(animBuf, selectedNode->animName.c_str(), sizeof(animBuf) - 1);
    if (ImGui::InputText("Anim Name", animBuf, sizeof(animBuf))) {
        selectedNode->animName = animBuf;
    }
    ImGui::Checkbox("Anim Loop", &selectedNode->animLoop);
    ImGui::DragFloat("Motion Multiplier", &selectedNode->motionMultiplier, 0.05f, 0.0f, 10.0f);
    ImGui::Checkbox("Reset Hit History", &selectedNode->resetHitHistory);
    EventManager::GetInstance()->DrawEventPicker("OnEnter Event", selectedNode->onEnterEvent);
    EventManager::GetInstance()->DrawEventPicker("OnExit Event", selectedNode->onExitEvent);

    ImGui::Separator();
    ImGui::Text("Outgoing Transitions (or drag right pin in graph):");
    for (size_t i = 0; i < selectedNode->nextNodeIds.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        int nextId = selectedNode->nextNodeIds[i];
        ActionNode* targetNode = GetNode(nextId);
        ImGui::Text(" -> [%d] %s", nextId, targetNode ? targetNode->name.c_str() : "(Not Found)");
        ImGui::SameLine();
        if (ImGui::SmallButton("Disconnect")) {
            selectedNode->nextNodeIds.erase(selectedNode->nextNodeIds.begin() + i);
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }

    ImGui::TreePop();
#endif
}