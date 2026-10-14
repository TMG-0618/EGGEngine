#include "EGGEngine/Component/Component.h"

namespace EGGEngine {

    void GameObject::SetActiveRecursive(bool active) {
        if (!data_) return;
        std::vector<uint32_t> ids{ id_ };
        for (size_t i = 0; i < ids.size() && i < 4096; ++i) {
            for (auto& o : data_->objects) {
                if (o.id == ids[i]) o.active = active;
                else if (o.parentId == ids[i]) ids.push_back(o.id);
            }
        }
    }

    GameObject GameObject::FindWithTag(const std::string& tag) const {
        if (data_ && !tag.empty()) {
            for (const auto& o : data_->objects) if (o.tag == tag) return GameObject(data_, o.id);
        }
        return GameObject(data_, 0);
    }

    GameObject GameObject::FindWithName(const std::string& name) const {
        if (data_ && !name.empty()) {
            for (const auto& o : data_->objects) if (o.name == name) return GameObject(data_, o.id);
        }
        return GameObject(data_, 0);
    }

    GameObject GameObject::FindInChildren(const std::string& name) const {
        if (data_ && !name.empty()) {
            std::vector<uint32_t> parents{ id_ };
            for (size_t i = 0; i < parents.size() && i < 4096; ++i) {
                for (const auto& o : data_->objects) {
                    if (o.parentId != parents[i]) continue;
                    if (o.name == name) return GameObject(data_, o.id);
                    parents.push_back(o.id);
                }
            }
        }
        return GameObject(data_, 0);
    }

    Matrix4x4 GameObject::GetWorldMatrix() const {
        auto* d = Data();
        return d ? ComputeWorldMatrix(*data_, *d) : Matrix4x4::MakeIdentity();
    }

    void GameObject::SetWorldPosition(const Vector3& worldPos) {
        auto* d = Data();
        if (!d) return;
        if (const SceneObjectData* parent = data_->Find(d->parentId)) {
            const Matrix4x4 inv = Matrix4x4::Inverse(ComputeWorldMatrix(*data_, *parent));
            d->translate = Matrix4x4::Transform(worldPos, inv);
        } else {
            d->translate = worldPos;
        }
    }

    bool ComponentRegistry::RegisterFactory(const std::string& type, std::function<std::unique_ptr<Component>()> factory, bool isAction) {
        if (factories_.count(type) || !factory) return false;
        factories_[type] = std::move(factory);
        isAction_[type] = isAction;
        order_.push_back(type);
        return true;
    }

    void ComponentRegistry::Unregister(const std::string& type) {
        factories_.erase(type);
        isAction_.erase(type);
        order_.erase(std::remove(order_.begin(), order_.end(), type), order_.end());
    }

    std::unique_ptr<Component> ComponentRegistry::Create(const std::string& type) const {
        auto it = factories_.find(type);
        if (it == factories_.end()) return nullptr;
        return it->second();
    }

    bool ComponentRegistry::IsAction(const std::string& type) const {
        auto it = isAction_.find(type);
        return it != isAction_.end() && it->second;
    }

    std::vector<std::string> GameObject::GetActionLabels() const {
        std::vector<std::string> labels;
        const SceneObjectData* d = Data();
        if (!d) return labels;
        std::map<std::string, int> count;
        for (const auto& c : d->components) {
            if (!ComponentRegistry::Get().IsAction(c.type)) continue;
            const int n = ++count[c.type];
            labels.push_back(n == 1 ? c.type : c.type + "#" + std::to_string(n));
        }
        return labels;
    }

} // namespace EGGEngine
