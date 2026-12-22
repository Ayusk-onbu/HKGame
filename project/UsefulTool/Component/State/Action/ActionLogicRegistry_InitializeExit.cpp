#include "ActionLogicRegistry.h"
#include "DynamicObjectManager.h"
#include "DataBindingHub.h"
#include "../../Physics/RigidBody.h"
#include "../../Status/SpiritCasterComponent.h"

void ActionLogicRegistry::InitializeExitLogic() {
    // =========================================================
    // 終了処理 (OnExit) のプリセット
    // =========================================================

    // 移動速度をリセット
    RegisterExit("StopVelocity", [](const ActionContext& ctx) {
        if (auto* rb = ctx.owner->GetComponent<RigidBody>()) {
            rb->SetVelocity({ 0.0f, rb->GetVelocity().y, 0.0f });
        }
    });
}