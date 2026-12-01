#include "TestFramework.h"
#include "ObjectTable.h"
#include "ObjectTableTestAccess.h"
#include "ObjectTestTypes.h"
#include <stdexcept>
#include <type_traits>

namespace {
using namespace JetEngine;
using namespace ObjectRuntime;
class Plain final : public Object {
public:
    explicit Plain(int* calls = nullptr) {
        if (calls)
            ++*calls;
    }
};
struct State {
    ObjectTable* table = nullptr;
    Object* external = nullptr;
    int constructors = 0, destroyed = 0, factories = 0, binders = 0, admissions = 0, requests = 0,
        nested = 0;
    bool throwFactory = false, throwConstructor = false, nullFactory = false, acceptBinder = true;
    bool acceptRequest = true, nest = false, unpublished = true, rejected = true;
    ObjectId candidate{};
    int events[8]{};
    int eventCount = 0;
    void Event(int value) noexcept {
        if (eventCount < 8)
            events[eventCount++] = value;
    }
    void Nested() noexcept {
        if (!nest)
            return;
        ObjectId out{};
        auto result = table->Access().CreateInitialized(
            +[](void* p) -> Core::Owned<Object> {
                auto& s = *static_cast<State*>(p);
                ++s.nested;
                return Core::Owned<Object>(new Plain);
            },
            this, +[](Object&, ObjectId, void*) noexcept { return true; }, nullptr, out);
        rejected = rejected && !result && !out.IsValid();
        rejected = rejected && !table->Create<Plain>(&nested).IsValid();
        rejected = rejected && !table->Control().Register(*external).IsValid();
    }
};
class Probe final : public Object {
public:
    explicit Probe(State& s) : state(s) {
        ++s.constructors;
        s.Event(1);
        s.unpublished = s.unpublished && !Id().IsValid();
        s.Nested();
        if (s.throwConstructor)
            throw std::runtime_error("constructor injection");
    }
    ~Probe() override {
        ++state.destroyed;
    }
    bool bound = false;
    State& state;

protected:
    bool AcceptAdmission(ObjectAdmissionMode mode, ObjectId candidate) const noexcept override {
        ++state.admissions;
        state.Event(3);
        state.Nested();
        state.unpublished =
            state.unpublished && !Id().IsValid() && !state.table->Resolve(candidate);
        return mode == ObjectAdmissionMode::Owned && bound;
    }
    bool AcceptDestroyRequest() noexcept override {
        ++state.requests;
        return state.acceptRequest;
    }
};
Core::Owned<Object> Factory(void* p) {
    auto& s = *static_cast<State*>(p);
    ++s.factories;
    if (s.throwFactory)
        throw std::runtime_error("factory injection");
    if (s.nullFactory)
        return {};
    return Core::Owned<Object>(new Probe(s));
}
bool Bind(Object& object, ObjectId candidate, void* p) noexcept {
    auto& s = *static_cast<State*>(p);
    ++s.binders;
    s.Event(2);
    s.candidate = candidate;
    s.Nested();
    s.unpublished = s.unpublished && !object.Id().IsValid() && !s.table->Resolve(candidate);
    static_cast<Probe&>(object).bound = true;
    return s.acceptBinder;
}
static_assert(noexcept(Bind(std::declval<Object&>(), {}, nullptr)), "Binder is noexcept.");
static_assert(std::is_same<decltype(&Bind), ObjectBinder>::value, "Fixed binder signature.");
static_assert(sizeof(ObjectId) == 16, "Identity layout is unchanged.");
static_assert(std::is_same<ObjectRuntime::Tests::CountedObject::JetDeclaredClass,
                           ObjectRuntime::Tests::CountedObject>::value,
              "Declaration alias identifies the declaring class.");
Core::RuntimeResult Create(State& s, ObjectId& out) {
    return s.table->Access().CreateInitialized(&Factory, &s, &Bind, &s, out);
}
}

