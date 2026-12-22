#include "ActionLogicRegistry.h"
#include "DynamicObjectManager.h"
#include "DataBindingHub.h"
#include "../../Physics/RigidBody.h"
#include "../../Status/SpiritCasterComponent.h"

void ActionLogicRegistry::InitializeEnterLogic() {
    // =========================================================
    // 開始処理 (OnEnter) のプリセット
    // =========================================================

    // ターゲットの方向を向く
    RegisterEnter("FaceTarget", [](const ActionContext& ctx) {
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        if (auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName)) {
            Vector3 dir = Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition());
            dir.y = 0.0f;
            if (LengthSquared(dir) > 0.0001f) {
                ctx.owner->GetTransform().LookAtToDirection(Normalize(dir));
            }
        }
    });

    // 前方に踏み込む（param1 = 初速）
    RegisterEnter("StepForward", [](const ActionContext& ctx) {
        if (auto* rb = ctx.owner->GetComponent<RigidBody>()) {
            const Matrix4x4& mat = ctx.owner->GetTransform().GetMatWorld();
            Vector3 forward = Normalize(Vector3{ mat.m[2][0], 0.0f, mat.m[2][2] });
            float power = (ctx.node->param1 != 0.0f) ? ctx.node->param1 : 8.0f;
            rb->AddExternalVelocity(forward * power);
        }
    });

    // ターゲットの方を向きつつ、後方へバックステップ（param1 = 後退スピード）
    RegisterEnter("BackStepFromTarget", [](const ActionContext& ctx) {
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName);
        auto* rb = ctx.owner->GetComponent<RigidBody>();
        if (!target || !rb) return;

        Vector3 toTarget = Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition());
        toTarget.y = 0.0f;
        if (LengthSquared(toTarget) > 0.0001f) {
            Vector3 dir = Normalize(toTarget);
            ctx.owner->GetTransform().LookAtToDirection(dir);
            float backPower = (ctx.node->param1 != 0.0f) ? ctx.node->param1 : 12.0f;
            rb->AddExternalVelocity(dir * (-backPower)); // 相手と逆方向に跳ぶ
        }
        });

    // ターゲットの方を向きつつ、鋭く踏み込む（param1 = 踏み込みスピード）
    RegisterEnter("AimAndStepForward", [](const ActionContext& ctx) {
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        auto* target = DynamicObjectManager::GetInstance()->FindObject(targetName);
        auto* rb = ctx.owner->GetComponent<RigidBody>();
        if (!target || !rb) return;

        Vector3 toTarget = Subtract(target->GetWorldPosition(), ctx.owner->GetWorldPosition());
        toTarget.y = 0.0f;
        if (LengthSquared(toTarget) > 0.0001f) {
            Vector3 dir = Normalize(toTarget);
            ctx.owner->GetTransform().LookAtToDirection(dir);
            float power = (ctx.node->param1 != 0.0f) ? ctx.node->param1 : 10.0f;
            rb->AddExternalVelocity(dir * power);
        }
        });

    // 即座にスロット(param1: 0~3)の魔法を発動（無詠唱スキル用）
    RegisterEnter("Magic_CastSlotInstant", [](const ActionContext& ctx) {
        auto* caster = ctx.owner ? ctx.owner->GetComponent<SpiritCasterComponent>() : nullptr;
        if (!caster) return;

        int slot = static_cast<int>(ctx.node->param1);
        std::string targetName = ctx.node->paramStr.empty() ? "Player" : ctx.node->paramStr;
        DynamicObject* target = (ctx.owner->GetName() != targetName)
            ? DynamicObjectManager::GetInstance()->FindObject(targetName)
            : nullptr;

        caster->CastSlot(slot, target);
    });

    // 指定したID(param1)の精霊を憑依させる（Enemyのフェーズ変化などにも使用可能）
    RegisterEnter("Spirit_EquipById", [](const ActionContext& ctx) {
        if (auto* caster = ctx.owner->GetComponent<SpiritCasterComponent>()) {
            caster->EquipSpiritById(static_cast<int>(ctx.node->param1));
        }
    });
}