#include "ActionLogicRegistry.h"
#include "DynamicObjectManager.h"
#include "DataBindingHub.h"
#include "../../Physics/RigidBody.h"
#include "../../Status/SpiritCasterComponent.h"

void ActionLogicRegistry::InitializeEvalLogic() {
    // =========================================================
    // 評価関数 (Evaluate) のプリセット
    // =========================================================

    // [Player用] メイン攻撃ボタン押下
    RegisterEval("Input_MainAttackPressed", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.5f; // 実行中は維持
        return (ctx.input.mainAction == ButtonState::Pressed) ? 1.0f : 0.0f;
        });

    // [Player用] サブ移動（回避/ジャンプ）ボタン押下
    RegisterEval("Input_SubMovePressed", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.5f;
        return (ctx.input.subMove == ButtonState::Pressed) ? 1.5f : 0.0f;
        });

    // [Player用] 魔法ボタン押下
    RegisterEval("Input_MagicPressed", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.5f;
        return (ctx.input.magicAction == ButtonState::Pressed) ? 1.1f : 0.0f;
        });

    // [Player用] 魔法ボタン押下 ＋ 指定スロット(param1: 0~3)が使用可能なら高スコア
    RegisterEval("Magic_InputAndCanCastSlot", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.8f;
        if (ctx.input.magicAction != ButtonState::Pressed) return 0.0f;

        auto* caster = ctx.owner ? ctx.owner->GetComponent<SpiritCasterComponent>() : nullptr;
        int slot = static_cast<int>(ctx.node->param1);
        if (!caster || !caster->CanCastSlot(slot)) return 0.0f;

        return 1.35f;
        });

    // [AI/Enemy用] ターゲットが param2(デフォルト15m)以内 かつ スロット(param1: 0~3)が使用可能なら高スコア
    RegisterEval("AI_CanCastSlotInRange", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.8f;
        auto* caster = ctx.owner ? ctx.owner->GetComponent<SpiritCasterComponent>() : nullptr;
        int slot = static_cast<int>(ctx.node->param1);
        if (!caster || !caster->CanCastSlot(slot)) return 0.0f;

        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName);
        if (!target) return 0.0f;

        float maxRange = (ctx.node->param2 > 0.0f) ? ctx.node->param2 : 15.0f;
        float dist = Length(Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition()));
        return (dist <= maxRange) ? 1.3f : 0.0f;
        });

    // [Enemy/AI用] ターゲット(paramStr, デフォルト"Player")との距離が param1 以内なら高評価
    RegisterEval("AI_TargetWithinRange", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.6f;
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName);
        if (!target || !ctx.owner) return 0.0f;

        float maxRange = (ctx.node->param1 > 0.0f) ? ctx.node->param1 : 3.0f;
        float dist = Length(Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition()));
        if (dist > maxRange) return 0.0f;

        // 近いほどスコアが高い (0.5 ~ 1.0)
        return 1.0f - (dist / maxRange) * 0.5f;
        });

    // [汎用] DataBindingHub のキー(paramStr)の値が param1 以下ならスコア 1.0
    RegisterEval("Bind_ValueLessEqual", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.5f;
        if (ctx.node->paramStr.empty()) return 0.0f;
        float val = DataBindingHub::GetInstance()->GetFloat(ctx.node->paramStr, 9999.0f);
        return (val <= ctx.node->param1) ? 1.0f : 0.0f;
        });

    // [AI用] ターゲットの距離が param1(最小) ～ param2(最大) の範囲内なら高評価
    RegisterEval("AI_TargetDistanceBetween", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.6f;
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName);
        if (!target || !ctx.owner) return 0.0f;

        float minRange = ctx.node->param1;
        float maxRange = (ctx.node->param2 > 0.0f) ? ctx.node->param2 : 10.0f;
        float dist = Length(Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition()));

        if (dist < minRange || dist > maxRange) return 0.0f;
        return 1.0f;
        });

    // [AI用] ターゲットが「攻撃中」かつ距離が param1 以内なら超高評価（見切り・ガード用）
    RegisterEval("AI_TargetIsAttackingNear", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.8f;
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName);
        if (!target || !ctx.owner) return 0.0f;

        float maxRange = (ctx.node->param1 > 0.0f) ? ctx.node->param1 : 4.0f;
        float dist = Length(Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition()));
        if (dist > maxRange) return 0.0f;

        // DataBindingHub から相手の現在のアクション名を取得！
        std::string targetAction = DataBindingHub::GetInstance()->GetString(targetName + ".Action", "");
        if (targetAction.find("Attack") != std::string::npos || targetAction.find("Slash") != std::string::npos) {
            return 1.8f; // 通常攻撃(1.0)より圧倒的に高いスコアで割り込み・優先！
        }
        return 0.0f;
        });

    // [AI用] 自分のHP割合(%)が param1 以下 かつ ターゲット距離が param2 以上（ピンチ時の遠距離大技用）
    RegisterEval("AI_LowHpAndFar", [](const ActionContext& ctx) -> float {
        if (ctx.isCurrentNode) return 0.7f;
        if (!ctx.owner) return 0.0f;

        std::string myName = ctx.owner->GetName();
        float hp = DataBindingHub::GetInstance()->GetFloat(myName + ".HP", 100.0f);
        float maxHp = DataBindingHub::GetInstance()->GetFloat(myName + ".MaxHP", 100.0f);
        if (maxHp <= 0.0f) return 0.0f;

        float hpPercent = (hp / maxHp) * 100.0f;
        float thresholdPercent = (ctx.node->param1 > 0.0f) ? ctx.node->param1 : 50.0f;
        if (hpPercent > thresholdPercent) return 0.0f;

        auto* target = DynamicObjectManager::GetInstance()->FindObject("Player");
        if (!target) return 0.0f;
        float dist = Length(Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition()));
        float minRange = (ctx.node->param2 > 0.0f) ? ctx.node->param2 : 5.0f;

        return (dist >= minRange) ? 1.4f : 0.0f;
        });

    // [汎用] 前の行動からの確定派生用（常にスコア 1.0 を返す）
    RegisterEval("AlwaysTrue", [](const ActionContext& ctx) -> float {
        return ctx.isCurrentNode ? 0.5f : 1.0f;
        });
}