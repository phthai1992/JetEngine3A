#include "FramePacketPool.h"
#include "RenderContent.h"
#include "TestFramework.h"
#include <cstdio>
using namespace JetEngine;
JET_TEST(
    "A multi Level packet keeps exact lower entry pins through discard lease return and submitted fences") {
    RenderCore::ContentPinLedger ledger;
    RenderCore::ContentClaim a, b;
    JET_CHECK(ledger.Claim(2, {7, 1, 1}, a) && ledger.Claim(3, {7, 2, 1}, b));
    std::array<RenderCore::ContentClaim, 2> claims{a, b};
    RenderCore::ContentPin pin;
    JET_CHECK(ledger.PinMany(claims.data(), claims.size(), {7, 0, 1}, pin));
    JET_CHECK(ledger.Submit(pin, 19));
    EngineRuntime::Private::FramePacketPool packets;
    RenderCore::RenderScene scene;
    scene.scope = {7, 0, 1};
    RenderCore::RenderItem item;
    item.scope = {7, 1, 1};
    scene.items.push_back(item);
    item.scope = {7, 2, 1};
    scene.items.push_back(item);
    JET_CHECK(packets.Publish(scene, 7, 8, 9, std::move(pin), 10));
    auto lease = packets.Acquire();
    JET_CHECK(lease && lease.Scene().items[1].scope.index == 2 && lease.Surface() == 10);
    JET_CHECK(ledger.ReleaseClaim(a) && ledger.ReleaseClaim(b));
    ledger.Retire(2);
    ledger.Retire(3);
    JET_CHECK(!packets.Drain() && !ledger.CanRelease(2, 19));
    lease.Reset();
    packets.CollectReturned();
    JET_CHECK(!ledger.CanRelease(2, 18) && ledger.ReleaseEntry(2, 19) &&
              ledger.ReleaseEntry(3, 19));
}
JET_TEST(
    "Replacement and streamed scope index reuse cannot rebind held packets or retire their exact lower generations early") {
    RenderCore::ContentPinLedger ledger;
    EngineRuntime::Private::FramePacketPool packets;
    RenderCore::ContentClaim oldMain, oldStream, fresh;
    JET_CHECK(ledger.Claim(4, {18, 0, 1}, oldMain) && ledger.Claim(5, {18, 1, 1}, oldStream));
    std::array<RenderCore::ContentClaim, 2> oldClaims{oldMain, oldStream};
    RenderCore::ContentPin oldPin;
    JET_CHECK(ledger.PinMany(oldClaims.data(), 2, {18, 0, 1}, oldPin) && ledger.Submit(oldPin, 40));
    RenderCore::RenderScene old;
    old.scope = {18, 0, 1};
    RenderCore::RenderItem item;
    item.scope = {18, 1, 1};
    old.items.push_back(item);
    JET_CHECK(packets.Publish(old, 18, 90, 1, std::move(oldPin), 1));
    auto held = packets.Acquire();
    JET_CHECK(held);
    JET_CHECK(ledger.ReleaseClaim(oldMain) && ledger.ReleaseClaim(oldStream));
    ledger.Retire(4);
    ledger.Retire(5);
    JET_CHECK(ledger.Claim(6, {18, 1, 2}, fresh));
    RenderCore::ContentPin newPin;
    JET_CHECK(ledger.PinMany(&fresh, 1, {18, 0, 2}, newPin));
    RenderCore::RenderScene next;
    next.scope = {18, 0, 2};
    item.scope = {18, 1, 2};
    next.items.push_back(item);
    JET_CHECK(packets.Publish(next, 18, 91, 2, std::move(newPin), 2));
    auto live = packets.Acquire();
    JET_CHECK(live && held.Scene().scope.generation == 1 && live.Scene().scope.generation == 2 &&
              held.Scene().items[0].scope.generation == 1 &&
              live.Scene().items[0].scope.generation == 2);
    JET_CHECK(!packets.Drain() && !ledger.CanRelease(4, 40) && !ledger.CanRelease(5, 40));
    held.Reset();
    packets.CollectReturned();
    JET_CHECK(!ledger.CanRelease(4, 39) && ledger.ReleaseEntry(4, 40) &&
              ledger.ReleaseEntry(5, 40));
    JET_CHECK(ledger.ReleaseClaim(fresh));
    live.Reset();
    JET_CHECK(packets.Drain());
    ledger.Retire(6);
    JET_CHECK(ledger.ReleaseEntry(6, 40));
    JET_CHECK(packets.StorageBytes() <= 24 * 1024 * 1024);
}

JET_TEST(
    "Frame packet pool and RenderContent layouts preserve 24 MiB packet ceiling and item accounting") {
    using JetEngine::EngineRuntime::Private::FramePacketPool;
    static_assert(sizeof(RenderCore::RenderSelectionId) == 16,
                  "ADR-0028 16-byte RenderSelectionId gate.");
    static_assert(sizeof(RenderCore::RenderContent) == 48, "ADR-0028 48-byte RenderContent gate.");
    static_assert(FramePacketPool::PacketBytes == 8u * 1024u * 1024u,
                  "PacketBytes must remain 8 MiB.");
    static_assert(3u * FramePacketPool::PacketBytes <= 24u * 1024u * 1024u,
                  "Three-slot FramePacketPool ceiling must remain <= 24 MiB.");
    // M8 Slice 3 embeds inline fixed-capacity lights[33] + skyLight per RenderScene (3 slots)
    // for zero-heap per-frame light extraction.
    static_assert(sizeof(FramePacketPool) <= 16u * 1024u,
                  "Unpopulated FramePacketPool metadata remains compact.");
    FramePacketPool pool;
    std::printf(
        "[015.RuntimeLayout] RenderSelectionId=%zu RenderContent=%zu RenderItem=%zu FramePacketPool=%zu StorageBytes=%zu\n",
        sizeof(JetEngine::RenderCore::RenderSelectionId),
        sizeof(JetEngine::RenderCore::RenderContent), sizeof(JetEngine::RenderCore::RenderItem),
        sizeof(FramePacketPool), pool.StorageBytes());
    JET_CHECK(pool.StorageBytes() <= 24u * 1024u * 1024u);
}
