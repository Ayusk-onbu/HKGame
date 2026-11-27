#include "EditorManager.h"
#include "MyGui.h"

void EditorManager::Initialize() {

}

void EditorManager::SetActiveEditor(IEditor* editor) {
    activeEditor_ = editor;
    for (size_t i = 0; i < editors_.size(); ++i) {
        if (editors_[i].get() == editor) {
            selectedEditorIndex_ = static_cast<int>(i);
            break;
        }
    }
}

void EditorManager::UpdateEditors() {
    if (activeEditor_) {
        activeEditor_->Update();
    }

    // キーボードショートカット（Releaseビルドでも有効）
    if (InputManager::GetKey().PressKey(DIK_LCONTROL)) {
        if (InputManager::GetKey().PressedKey(DIK_Z)) {
            OnUndoEvent();
        }
        if (InputManager::GetKey().PressedKey(DIK_Y)) {
            OnRedoEvent();
        }
    }

    auto* gui = MyGui::GetInstance();
    if (gui->BeginWindow("Character & Hair Studio", { 24.0f, 24.0f }, 360.0f)) {
        // エディタが複数ある場合のみ切り替えコンボを表示
        if (editors_.size() > 1) {
            std::vector<std::string> editorNames;
            editorNames.reserve(editors_.size());
            for (const auto& ed : editors_) {
                editorNames.push_back(ed->GetName());
            }
            if (gui->Combo("Active Tool", &selectedEditorIndex_, editorNames)) {
                if (selectedEditorIndex_ >= 0 && selectedEditorIndex_ < static_cast<int>(editors_.size())) {
                    activeEditor_ = editors_[selectedEditorIndex_].get();
                }
            }
        }

        if (gui->Button("Undo (Ctrl+Z)", { 155.0f, 26.0f })) {
            OnUndoEvent();
        }
        gui->SameLine();
        if (gui->Button("Redo (Ctrl+Y)", { 155.0f, 26.0f })) {
            OnRedoEvent();
        }

        gui->Separator();

        if (activeEditor_) {
            activeEditor_->DrawUI();
        }
    }
    gui->EndWindow();
}