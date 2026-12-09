#include "Scenes/Benchmark/LegacyOopObjectsBenchmarkCase.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"

LegacyOopObjectsBenchmarkCase::LegacyOopObjectsBenchmarkCase(uint32_t objectCount) : objectCount_(objectCount) {}

std::string LegacyOopObjectsBenchmarkCase::GetName() const {
    return "Legacy_OOP_" + std::to_string(objectCount_);
}

void LegacyOopObjectsBenchmarkCase::Setup(Irufemi::IrufemiEngine* /*engine*/, Irufemi::BaseScene* scene) {
    Teardown();

    const auto variations = BenchmarkDebrisLayout::LoadVariations();
    const auto layout = BenchmarkDebrisLayout::Generate(objectCount_, variations);

    objects_.reserve(objectCount_);
    rotations_.reserve(objectCount_);
    rotSpeeds_.reserve(objectCount_);

    for (uint32_t i = 0; i < objectCount_; ++i) {
        const auto& desc = layout[i];
        const auto& var = variations[desc.variationIndex % variations.size()];

        auto obj = std::make_shared<Irufemi::GameObject>("BenchOOP_" + std::to_string(i));
        obj->SetScene(scene);

        if (auto* tr = obj->GetTransform()) {
            tr->SetPosition(desc.position);
            tr->SetRotation(desc.rotation);
            tr->SetScale(desc.scale);
        }

        auto meshComp = obj->AddComponent<Irufemi::MeshRendererComponent>();
        meshComp->LoadModel(var.modelPath);
        obj->Initialize();

        objects_.push_back(std::move(obj));
        rotations_.push_back(desc.rotation);
        rotSpeeds_.push_back(desc.rotSpeed);
    }
}

void LegacyOopObjectsBenchmarkCase::Update(float deltaTime) {
    const size_t count = objects_.size();
    for (size_t i = 0; i < count; ++i) {
        rotations_[i].x += rotSpeeds_[i].x * deltaTime;
        rotations_[i].y += rotSpeeds_[i].y * deltaTime;
        rotations_[i].z += rotSpeeds_[i].z * deltaTime;

        if (auto* tr = objects_[i]->GetTransform()) {
            tr->SetRotation(rotations_[i]);
        }
        objects_[i]->Update();
    }
}

void LegacyOopObjectsBenchmarkCase::Draw() {
    for (const auto& obj : objects_) {
        obj->Draw();
    }
}

void LegacyOopObjectsBenchmarkCase::Teardown() {
    for (auto& obj : objects_) {
        if (obj && !obj->IsDestroyed()) {
            obj->Destroy();
        }
    }
    objects_.clear();
    rotations_.clear();
    rotSpeeds_.clear();
}
