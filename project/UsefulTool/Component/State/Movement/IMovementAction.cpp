#include "IMovementAction.h"
#include "DynamicObject.h"
#include "../../Skinning/SkinningComponent.h"

void IMovementAction::OnEnter(DynamicObject* owner) {
    if (animName_.empty())return;
    if (auto* ctrl = owner->GetComponent<SkinningComponent>()) {
        ctrl->PlayAnimation(animName_, isLoop_);
    }
}