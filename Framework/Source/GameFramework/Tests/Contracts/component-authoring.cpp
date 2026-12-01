#if __has_include("EngineRuntime.h") || __has_include("World.h")
#error Component authoring acquired native authority.
#endif
#include "PlayObject.h"
#include "PlayTypeRegistry.h"
#include "SceneComponent.h"
#include "StaticMeshComponent.h"
#include "CameraComponent.h"
using namespace JetEngine::GameFramework;
class UserBehavior final : public PlayComponent {
    JET_OBJECT_BODY(UserBehavior, PlayComponent)
};
class UserOwner final : public PlayObject {
    JET_OBJECT_BODY(UserOwner, PlayObject)
    JetEngine::Core::RuntimeResult OnCompose(ComponentBuilder& b) override {
        ComponentSpawnDesc d;
        d.key = "user";
        return b.AddComponent<UserBehavior>(d).result;
    }
    JetEngine::Core::RuntimeResult OnStart() override {
        auto c = FindComponentByKey<UserBehavior>("user");
        return c.borrow.Use(
            [](UserBehavior&) { return JetEngine::Core::RuntimeResult::Success(); });
    }
};
void Author(PlayTypeRegistry& t, PlayObject& owner) {
    t.RegisterComponent<UserBehavior>();
    ComponentSpawnDesc d;
    d.key = "second";
    auto made = owner.AddComponent<UserBehavior>(d);
    owner.RequestRemoveComponent(made.component);
    ComponentDiagnosticStatus status;
    owner.GetComponentDiagnostic(owner.GetRootComponent(), status);
}
void Access(UserBehavior& component) {
    auto reference = component.Reference();
    auto owner = component.GetOwnerRef();
    auto key = component.GetKey();
    auto found = component.FindOwner<UserOwner>();
    if (found.borrow)
        found.borrow.Use([](UserOwner&) { return JetEngine::Core::RuntimeResult::Success(); });
    auto world = component.GetWorld();
    auto level = component.GetLevel();
    auto manager = component.GetLevelManager();
    auto input = component.Input();
    component.SetUpdateEnabled(false);
    component.RequestRemove();
    (void)reference;
    (void)owner;
    (void)key;
    (void)world;
    (void)level;
    (void)manager;
    (void)input;
}
void Spatial(SceneComponent& component, PlayObject& owner) {
    auto local = JetEngine::Math::Transform::Identity();
    auto world = JetEngine::Math::Mat4::Identity();
    PlayComponentRef parent;
    component.GetLocalTransform(local);
    component.SetLocalTransform(local);
    component.GetWorldMatrix(world);
    component.GetParent(parent);
    auto attached = component.AttachTo(owner.GetRootComponent(), SceneAttachmentRule::KeepWorld);
    ComponentOperationStatus status;
    component.OperationStatus(attached.operation, status);
    owner.QueryComponentOperation(attached.operation, status);
}
void Presentation(StaticMeshComponent& mesh, CameraComponent& camera, PlayWorld world) {
    PlayVisual visual;
    PlayVisualStatus status;
    mesh.GetVisual(visual);
    mesh.SetVisual(visual);
    mesh.SetMesh(visual.mesh);
    mesh.SetMaterial(visual.material);
    mesh.ClearVisual();
    mesh.SetVisible(false);
    mesh.GetVisualStatus(status);
    CameraSettings lens;
    camera.GetPerspective(lens);
    camera.SetPerspective(lens);
    world.SetCamera(camera.Reference());
    world.ClearCamera();
}
