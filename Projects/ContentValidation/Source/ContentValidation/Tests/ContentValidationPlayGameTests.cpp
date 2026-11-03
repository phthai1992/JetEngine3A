#include "ContentValidationPlayApplication.h"
#include "TestFramework.h"
#include "EngineRuntime.h"
#include "NullGraphicsDevice.h"
#include "CookedFixtureSource.h"
#include <string>
#include <vector>

namespace {
using namespace JetEngine;
struct ContentManagedWitness final : EngineRuntime::IGameDiagnosticSink {
    std::vector<std::string> entries;
    void Record(const char* stage,const char* message)noexcept override{try{if(stage&&message)entries.emplace_back(std::string(stage)+";"+message);}catch(...){}}
    bool Contains(const char* text)const{for(const auto& entry:entries)if(entry.find(text)!=std::string::npos)return true;return false;}
};
JET_TEST("ContentValidation independently adopts managed input time manager and 132 visual population"){
    Core::Owned<EngineRuntime::IGameInstanceSource> source;JET_CHECK(ContentValidation::CreateContentValidationPlayApplication(source));JET_CHECK(source!=nullptr);
    Tests::CookedFixtureSource bytes;Tests::FixtureProjectRecords content("ContentValidation");Tests::NullGraphicsDevice graphics;ContentManagedWitness witness;
    EngineRuntime::EngineRuntime runtime(graphics,*source,2101,EngineRuntime::RuntimeFailureInjection{},&bytes,&content.descriptor,{},&witness);JET_CHECK(runtime.Initialize({}));
    GraphicsRHI::RenderSurfaceDesc surface;surface.width=800;surface.height=600;surface.generation=1;
    JET_CHECK(runtime.LoadRenderSurface(Application::ReloadReason::InitialLoad,surface));JET_CHECK(runtime.RenderFrame());JET_CHECK(runtime.LastExtractedItemCount()==132);
    JET_CHECK(runtime.RequestOpenWorld({"ImmediateManagedReplacement"}));JET_CHECK(runtime.Tick(0,{}));
    JET_CHECK(witness.Contains("result=ScopeExpired"));
    Application::InputSnapshot input;input.sampleSequence=1;input.focused=true;
    JET_CHECK(runtime.Tick(0.2,input));input.sampleSequence=2;input.down=Application::ToInputButtonMask(Application::InputButton::W);
    JET_CHECK(runtime.Tick(0.2,input));input.sampleSequence=3;JET_CHECK(runtime.Tick(0.2,input));input.sampleSequence=4;JET_CHECK(runtime.Tick(0.2,input));
    JET_CHECK(witness.Contains("Play.Motion;project=ContentValidation;role=input")&&witness.Contains("role=time"));
    JET_CHECK(witness.Contains("Play.Manager;project=ContentValidation")&&witness.Contains("result=Removed")&&witness.Contains("result=Expired"));
    JET_CHECK(witness.Contains("input=2")&&witness.Contains("moved=1"));JET_CHECK(runtime.FinalizeShutdown());
}
}
