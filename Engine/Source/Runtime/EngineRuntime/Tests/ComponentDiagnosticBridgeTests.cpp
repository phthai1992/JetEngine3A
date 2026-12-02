// Real T021 default-compatible sink bridge controls.
#include "HeadlessHost.h"
#include "IGameInstance.h"
#include "RuntimeDiagnostic.h"
#include "TestFramework.h"
#include <cstring>
using namespace JetEngine;
namespace {
class OldSink final : public EngineRuntime::IGameDiagnosticSink {
public:
    unsigned calls = 0;
    void Record(const char* stage, const char* message) noexcept override {
        if (stage && message)
            ++calls;
    }
};
class CriticalGame final : public EngineRuntime::IGameInstance {
public:
    Core::RuntimeResult OnInit(const EngineRuntime::GameInstanceContext& c) override {
        sink = c.diagnostics;
        return Core::RuntimeResult::Success();
    }
    World::WorldDesc StartupWorld() const override {
        return {"CriticalBridge"};
    }
    Core::RuntimeResult OnWorldOpening(World::World&, const World::WorldDesc&, JetEngine::Asset::AssetAccess) override {
        return Core::RuntimeResult::Success();
    }
    Core::RuntimeResult OnTick(const EngineRuntime::GameUpdateContext&) override {
        for (unsigned i = 0; i < 64; ++i)
            sink->RecordCritical("Component.Part", "bounded correlated witness");
        return Core::RuntimeResult::Success();
    }

private:
    EngineRuntime::IGameDiagnosticSink* sink = nullptr;
};
EngineRuntime::GameInstancePtr MakeCritical() {
    return std::make_unique<CriticalGame>();
}
}
JET_TEST("Component critical sink default forwards to existing Record implementations") {
    OldSink sink;
    EngineRuntime::IGameDiagnosticSink& base = sink;
    base.RecordCritical("Component.Control", "witness");
    JET_CHECK(sink.calls == 1);
}
JET_TEST(
    "Component critical bridge retains every required part under Release sampling with unchanged Core capacities") {
    Tests::HeadlessHost host(&MakeCritical, 1401);
    JET_CHECK(host.Initialize({}));
    JET_CHECK(host.Tick(0));
    unsigned count = 0;
    for (const auto& e : host.Runtime().Diagnostics().Events())
        if (e.stage == "Component.Part") {
            ++count;
            JET_CHECK(e.critical && e.gameAuthored && e.message.size() <= 95 &&
                      e.stage.size() <= 31);
        }
    JET_CHECK(count == 64 && !host.Runtime().Diagnostics().Retention().Inconclusive());
    JET_CHECK(host.Shutdown());
    static_assert(sizeof(Core::DiagnosticText<32>) == 32 && sizeof(Core::DiagnosticText<96>) == 96,
                  "Do not widen Core text for component errors.");
}
