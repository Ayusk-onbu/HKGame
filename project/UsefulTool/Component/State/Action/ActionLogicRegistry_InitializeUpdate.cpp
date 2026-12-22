#include "ActionLogicRegistry.h"
#include "DynamicObjectManager.h"
#include "DataBindingHub.h"
#include "../../Physics/RigidBody.h"
#include "../../Status/SpiritCasterComponent.h"

void ActionLogicRegistry::InitializeUpdateLogic() {
    // =========================================================
    // 更新処理 (OnUpdate) のプリセット
    // =========================================================

    // duration 経過まで待機して完了
    RegisterUpdate("WaitDuration", [](const ActionContext& ctx) -> ActionStatus {
        if (ctx.node->duration > 0.0f && ctx.elapsedTime >= ctx.node->duration) {
            return ActionStatus::Success;
        }
        return ActionStatus::Running;
    });

    // 実行中は常にターゲットの方へゆっくり向き直り続ける（ホーミング旋回）
    RegisterUpdate("TrackTargetAndWait", [](const ActionContext& ctx) -> ActionStatus {
        if (ctx.node->duration > 0.0f && ctx.elapsedTime >= ctx.node->duration) {
            return ActionStatus::Success;
        }
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        if (auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName)) {
            Vector3 toTarget = Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition());
            toTarget.y = 0.0f;
            if (LengthSquared(toTarget) > 0.0001f) {
                ctx.owner->GetTransform().LookAtToDirection(Normalize(toTarget));
            }
        }
        return ActionStatus::Running;
    });

    // MagicData の castTime だけ詠唱（ターゲットの方を向きながら溜め）し、完了時に発射！
    RegisterUpdate("Magic_ChantAndCastSlot", [](const ActionContext& ctx) -> ActionStatus {
        auto* caster = ctx.owner ? ctx.owner->GetComponent<SpiritCasterComponent>() : nullptr;
        if (!caster) return ActionStatus::Failure;

        int slot = static_cast<int>(ctx.node->param1);
        const MagicData* magic = caster->GetSlotMagic(slot);
        if (!magic) return ActionStatus::Failure;

        // ターゲット方向へ旋回
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        DynamicObject* target = (ctx.owner->GetName() != targetName)
            ? DynamicObjectManager::GetInstance()->FindObject(targetName)
            : nullptr;

        if (target) {
            Vector3 toTarget = Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition());
            toTarget.y = 0.0f;
            if (LengthSquared(toTarget) > 0.0001f) {
                ctx.owner->GetTransform().LookAtToDirection(Normalize(toTarget));
            }
        }

        // MagicData 側の castTime を優先して詠唱完了判定
        float requiredCastTime = (magic->castTime > 0.0f) ? magic->castTime : ctx.node->duration;
        if (ctx.elapsedTime >= requiredCastTime) {
            caster->CastSlot(slot, target);
            return ActionStatus::Success;
        }
        return ActionStatus::Running;
        });
}