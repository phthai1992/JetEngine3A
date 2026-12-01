#include "PlayWorldState.h"
#include "PlaySessionAdapter.h"
#include "PlayDispatcher.h"
#include <cstdio>
#include <algorithm>
#include <cstring>

namespace JetEngine::GameFramework::Detail {
namespace {
// Build the whole envelope before emitting. Invalid UTF-8/capacity loss cannot
// masquerade as a complete group. No Core text/ring capacity is changed.
struct Parts {
    std::array<std::array<char, 49>, 16> text{};
    unsigned count = 0;
    bool Add(std::string_view value) {
        if (value.empty()) {
            if (count == 16)
                return false;
            ++count;
            return true;
        }
        while (!value.empty()) {
            if (count == 16)
                return false;
            std::size_t bytes = 0;
            while (bytes < value.size()) {
                const auto c = static_cast<unsigned char>(value[bytes]);
                unsigned n = 1;
                std::uint32_t cp = c, min = 0;
                if (c == 0)
                    return false;
                if (c >= 0xc2 && c <= 0xdf) {
                    n = 2;
                    cp = c & 31;
                    min = 0x80;
                } else if (c >= 0xe0 && c <= 0xef) {
                    n = 3;
                    cp = c & 15;
                    min = 0x800;
                } else if (c >= 0xf0 && c <= 0xf4) {
                    n = 4;
                    cp = c & 7;
                    min = 0x10000;
                } else if (c >= 0x80)
                    return false;
                if (bytes + n > value.size())
                    return false;
                for (unsigned j = 1; j < n; ++j) {
                    auto b = static_cast<unsigned char>(value[bytes + j]);
                    if ((b & 0xc0) != 0x80)
                        return false;
                    cp = (cp << 6) | (b & 63);
                }
                if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
                    return false;
                if (bytes + n > 48)
                    break;
                bytes += n;
            }
            if (!bytes)
                return false;
            std::copy_n(value.data(), bytes, text[count++].data());
            value.remove_prefix(bytes);
        }
        return true;
    }
};
bool Emit(EngineRuntime::IGameDiagnosticSink* sink, std::uint64_t domain, std::uint64_t serial,
          PlayComponentRef ref, const ComponentRecord& c, ComponentFailureStage stage,
          const Core::RuntimeResult& result) {
    if (!sink)
        return false;
    auto loss = [&] {
        sink->RecordCritical("Component.Loss",
                             "Component detail unavailable; observation incomplete.");
        return false;
    };
    if (!serial)
        return loss();
    Parts parts;
    std::array<char, 193> field{};
    const std::string_view type = c.type && c.type->name ? c.type->name : "";
    // Concatenated indexed payloads begin with a versioned header. Byte lengths
    // identify key/type/stage/message boundaries even when values contain ';'.
    std::snprintf(field.data(), field.size(), "v=1;s=%u;c=%u;r=%u;k=%zu;t=%zu;l=%zu;m=%zu;",
                  unsigned(stage), unsigned(result.Code()), unsigned(c.reason), c.key.View().size(),
                  type.size(), result.Stage().size(), result.Message().size());
    if (!parts.Add(field.data()))
        return loss();
    std::snprintf(field.data(), field.size(), "owner=%llx:%x:%x;component=%llx:%x:%x;",
                  static_cast<unsigned long long>(ref.Owner().Object().domain),
                  ref.Owner().Object().index, ref.Owner().Object().generation,
                  static_cast<unsigned long long>(c.id.domain), c.id.index, c.id.generation);
    if (!parts.Add(field.data()) || !parts.Add(c.key.View()) || !parts.Add(type) ||
        !parts.Add(result.Stage()) || !parts.Add(result.Message()))
        return loss();
    for (unsigned i = 0; i < parts.count; ++i) {
        std::array<char, 96> message{};
        std::snprintf(message.data(), message.size(), "g=%llx:%llx;p=%u/%u;%s",
                      static_cast<unsigned long long>(domain),
                      static_cast<unsigned long long>(serial), i, parts.count,
                      parts.text[i].data());
        sink->RecordCritical("Component.Part", message.data());
    }
    return true;
}
}
void PlayWorldState::RememberComponent(PlayComponentRef ref, ComponentFailureStage stage,
                                       const Core::RuntimeResult& result) {
    if (result || !arena_.OnOwnerThread())
        return;
    auto* c = LocateComponent(ref);
    if (!c)
        return;
    c->failureCode = result.Code();
    c->failureStage = stage;
    for (auto* witness : {&componentFailure_, &componentCleanupFailure_})
        if (witness->component == ref)
            witness->current = false;
    std::uint64_t serial = 0;
    if (adapter_ && adapter_->nextComponentFailureSerial_ &&
        adapter_->nextComponentFailureSerial_ < UINT64_MAX)
        serial = adapter_->nextComponentFailureSerial_++;
    const bool emitted = Emit(diagnostics_, key_.domain, serial, ref, *c, stage, result);
    const auto hook = stage == ComponentFailureStage::Stop      ? Hook::Stop
                      : stage == ComponentFailureStage::Release ? Hook::Release
                      : stage == ComponentFailureStage::Start   ? Hook::Start
                      : stage == ComponentFailureStage::Update  ? Hook::Update
                                                                : Hook::Prepare;
    auto save = [&](FailureSummary& summary, ComponentFailureWitness& witness) {
        if (!summary.present) {
            PlayDispatcher::SaveSummary(summary, result, hook, *this, &records_[c->owner]);
            summary.object = c->id;
            summary.type = c->type;
            summary.reason = c->reason;
            witness = {ref, serial, stage, true, emitted, c->key};
        } else if (summary.additional != UINT64_MAX)
            ++summary.additional;
    };
    save(failure_, componentFailure_);
    if (stage == ComponentFailureStage::Stop || stage == ComponentFailureStage::Release)
        save(cleanupFailure_, componentCleanupFailure_);
}
Core::RuntimeResult PlayWorldState::ComponentDiagnostic(PlayObjectRef owner, PlayComponentRef ref,
                                                        ComponentDiagnosticStatus& out) const {
    if (!arena_.OnOwnerThread())
        return PlayAccessArena::Result(Core::RuntimeResultCode::ThreadViolation);
    if (ref.Owner() != owner)
        return PlayAccessArena::Result(Core::RuntimeResultCode::InvalidArgument);
    auto* c = LocateComponent(ref);
    if (!c)
        return PlayAccessArena::Result(Core::RuntimeResultCode::NotFound);
    ComponentDiagnosticStatus next;
    next.component = ref;
    next.key = c->key;
    next.type = c->type;
    next.stage = c->failureStage;
    next.code = c->failureCode;
    next.reason = c->reason;
    next.registryDomain = key_.domain;
    const ComponentFailureWitness* witnesses[] = {&componentFailure_, &componentCleanupFailure_};
    const FailureSummary* summaries[] = {&failure_, &cleanupFailure_};
    for (unsigned i = 0; i < 2; ++i)
        if (witnesses[i]->current && witnesses[i]->component == ref) {
            next.failureSerial = witnesses[i]->serial;
            next.detailRetained = witnesses[i]->emitted && !summaries[i]->truncated;
        }
    out = next;
    return Core::RuntimeResult::Success();
}
}