JET_TEST("Initialized admission constructs binds validates then publishes one identity") {
    State s;
    ObjectTable table;
    s.table = &table;
    ObjectId out{};
    JET_CHECK(Create(s, out));
    JET_CHECK(out.IsValid() && table.Resolve(out)->Id() == out);
    JET_CHECK(s.unpublished && s.eventCount == 3);
    JET_CHECK(s.events[0] == 1 && s.events[1] == 2 && s.events[2] == 3);
    JET_CHECK(s.factories == 1 && s.binders == 1 && s.admissions == 1);
    table.Control().DestroyAll();
    JET_CHECK(s.destroyed == 1);
}
JET_TEST("Noexcept binder false preserves output unwinds unpublished state and burns generation") {
    State s;
    ObjectTable table;
    s.table = &table;
    const ObjectId sentinel{99, 8, 7};
    auto out = sentinel;
    s.acceptBinder = false;
    JET_CHECK(!Create(s, out));
    JET_CHECK(out == sentinel);
    JET_CHECK(s.destroyed == 1 && s.admissions == 0 && table.AliveCount() == 0 &&
              table.PendingDestroyCount() == 0);
    const auto rejected = s.candidate;
    JET_CHECK(rejected.IsValid());
    s.acceptBinder = true;
    JET_CHECK(Create(s, out));
    JET_CHECK(out.index == rejected.index && out.generation == rejected.generation + 1);
    JET_CHECK(!table.Resolve(rejected));
    table.Control().DestroyAll();
}
JET_TEST(
    "Factory constructor and null factory failures burn candidates without binding or publication") {
    State s;
    ObjectTable table;
    s.table = &table;
    ObjectId out{99, 2, 4};
    const auto sentinel = out;
    s.throwFactory = true;
    JET_CHECK(!Create(s, out));
    JET_CHECK(out == sentinel);
    s.throwFactory = false;
    s.throwConstructor = true;
    JET_CHECK(!Create(s, out));
    JET_CHECK(out == sentinel);
    s.throwConstructor = false;
    s.nullFactory = true;
    JET_CHECK(!Create(s, out));
    JET_CHECK(out == sentinel);
    JET_CHECK(s.binders == 0 && s.admissions == 0 && table.AliveCount() == 0);
    s.nullFactory = false;
    JET_CHECK(Create(s, out));
    JET_CHECK(out.index == 0 && out.generation == 4);
    table.Control().DestroyAll();
}
JET_TEST("Nested same-table create and register reject during constructor binder and admission") {
    State s;
    Plain external;
    ObjectTable table;
    s.table = &table;
    s.external = &external;
    s.nest = true;
    ObjectId out{};
    JET_CHECK(Create(s, out));
    JET_CHECK(s.rejected && s.nested == 0 && !external.Id().IsValid() && table.AliveCount() == 1);
    table.Control().DestroyAll();
}
JET_TEST("Raw owned and external admission reject unbound objects after actual construction") {
    State s;
    ObjectTable table;
    s.table = &table;
    JET_CHECK(!table.Create<Probe>(s).IsValid());
    JET_CHECK(s.constructors == 1 && s.destroyed == 1 && s.admissions == 1);
    Probe external(s);
    JET_CHECK(!table.Control().Register(external).IsValid());
    JET_CHECK(!external.Id().IsValid() && table.AliveCount() == 0);
    const auto ordinary = table.Create<Plain>();
    JET_CHECK(ordinary.IsValid());
    JET_CHECK(table.Destroy(ordinary));
    auto scope = table.Control().OpenApplyScope();
    JET_CHECK(table.Control().FlushPendingDestroy());
    JET_CHECK(table.AliveCount() == 0);
}
JET_TEST(
    "Destroy request rejection preserves state and duplicate pending requests do not replay hooks") {
    State s;
    ObjectTable table;
    s.table = &table;
    ObjectId out{};
    JET_CHECK(Create(s, out));
    s.acceptRequest = false;
    JET_CHECK(!table.Destroy(out));
    JET_CHECK(table.PendingDestroyCount() == 0 && table.Resolve(out));
    s.acceptRequest = true;
    JET_CHECK(table.Destroy(out));
    JET_CHECK(table.Destroy(out));
    JET_CHECK(s.requests == 2 && table.PendingDestroyCount() == 1);
    auto scope = table.Control().OpenApplyScope();
    JET_CHECK(table.Control().FlushPendingDestroy());
    JET_CHECK(s.destroyed == 1 && table.AliveCount() == 0);
}
JET_TEST("Initialized admission validates arguments and owner thread before factory side effects") {
    State s;
    ObjectTable table;
    s.table = &table;
    ObjectId out{99, 1, 1};
    const auto old = out;
    JET_CHECK(!table.Access().CreateInitialized(nullptr, &s, &Bind, &s, out));
    JET_CHECK(!table.Access().CreateInitialized(&Factory, &s, nullptr, &s, out));
    auto code = Core::RuntimeResultCode::Success;
    std::thread other([&] { code = Create(s, out).Code(); });
    other.join();
    JET_CHECK(code == Core::RuntimeResultCode::ThreadViolation);
    JET_CHECK(out == old && s.factories == 0);
}
JET_TEST("Rejected saturated candidates retire rather than wrapping or reissuing their identity") {
    State s;
    ObjectTable table;
    s.table = &table;
    auto seeded = table.Create<Plain>();
    {
        auto scope = table.Control().OpenApplyScope();
        JET_CHECK(table.Control().DestroyImmediate(seeded));
    }
    ObjectTableTestAccess::ForceSlotGeneration(table, seeded.index, UINT32_MAX);
    ObjectId out{};
    s.acceptBinder = false;
    JET_CHECK(!Create(s, out));
    JET_CHECK(s.candidate.index == seeded.index && s.candidate.generation == UINT32_MAX);
    s.acceptBinder = true;
    JET_CHECK(Create(s, out));
    JET_CHECK(out.index != seeded.index);
    table.Control().DestroyAll();
}
