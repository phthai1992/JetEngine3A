#include "ProjectContent.h"
#include "TestFramework.h"
#include <vector>
#include <cstring>
#include <algorithm>
using namespace JetEngine;
namespace {
void Put32(std::vector<std::uint8_t>& b,unsigned at,std::uint32_t v){for(unsigned i=0;i<4;++i)b[at+i]=static_cast<std::uint8_t>(v>>(8*i));}
std::vector<std::uint8_t> Envelope(Asset::CookedPayloadDesc& d){
 std::vector<std::uint8_t> b(165);std::memcpy(b.data(),"JETCOOK2",8);Put32(b,8,2);Put32(b,12,96);d.id.bytes[0]=1;d.key.bytes[0]=2;d.kind=Asset::AssetKind::WorldDocument;d.byteSize=b.size();b[16]=1;b[32]=2;Put32(b,64,165);Put32(b,72,96);Put32(b,80,2);Put32(b,84,4);
 Put32(b,96,0x4c415644);Put32(b,100,1);Put32(b,104,160);Put32(b,112,5);Put32(b,124,1);Put32(b,128,0x53504544);Put32(b,136,165);Put32(b,152,48);b[160]=6;d.digest=Asset::ComputeSha256({b.data(),b.size()});return b;
}
}
JET_TEST("Counted catalogs validate bounds before borrowing and preserve legacy three file meaning"){
 Asset::ProjectContentDesc out;auto old=out.files.data();JET_CHECK(out.Files().size()==3 && out.Files().data==old);
 std::array<Asset::CookedFileDesc,64> files{};JET_CHECK(Asset::SetProjectCatalog(files.data(),64,nullptr,0,out));JET_CHECK(out.Files().size()==64);
 JET_CHECK(!Asset::SetProjectCatalog(files.data(),65,nullptr,0,out));JET_CHECK(out.Files().size()==64);JET_CHECK(!Asset::SetProjectCatalog(nullptr,1,nullptr,0,out));
}
JET_TEST("JETCOOK2 exact envelope and canonical scalar bounds reject corruption without output mutation"){
 Asset::CookedPayloadDesc d;auto b=Envelope(d);Asset::CookedPayloadView view;JET_CHECK(Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));JET_CHECK(view.chunkCount==2);
 view.chunkCount=77;b[160]=99;d.digest=Asset::ComputeSha256({b.data(),b.size()});JET_CHECK(!Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));JET_CHECK(view.chunkCount==77);
 b=Envelope(d);Put32(b,136,164);d.digest=Asset::ComputeSha256({b.data(),b.size()});JET_CHECK(!Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));
 b=Envelope(d);b[7]='1';d.digest=Asset::ComputeSha256({b.data(),b.size()});JET_CHECK(!Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));
}

JET_TEST("JETCOOK2 dependencies are exact bounded ordered nonzero records"){
 Asset::CookedPayloadDesc d;auto b=Envelope(d);b.resize(213);Put32(b,64,213);Put32(b,132,1);Put32(b,144,48);b[165]=3;b[181]=4;d.byteSize=b.size();d.digest=Asset::ComputeSha256({b.data(),b.size()});Asset::CookedPayloadView view;JET_CHECK(Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));
 auto original=b;b.resize(261);std::copy_n(original.data()+165,48,b.data()+213);Put32(b,64,261);Put32(b,132,2);Put32(b,144,96);d.byteSize=b.size();d.digest=Asset::ComputeSha256({b.data(),b.size()});view.chunkCount=77;JET_CHECK(!Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));JET_CHECK(view.chunkCount==77);
 b=original;b[181]=0;d.byteSize=b.size();d.digest=Asset::ComputeSha256({b.data(),b.size()});JET_CHECK(!Asset::ValidateCookedPayload({b.data(),b.size()},d,{},view));
}
