#include "Component.h"
#include "DynamicObject.h"

void Component::RegisterBoundDataImpl(const std::string& suffix, DataBindingHub::ValueGetter getter) {
	if (!master_) return;
	std::string fullKey = master_->GetName() + "." + suffix;
	DataBindingHub::GetInstance()->BindGetter(fullKey, std::move(getter));
	registeredBindKeys_.push_back(fullKey);
}

void Component::UnbindAllData() {
	auto* hub = DataBindingHub::GetInstance();
	for (const auto& key : registeredBindKeys_) {
		hub->Unbind(key);
	}
	registeredBindKeys_.clear();
}