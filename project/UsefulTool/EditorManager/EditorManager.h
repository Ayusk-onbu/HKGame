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

    // 名前から IEditor* を取得する（見つからなければ nullptr）
    IEditor* GetEditor(const std::string& name) const {
        for (const auto& ed : editors_) {
            if (ed->GetName() == name) {
                return ed.get();
            }
        }
        return nullptr;
    }

    // 名前から具体的な型（HairEditor* など）にキャストして取得する
    template <typename EditorType>
    EditorType* GetEditor(const std::string& name) const {
        static_assert(std::is_base_of<IEditor, EditorType>::value, "EditorType must derive from IEditor");
        return dynamic_cast<EditorType*>(GetEditor(name));
    }

    // 名前指定でそのままアクティブにする関数
    void SetActiveEditor(const std::string& name) {
        if (IEditor* ed = GetEditor(name)) {
            SetActiveEditor(ed);
        }
    }
private:
    void OnUndoEvent() {
        if (activeEditor_) activeEditor_->Undo();
    }

    void OnRedoEvent() {
        if (activeEditor_) activeEditor_->Redo();
    }
};