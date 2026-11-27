#pragma once
#include "../ISingleton.h"
#include "IEditor.h"

class EditorManager : public ISingleton<EditorManager> {
public:
    friend class ISingleton<EditorManager>;
private:
    std::vector<std::unique_ptr<IEditor>> editors_;
    IEditor* activeEditor_ = nullptr;
    int selectedEditorIndex_ = 0;

public:
    void Initialize();

    template <typename EditorType, typename... Args>
    EditorType* CreateEditor(Args&&... args) {
        static_assert(std::is_base_of<IEditor, EditorType>::value, "EditorType must derive from IEditor");

        auto newEditor = std::make_unique<EditorType>(std::forward<Args>(args)...);
        EditorType* editorPtr = newEditor.get();

        editors_.push_back(std::move(newEditor));
        if (!activeEditor_) {
            activeEditor_ = editorPtr;
            selectedEditorIndex_ = static_cast<int>(editors_.size()) - 1;
        }
        return editorPtr;
    }

    void SetActiveEditor(IEditor* editor);

    void UpdateEditors();

private:
    void OnUndoEvent() {
        if (activeEditor_) activeEditor_->Undo();
    }

    void OnRedoEvent() {
        if (activeEditor_) activeEditor_->Redo();
    }
};