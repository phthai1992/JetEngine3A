#pragma once
#include "Host/PlayApplication.h"
namespace JetEngine::ContentValidation {
struct ValidationEntryWitness {EngineRuntime::InitialLevelSet entries{};GameFramework::PlayObjectRef primary{},addition{};GameFramework::PlayLevel primaryView{};unsigned registrations=0,objects=0;std::int64_t code=0;};
// Independent project-private proof composition; borrowed catalog and witness
// outlive the application source, native session and supported copied views.
Core::RuntimeResult CreateContentValidationLevelEntryPrototype(const EngineRuntime::SourceBootOptions&,ValidationEntryWitness&,Core::Owned<EngineRuntime::IGameInstanceSource>&);
}
