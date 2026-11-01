#include "ProjectContent.h"
#include "CookedFixtureSource.h"
#include "TestFramework.h"
namespace {
using namespace JetEngine;
JET_TEST("Typed project loading preserves distinct fixture geometry and frees its CPU reservations") {
    Tests::CookedFixtureSource source;Asset::ProjectContentLoader loader(source,1,{});
    Tests::FixtureProjectRecords sandbox("Sandbox"),other("ContentValidation");
    {Asset::LoadedProjectContent content;JET_CHECK(loader.LoadProject(sandbox.descriptor,content));JET_CHECK(content.payloads[0].View().chunks[0].count==3);JET_CHECK(loader.Stats().currentBytes>0);}
    JET_CHECK(loader.Stats().currentBytes==0);
    {Asset::LoadedProjectContent content;JET_CHECK(loader.LoadProject(other.descriptor,content));JET_CHECK(content.payloads[0].View().chunks[0].count==4);}
    JET_CHECK(loader.Stats().currentBytes==0);
}
JET_TEST("Typed project loading rolls back partial failure and preserves published content") {
    Tests::CookedFixtureSource source;Asset::ProjectContentLoader loader(source,1,{});Tests::FixtureProjectRecords project("Sandbox");
    Asset::LoadedProjectContent content;JET_CHECK(loader.LoadProject(project.descriptor,content));const auto before=loader.Stats().currentBytes;
    const auto identity=content.payloads[0].View().descriptor.id;project.descriptor.files[2].payload.digest.bytes[0]^=1;
    JET_CHECK(!loader.LoadProject(project.descriptor,content));JET_CHECK(loader.Stats().currentBytes==before);JET_CHECK(content.payloads[0].View().descriptor.id==identity);
}
JET_TEST("Typed project loading rejects a material paired with another texture identity") {
    Tests::CookedFixtureSource source;Asset::ProjectContentLoader loader(source,1,{});Tests::FixtureProjectRecords a("Sandbox"),b("ContentValidation");
    a.descriptor.files[1]=b.descriptor.files[1];Asset::LoadedProjectContent content;
    JET_CHECK(loader.LoadProject(a.descriptor,content).Code()==Core::RuntimeResultCode::DataInvalid);
    JET_CHECK(loader.Stats().currentBytes==0);
}
}
