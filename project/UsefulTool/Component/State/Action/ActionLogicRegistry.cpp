#include "ActionLogicRegistry.h"
#include "ImGuiManager.h"
#include <algorithm>

namespace {
    template <typename MapT>
    std::vector<std::string> ExtractSortedKeys(const MapT& map) {
        std::vector<std::string> keys = { "None" };
        keys.reserve(map.size() + 1);
        for (const auto& [k, _] : map) {
            if (k != "None") keys.push_back(k);
        }
        std::sort(keys.begin() + 1, keys.end());
        return keys;
    }
}

void ActionLogicRegistry::InitializeDegaultLogics() {
    InitializeEvalLogic();
    InitializeEnterLogic();
    InitializeUpdateLogic();
    InitializeExitLogic();
}

ActionLogicRegistry::EvalFunc ActionLogicRegistry::GetEval(const std::string& name) const {
    auto it = evalFuncs_.find(name);
    return (it != evalFuncs_.end()) ? it->second : nullptr;
}

ActionLogicRegistry::EnterFunc ActionLogicRegistry::GetEnter(const std::string& name) const {
    auto it = enterFuncs_.find(name);
    return (it != enterFuncs_.end()) ? it->second : nullptr;
}

ActionLogicRegistry::UpdateFunc ActionLogicRegistry::GetUpdate(const std::string& name) const {
    auto it = updateFuncs_.find(name);
    return (it != updateFuncs_.end()) ? it->second : nullptr;
}

ActionLogicRegistry::ExitFunc ActionLogicRegistry::GetExit(const std::string& name) const {
    auto it = exitFuncs_.find(name);
    return (it != exitFuncs_.end()) ? it->second : nullptr;
}

std::vector<std::string> ActionLogicRegistry::GetEvalNames() const { return ExtractSortedKeys(evalFuncs_); }
std::vector<std::string> ActionLogicRegistry::GetEnterNames() const { return ExtractSortedKeys(enterFuncs_); }
std::vector<std::string> ActionLogicRegistry::GetUpdateNames() const { return ExtractSortedKeys(updateFuncs_); }
std::vector<std::string> ActionLogicRegistry::GetExitNames() const { return ExtractSortedKeys(exitFuncs_); }

bool ActionLogicRegistry::DrawFuncPicker(const char* label, std::string& targetName, const std::vector<std::string>& candidates) const {
#ifdef USE_IMGUI
    bool changed = false;
    std::string preview = targetName.empty() ? "None" : targetName;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        for (const auto& name : candidates) {
            bool isSelected = (preview == name);
            if (ImGui::Selectable(name.c_str(), isSelected)) {
                targetName = (name == "None") ? "" : name;
                changed = true;
            }
            if (isSelected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
#else
    return false;
#endif
}