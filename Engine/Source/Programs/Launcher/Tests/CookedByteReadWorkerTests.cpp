#include "TestFramework.h"
#include "CookedByteReadWorker.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
namespace {
using namespace JetEngine;
using Launcher::Private::CookedByteReadWorker;
struct Reader {
    std::mutex mutex;std::condition_variable changed;bool hold=false,entered=false,unblock=false;
    int calls=0;std::thread::id readerThread;
};
struct UnblockOnExit {
    Reader& reader;
    ~UnblockOnExit(){std::lock_guard<std::mutex> lock(reader.mutex);reader.unblock=true;reader.changed.notify_all();}
};
Core::RuntimeResult Read(void* context,const char*,std::uint64_t offset,std::uint8_t* bytes,std::size_t count,const std::atomic_bool&) {
    auto& reader=*static_cast<Reader*>(context);
    {std::unique_lock<std::mutex> lock(reader.mutex);reader.entered=true;reader.readerThread=std::this_thread::get_id();++reader.calls;reader.changed.notify_all();reader.changed.wait(lock,[&]{return !reader.hold || reader.unblock;});}
    for(std::size_t index=0;index<count;++index){bytes[index]=static_cast<std::uint8_t>(offset+index);}
    return Core::RuntimeResult::Success();
}
Asset::ByteReadCompletion Await(CookedByteReadWorker& source,Asset::ByteReadTicket ticket){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    Asset::ByteReadCompletion result;
    do{JET_CHECK(source.Poll(ticket,result));if(result.state!=Asset::ByteReadState::Pending){return result;}std::this_thread::yield();}while(std::chrono::steady_clock::now()<deadline);
    JET_CHECK(false);return result;
}
JET_TEST("Cooked IO delivers immutable source-owned ranges from a worker and releases reservations") {
    Reader reader;CookedByteReadWorker source({2,64,128,4096},Read,&reader);
    Asset::ByteReadTicket ticket;JET_CHECK(source.BeginRead({"Cooked/a.jec",4,16,1},ticket));
    auto result=Await(source,ticket);JET_CHECK(result.state==Asset::ByteReadState::Ready);JET_CHECK(result.bytes.size==16);
    JET_CHECK(result.bytes.data[0]==4 && result.bytes.data[15]==19);
    JET_CHECK(reader.readerThread!=std::this_thread::get_id());JET_CHECK(source.Stats().reservedBytes==64);
    JET_CHECK(source.Release(ticket));JET_CHECK(source.Stats().reservedBytes==0);JET_CHECK(source.Stats().outstanding==0);
    JET_CHECK(!source.Poll(ticket,result));
}
JET_TEST("Cooked IO rejects request count chunk and byte caps without partial admission") {
    Reader reader;CookedByteReadWorker source({1,64,64,4096},Read,&reader);
    Asset::ByteReadTicket first,extra;
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,1,1},first));
    JET_CHECK(source.BeginRead({"Cooked/b.jec",0,1,1},extra).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(!extra.IsValid());JET_CHECK(source.Stats().outstanding==1);JET_CHECK(source.Stats().reservedBytes==64);
    JET_CHECK(Await(source,first).state==Asset::ByteReadState::Ready);JET_CHECK(source.Release(first));
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,65,1},extra).Code()==Core::RuntimeResultCode::CapacityExceeded);
    JET_CHECK(source.Stats().reservedBytes==0);
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,1,2},extra));JET_CHECK(source.Cancel(extra));
    JET_CHECK(Await(source,extra).state==Asset::ByteReadState::Cancelled);JET_CHECK(source.Release(extra));
}
JET_TEST("Cooked IO cancellation retains in-flight storage until worker acknowledgement") {
    Reader reader;reader.hold=true;CookedByteReadWorker source({2,64,64,4096},Read,&reader);
    UnblockOnExit cleanup{reader};
    Asset::ByteReadTicket ticket;JET_CHECK(source.BeginRead({"Cooked/a.jec",0,16,1},ticket));
    {std::unique_lock<std::mutex> lock(reader.mutex);JET_CHECK(reader.changed.wait_for(lock,std::chrono::seconds(5),[&]{return reader.entered;}));}
    JET_CHECK(source.Cancel(ticket));Asset::ByteReadCompletion pending;JET_CHECK(source.Poll(ticket,pending));
    const bool retained=pending.state==Asset::ByteReadState::Pending && source.Stats().reservedBytes==64;
    const bool rejected=!source.Release(ticket);
    {std::lock_guard<std::mutex> lock(reader.mutex);reader.unblock=true;reader.changed.notify_all();}
    const auto result=Await(source,ticket);JET_CHECK(retained);JET_CHECK(rejected);
    JET_CHECK(result.state==Asset::ByteReadState::Cancelled);JET_CHECK(result.result.Code()==Core::RuntimeResultCode::Cancelled);
    JET_CHECK(source.Release(ticket));JET_CHECK(source.Stats().reservedBytes==0);
}
JET_TEST("Cooked IO independently enforces aggregate bytes and total CPU allocation") {
    Reader reader;CookedByteReadWorker source({2,64,64,4096},Read,&reader);
    Asset::ByteReadTicket first,second;
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,1,1},first));
    JET_CHECK(source.BeginRead({"Cooked/b.jec",0,1,1},second).Code()==Core::RuntimeResultCode::CapacityExceeded);
    (void)Await(source,first);JET_CHECK(source.Release(first));
    const auto metadata=source.Stats().metadataBytes;
    CookedByteReadWorker cpuBound({2,64,128,metadata+64},Read,&reader);
    JET_CHECK(cpuBound.BeginRead({"Cooked/a.jec",0,1,1},first));
    JET_CHECK(cpuBound.BeginRead({"Cooked/b.jec",0,1,1},second).Code()==Core::RuntimeResultCode::CapacityExceeded);
    (void)Await(cpuBound,first);JET_CHECK(cpuBound.Release(first));
    JET_CHECK(cpuBound.Stats().peakReservedBytes==64);
}
JET_TEST("Cooked IO cancels queued work before invoking its reader") {
    Reader reader;reader.hold=true;CookedByteReadWorker source({2,64,128,4096},Read,&reader);UnblockOnExit cleanup{reader};
    Asset::ByteReadTicket first,queued;
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,1,1},first));
    {std::unique_lock<std::mutex> lock(reader.mutex);JET_CHECK(reader.changed.wait_for(lock,std::chrono::seconds(5),[&]{return reader.entered;}));}
    JET_CHECK(source.BeginRead({"Cooked/b.jec",0,1,1},queued));JET_CHECK(source.Cancel(queued));
    JET_CHECK(Await(source,queued).state==Asset::ByteReadState::Cancelled);JET_CHECK(source.Release(queued));
    {std::lock_guard<std::mutex> lock(reader.mutex);reader.unblock=true;reader.changed.notify_all();}
    (void)Await(source,first);JET_CHECK(source.Release(first));JET_CHECK(reader.calls==1);
}
Core::RuntimeResult ReadFailure(void*,const char*,std::uint64_t,std::uint8_t*,std::size_t,const std::atomic_bool&){
    return Core::RuntimeResult::Failure(Core::RuntimeResultCode::IoFailure,"Fault","Short read.",Core::RuntimeResultSeverity::Recoverable);
}
JET_TEST("Cooked IO reports terminal failure and acknowledges storage before release") {
    CookedByteReadWorker source({2,64,128,4096},ReadFailure);Asset::ByteReadTicket ticket;
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,16,1},ticket));const auto result=Await(source,ticket);
    JET_CHECK(result.state==Asset::ByteReadState::Failed);JET_CHECK(result.result.Code()==Core::RuntimeResultCode::IoFailure);
    JET_CHECK(result.bytes.data==nullptr && result.bytes.size==0);JET_CHECK(source.Stats().reservedBytes==64);
    JET_CHECK(source.Release(ticket));JET_CHECK(source.Stats().reservedBytes==0);
}
JET_TEST("Cooked IO rejects foreign tickets bad paths and wrong threads in every build") {
    Reader reader;CookedByteReadWorker source({2,64,128,4096},Read,&reader),other({2,64,128,4096},Read,&reader);
    Asset::ByteReadTicket ticket;JET_CHECK(!source.BeginRead({"../bad",0,16,1},ticket));JET_CHECK(!ticket.IsValid());
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,16,1},ticket));Asset::ByteReadCompletion result;
    JET_CHECK(!other.Poll(ticket,result));bool rejected=false;
    std::thread thread([&]{rejected=source.Cancel(ticket).Code()==Core::RuntimeResultCode::ThreadViolation;});thread.join();JET_CHECK(rejected);
    (void)Await(source,ticket);JET_CHECK(source.Release(ticket));source.StopAndJoin();
    JET_CHECK(source.BeginRead({"Cooked/a.jec",0,16,2},ticket).Code()==Core::RuntimeResultCode::InvalidTransition);
    JET_CHECK(source.Restart());JET_CHECK(source.BeginRead({"Cooked/a.jec",0,16,2},ticket));
    (void)Await(source,ticket);JET_CHECK(source.Release(ticket));
}
}
