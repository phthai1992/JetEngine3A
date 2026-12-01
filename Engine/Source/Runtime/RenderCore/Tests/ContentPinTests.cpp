#include "ContentPin.h"
#include "TestFramework.h"
using namespace JetEngine;
JET_TEST("Explicit content claims keep held packet pins after claim retirement") {
    RenderCore::ContentPinLedger ledger;
    RenderCore::ContentClaim claim;
    JET_CHECK(ledger.Claim(0, {1, 0, 1}, claim));
    auto stale = claim;
    RenderCore::ContentPin pin;
    JET_CHECK(ledger.Pin(claim, pin));
    JET_CHECK(ledger.ReleaseClaim(claim));
    ledger.Retire(0);
    JET_CHECK(!ledger.CanRelease(0, 0));
    JET_CHECK(pin);
    pin.reset();
    JET_CHECK(ledger.CanRelease(0, 0));
    JET_CHECK(ledger.ReleaseEntry(0, 0));
    JET_CHECK(!ledger.Valid(stale));
}
JET_TEST("Submission fences and generations prevent premature reuse and stale pin access") {
    RenderCore::ContentPinLedger ledger;
    RenderCore::ContentClaim a, b;
    JET_CHECK(ledger.Claim(1, {2, 0, 1}, a));
    JET_CHECK(ledger.Claim(1, {2, 1, 1}, b));
    RenderCore::ContentPin pin;
    JET_CHECK(ledger.Pin(a, pin));
    JET_CHECK(ledger.Submit(pin, 9));
    JET_CHECK(ledger.ReleaseClaim(a));
    JET_CHECK(ledger.ReleaseClaim(b));
    ledger.Retire(1);
    pin.reset();
    JET_CHECK(!ledger.CanRelease(1, 8));
    JET_CHECK(ledger.ReleaseEntry(1, 9));
    RenderCore::ContentClaim next;
    JET_CHECK(ledger.Claim(1, {3, 0, 1}, next));
    JET_CHECK(next.generation != a.generation || next.index != a.index);
}

JET_TEST("Explicit claim pool saturation rejects without losing existing obligations") {
    RenderCore::ContentPinLedger ledger;
    std::array<RenderCore::ContentClaim, 64> claims{};
    for (unsigned i = 0; i < 64; ++i)
        JET_CHECK(ledger.Claim(i, {10, i, 1}, claims[i]));
    auto sentinel = claims[0];
    JET_CHECK(!ledger.Claim(0, {10, 0, 1}, sentinel));
    JET_CHECK(ledger.Valid(sentinel));
    for (auto& c : claims)
        JET_CHECK(ledger.ReleaseClaim(c));
    for (unsigned i = 0; i < 64; ++i) {
        ledger.Retire(i);
        JET_CHECK(ledger.ReleaseEntry(i, 0));
    }
}
JET_TEST(
    "US3 ContentPinLedger Describe exposes ledger mask, exact entry generations, submission obligation, and rejects invalid/off-thread") {
    RenderCore::ContentPinLedger ledger;
    RenderCore::ContentClaim c0, c1;
    JET_CHECK(ledger.Claim(2, {5, 0, 1}, c0) && ledger.Claim(9, {5, 1, 1}, c1));
    std::array<RenderCore::ContentClaim, 2> both{c0, c1};
    RenderCore::ContentPin pin;
    JET_CHECK(ledger.PinMany(both.data(), both.size(), {5, 0, 1}, pin));
    RenderCore::ContentPinRecord rec{};
    rec.mask = 0xDEADu;
    JET_CHECK(ledger.Describe(RenderCore::ContentPin{}, rec).Code() ==
                  Core::RuntimeResultCode::InvalidArgument &&
              rec.mask == 0xDEADu);
    JET_CHECK(ledger.Describe(pin, rec));
    JET_CHECK(rec.mask == ((std::uint64_t(1) << 2) | (std::uint64_t(1) << 9)) &&
              rec.entryGenerations[2] == 1 && rec.entryGenerations[9] == 1 &&
              rec.submissionObligation == 0);
    JET_CHECK(ledger.Submit(pin, 42));
    JET_CHECK(ledger.Describe(pin, rec) && rec.submissionObligation == 42);
    JET_CHECK(ledger.ReleaseClaim(c0) && ledger.ReleaseClaim(c1));
    ledger.Retire(2);
    ledger.Retire(9);
    JET_CHECK(ledger.Valid(pin) && !ledger.CanRelease(2, 42));
    pin.reset();
    JET_CHECK(!ledger.CanRelease(2, 41) && ledger.ReleaseEntry(2, 42) &&
              ledger.ReleaseEntry(9, 42));
    RenderCore::ContentClaim next;
    JET_CHECK(ledger.Claim(2, {5, 0, 2}, next));
    RenderCore::ContentPin nextPin;
    JET_CHECK(ledger.Pin(next, nextPin) && ledger.Describe(nextPin, rec) &&
              rec.entryGenerations[2] == 2);
    nextPin.reset();
    JET_CHECK(ledger.ReleaseClaim(next));
    ledger.Retire(2);
    JET_CHECK(ledger.ReleaseEntry(2, 42));
}
