// T015 contracts activated through the real T021 emitter/query.
#include "PlayComponentTestFixture.h"
#include "../Private/PlaySessionAdapter.h"
#include "RuntimeDiagnostic.h"
#include "TestFramework.h"
#include <cstring>
#include <cstdio>
#include <thread>
#include <vector>
using namespace JetEngine;
using namespace GameFramework;
using namespace GameFramework::Tests;
using namespace GameFramework::Detail;
namespace JetEngine::GameFramework::Detail {
// Private driver calls production emission; it never synthesizes parts.
struct ComponentDiagnosticTestAccess {
    static void Fail(PlayWorldState& w, PlayComponentRef c, ComponentFailureStage s,
                     const Core::RuntimeResult& r) {
        w.RememberComponent(c, s, r);
    }
    static ComponentKey FirstKey(const PlayWorldState& w) {
        return w.componentFailure_.key;
    }
    static void SetNextSerial(PlayWorldState& w, std::uint64_t n) {
        w.adapter_->nextComponentFailureSerial_ = n;
    }
};
}
namespace {
using A = PlayComponentTestAccess;
using D = ComponentDiagnosticTestAccess;
struct Part {
    std::uint64_t domain = 0, serial = 0, nativeSequence = 0;
    unsigned index = 0, count = 0;
    std::string payload;
};
// Private test wire expectation: hex identity keeps the complete maximum-width
// prefix below 47 bytes: g=<domain>:<serial>;p=<zero-based part>/<count>;.
// This is an observation envelope, never a public persistent content format.
std::vector<Part> ReadParts(const CapturedDiagnostics& sink, bool& loss) {
    std::vector<Part> out;
    loss = sink.dropped != 0;
    for (unsigned i = 0; i < sink.count; ++i) {
        const auto& e = sink.entries[i];
        if (std::strstr(e.stage.data(), "Loss")) {
            loss = true;
            continue;
        }
        if (std::strncmp(e.message.data(), "g=", 2) != 0)
            continue;
        unsigned long long domain = 0, serial = 0;
        unsigned index = 0, count = 0;
        int used = 0;
        if (std::sscanf(e.message.data(), "g=%llx:%llx;p=%u/%u;%n", &domain, &serial, &index,
                        &count, &used) != 4 ||
            used <= 0 || used > 47 || std::strlen(e.stage.data()) > 31 ||
            std::strlen(e.message.data()) > 95) {
            loss = true;
            continue;
        }
        out.push_back({domain, serial, i + 1, index, count, std::string(e.message.data() + used)});
    }
    return out;
}
bool Utf8(std::string_view s) {
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        unsigned n = 0;
        std::uint32_t value = 0, min = 0;
        if (c < 0x80) {
            ++i;
            continue;
        }
        if (c >= 0xc2 && c <= 0xdf) {
            n = 2;
            value = c & 31;
            min = 0x80;
        } else if (c >= 0xe0 && c <= 0xef) {
            n = 3;
            value = c & 15;
            min = 0x800;
        } else if (c >= 0xf0 && c <= 0xf4) {
            n = 4;
            value = c & 7;
            min = 0x10000;
        } else
            return false;
        if (i + n > s.size())
            return false;
        for (unsigned j = 1; j < n; ++j) {
            auto b = static_cast<unsigned char>(s[i + j]);
            if ((b & 0xc0) != 0x80)
                return false;
            value = (value << 6) | (b & 63);
        }
        if (value < min || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return false;
        i += n;
    }
    return true;
}
bool Complete(const std::vector<Part>& parts, bool loss) {
    if (loss || parts.empty() || parts[0].count == 0 || parts[0].count > 16)
        return false;
    std::array<const Part*, 16> seen{};
    for (const auto& p : parts) {
        if (!p.domain || !p.serial || p.domain != parts[0].domain || p.serial != parts[0].serial ||
            p.count != parts[0].count || p.index >= p.count || p.payload.size() > 48 ||
            !Utf8(p.payload))
            return false;
        if (seen[p.index] && (seen[p.index]->payload != p.payload ||
                              seen[p.index]->nativeSequence != p.nativeSequence))
            return false;
        seen[p.index] = &p;
    }
    for (unsigned i = 0; i < parts[0].count; ++i)
        if (!seen[i])
            return false;
    return true;
}
void ComposeDiagnostic(ComponentScenario& s) {
    s.compose = +[](ComponentBuilder& b, ComponentScenario& s) {
        ComponentSpawnDesc d;
        d.key = "diagnostic";
        auto r = b.AddComponent<TestComponent>(d, s);
        s.a = r.component;
        return r.result;
    };
}
}
JET_TEST(
    "Component diagnostics copied query covers every category Ending reaped and wrong thread without sink writes") {
    ComponentScenario s;
    ComposeDiagnostic(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        ComponentDiagnosticStatus out;
        JET_CHECK(s.receiver->GetComponentDiagnostic(s.a, out) &&
                  out.stage == ComponentFailureStage::None &&
                  out.code == Core::RuntimeResultCode::Success &&
                  out.type == &TestComponent::StaticClass());
        for (auto stage : {ComponentFailureStage::Registration, ComponentFailureStage::Admission,
                           ComponentFailureStage::Compose, ComponentFailureStage::Prepare,
                           ComponentFailureStage::Start, ComponentFailureStage::Update,
                           ComponentFailureStage::Stop, ComponentFailureStage::Release,
                           ComponentFailureStage::Access, ComponentFailureStage::Attachment,
                           ComponentFailureStage::Visual}) {
            D::Fail(w, s.a, stage,
                    Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                                 "Component.Control", "injected"));
            JET_CHECK(s.receiver->GetComponentDiagnostic(s.a, out) && out.component == s.a &&
                      out.key.View() == "diagnostic" && out.stage == stage &&
                      out.code == Core::RuntimeResultCode::GameFailure);
        }
        A::Member(w, s.a).phase = ComponentPhase::Ending;
        JET_CHECK(s.receiver->GetComponentDiagnostic(s.a, out));
        const auto count = f.diagnostics.count;
        auto code = Core::RuntimeResultCode::Success;
        std::thread worker([&] { code = s.receiver->GetComponentDiagnostic(s.a, out).Code(); });
        worker.join();
        JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation && f.diagnostics.count == count);
        auto& record = A::Member(w, s.a);
        const auto id = record.id;
        record.id.generation++;
        JET_CHECK(s.receiver->GetComponentDiagnostic(s.a, out).Code() ==
                  Core::RuntimeResultCode::NotFound);
        const auto liveKey = record.key;
        record.key = {};
        JET_CHECK(D::FirstKey(w).View() == "diagnostic");
        record.key = liveKey;
        record.id = id;
    }
    auto closed = f.Close();
    JET_CHECK(!closed && closed.Code() == Core::RuntimeResultCode::GameFailure && s.destroyed == 1);
}
JET_TEST(
    "Component diagnostics UTF8 chunks are complete bounded correlated and every loss invalidates observation") {
    ComponentScenario s;
    ComposeDiagnostic(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    auto& w = A::State(*s.receiver);
    {
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        f.diagnostics.count = 0;
        std::string detail;
        for (unsigned i = 0; i < 40; ++i)
            detail += "a\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80";
        D::Fail(w, s.a, ComponentFailureStage::Update,
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Utf8.Control",
                                             detail));
        bool loss = false;
        auto parts = ReadParts(f.diagnostics, loss);
        JET_CHECK(Complete(parts, loss));
        std::string complete;
        for (const auto& p : parts)
            complete += p.payload;
        JET_CHECK(complete.size() >= detail.size() &&
                  complete.substr(complete.size() - detail.size()) == detail);
        for (unsigned i = 0; i < f.diagnostics.count; ++i) {
            JET_CHECK(std::strlen(f.diagnostics.entries[i].stage.data()) <= 31 &&
                      std::strlen(f.diagnostics.entries[i].message.data()) <= 95);
        }
        auto missing = parts;
        missing.pop_back();
        JET_CHECK(!Complete(missing, false) && !Complete(parts, true));
        auto conflict = parts;
        conflict.push_back(parts.front());
        conflict.back().payload += "x";
        JET_CHECK(!Complete(conflict, false));
        auto repeat = parts;
        repeat.push_back(parts.front());
        JET_CHECK(Complete(repeat, false));
        repeat.back().nativeSequence++;
        JET_CHECK(!Complete(repeat, false));
        auto foreign = parts;
        foreign.back().domain++;
        JET_CHECK(!Complete(foreign, false));
        foreign = parts;
        foreign.back().serial++;
        JET_CHECK(!Complete(foreign, false));
        f.diagnostics.count = 0;
        D::Fail(w, s.a, ComponentFailureStage::Access,
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::InvalidArgument,
                                             "Utf8.Invalid", std::string("\xc0\xaf", 2)));
        bool invalidLost = false;
        auto invalid = ReadParts(f.diagnostics, invalidLost);
        JET_CHECK(!Complete(invalid, invalidLost));
        f.diagnostics.count = 0;
        D::Fail(w, s.a, ComponentFailureStage::Update,
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                             "Detail.Capacity", std::string(1024, 'x')));
        bool capacityLost = false;
        auto oversized = ReadParts(f.diagnostics, capacityLost);
        JET_CHECK(capacityLost && !Complete(oversized, capacityLost));
    }
    JET_CHECK(f.Close());
}
JET_TEST(
    "Component diagnostic group serial survives World travel and cannot wrap across registry domains") {
    ComponentScenario s;
    ComposeDiagnostic(s);
    GameFrameworkFixture f;
    JET_CHECK(OpenComponents(f, s));
    ComponentDiagnosticStatus first, next;
    auto inject = [&](ComponentDiagnosticStatus& out) {
        auto& w = A::State(*s.receiver);
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        D::Fail(w, s.a, ComponentFailureStage::Update,
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure, "Serial.Control",
                                             "injected"));
        JET_CHECK(s.receiver->GetComponentDiagnostic(s.a, out));
    };
    inject(first);
    JET_CHECK(f.Host().RequestOpenWorld({"ComponentDiagnosticTravel"}));
    JET_CHECK(f.Host().Tick(0));
    inject(next);
    JET_CHECK(first.registryDomain == next.registryDomain &&
              next.failureSerial > first.failureSerial);
    {
        auto& w = A::State(*s.receiver);
        Invocation call(A::Arena(w), A::Key(w), Stage::GameFrame);
        D::SetNextSerial(w, UINT64_MAX);
        D::Fail(w, s.a, ComponentFailureStage::Update,
                Core::RuntimeResult::Failure(Core::RuntimeResultCode::GameFailure,
                                             "Serial.Exhausted", "still observable"));
        ComponentDiagnosticStatus out;
        JET_CHECK(s.receiver->GetComponentDiagnostic(s.a, out) &&
                  out.code == Core::RuntimeResultCode::GameFailure && !out.detailRetained);
        bool loss = false;
        auto parts = ReadParts(f.diagnostics, loss);
        JET_CHECK(!Complete(parts, loss));
    }
    JET_CHECK(f.Close());
    JET_CHECK(f.Reset());
    inject(next);
    JET_CHECK(next.registryDomain != first.registryDomain);
    JET_CHECK(f.Close());
}
