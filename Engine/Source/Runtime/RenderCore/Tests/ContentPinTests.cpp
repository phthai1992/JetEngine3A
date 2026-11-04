#include "ContentPin.h"
#include "TestFramework.h"
using namespace JetEngine;
JET_TEST("Explicit content claims keep held packet pins after claim retirement"){
 RenderCore::ContentPinLedger ledger;RenderCore::ContentClaim claim;JET_CHECK(ledger.Claim(0,{1,0,1},claim));auto stale=claim;RenderCore::ContentPin pin;JET_CHECK(ledger.Pin(claim,pin));JET_CHECK(ledger.ReleaseClaim(claim));ledger.Retire(0);JET_CHECK(!ledger.CanRelease(0,0));JET_CHECK(pin);pin.reset();JET_CHECK(ledger.CanRelease(0,0));JET_CHECK(ledger.ReleaseEntry(0,0));JET_CHECK(!ledger.Valid(stale));
}
JET_TEST("Submission fences and generations prevent premature reuse and stale pin access"){
 RenderCore::ContentPinLedger ledger;RenderCore::ContentClaim a,b;JET_CHECK(ledger.Claim(1,{2,0,1},a));JET_CHECK(ledger.Claim(1,{2,1,1},b));RenderCore::ContentPin pin;JET_CHECK(ledger.Pin(a,pin));JET_CHECK(ledger.Submit(pin,9));JET_CHECK(ledger.ReleaseClaim(a));JET_CHECK(ledger.ReleaseClaim(b));ledger.Retire(1);pin.reset();JET_CHECK(!ledger.CanRelease(1,8));JET_CHECK(ledger.ReleaseEntry(1,9));RenderCore::ContentClaim next;JET_CHECK(ledger.Claim(1,{3,0,1},next));JET_CHECK(next.generation!=a.generation || next.index!=a.index);
}

JET_TEST("Explicit claim pool saturation rejects without losing existing obligations"){
 RenderCore::ContentPinLedger ledger;std::array<RenderCore::ContentClaim,64> claims{};
 for(unsigned i=0;i<64;++i)JET_CHECK(ledger.Claim(i,{10,i,1},claims[i]));auto sentinel=claims[0];JET_CHECK(!ledger.Claim(0,{10,0,1},sentinel));JET_CHECK(ledger.Valid(sentinel));
 for(auto& c:claims)JET_CHECK(ledger.ReleaseClaim(c));for(unsigned i=0;i<64;++i){ledger.Retire(i);JET_CHECK(ledger.ReleaseEntry(i,0));}
}
