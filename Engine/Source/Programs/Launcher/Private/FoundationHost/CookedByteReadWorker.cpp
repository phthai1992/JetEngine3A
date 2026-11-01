#include "CookedByteReadWorker.h"
#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <mutex>
#include <new>
#include <thread>

namespace JetEngine::Launcher::Private {
namespace {
Core::RuntimeResult Error(Core::RuntimeResultCode code,const char* stage){
    return Core::RuntimeResult::Failure(code,stage,"Rejected.",Core::RuntimeResultSeverity::Recoverable);
}
}
struct CookedByteReadWorker::Impl {
    enum class State {Free,Queued,Reading,Ready,Failed,Cancelled};
    struct alignas(64) Block {std::uint8_t bytes[64]{};};
    struct Job {
        State state=State::Free;std::atomic_bool cancel{false};std::uint64_t generation=1;
        std::array<char,513> path{};std::uint64_t offset=0,session=0,reserved=0;std::uint32_t count=0;
        std::unique_ptr<Block[]> buffer;Core::RuntimeResult result=Core::RuntimeResult::Success();
    };
    CookedByteSourceLimits limits;CookedRangeReader read;void* context;
    const std::thread::id owner=std::this_thread::get_id();
    mutable std::mutex mutex;std::mutex shutdownMutex;std::condition_variable changed;std::unique_ptr<Job[]> jobs;std::thread worker;
    CookedByteSourceStats stats;bool stopping=false,valid=false;
    Impl(CookedByteSourceLimits cfg,CookedRangeReader function,void* value):limits(cfg),read(function),context(value){
        stats.metadataBytes=sizeof(Impl)+sizeof(CookedByteReadWorker)+std::uint64_t(sizeof(Job))*cfg.maxRequests;
        if(!read || !cfg.maxRequests || cfg.maxRequests>128 || !cfg.maxChunkBytes ||
           !cfg.maxReservedChunkBytes || stats.metadataBytes>cfg.maxCpuAllocationBytes){return;}
        try {jobs=std::make_unique<Job[]>(cfg.maxRequests);worker=std::thread([this]{Run();});valid=true;}
        catch(const std::exception&){jobs.reset();}
    }
    bool OnOwner() const noexcept{return std::this_thread::get_id()==owner;}
    Job* Find(Asset::ByteReadTicket ticket){
        if(!ticket.IsValid() || ticket.Value()>limits.maxRequests){return nullptr;}
        auto& job=jobs[static_cast<std::size_t>(ticket.Value()-1)];
        return job.state!=State::Free && job.generation==ticket.Generation() ? &job : nullptr;
    }
    Job* Queued(){for(std::uint32_t index=0;index<limits.maxRequests;++index){if(jobs[index].state==State::Queued){return &jobs[index];}}return nullptr;}
    void Run(){
        std::unique_lock<std::mutex> lock(mutex);
        for(;;){
            changed.wait(lock,[&]{return stopping || Queued()!=nullptr;});
            auto* job=Queued();if(!job){if(stopping){return;}continue;}
            job->state=State::Reading;lock.unlock();
            auto result=Core::RuntimeResult::Success();
            try {result=read(context,job->path.data(),job->offset,reinterpret_cast<std::uint8_t*>(job->buffer.get()),job->count,job->cancel);}
            catch(const std::exception&){result=Error(Core::RuntimeResultCode::IoFailure,"Byte.Read");}
            lock.lock();
            if(job->cancel.load(std::memory_order_acquire)){
                job->result=Error(Core::RuntimeResultCode::Cancelled,"Byte.Read");job->state=State::Cancelled;
            }else if(result){job->result=Core::RuntimeResult::Success();job->state=State::Ready;}
            else{job->result=Error(result.Code(),"Byte.Read");job->state=State::Failed;}
            changed.notify_all();
        }
    }
    void Stop(){
        std::lock_guard<std::mutex> shutdown(shutdownMutex);
        {std::lock_guard<std::mutex> lock(mutex);stopping=true;
            if(jobs){for(std::uint32_t index=0;index<limits.maxRequests;++index){auto& job=jobs[index];
                if(job.state==State::Free){continue;}job.cancel.store(true,std::memory_order_release);
                if(job.state!=State::Reading){job.state=State::Cancelled;job.result=Error(Core::RuntimeResultCode::Cancelled,"Byte.Stop");}
            }}changed.notify_all();
        }
        if(worker.joinable()){worker.join();}
    }
};
CookedByteReadWorker::CookedByteReadWorker(CookedByteSourceLimits limits,CookedRangeReader reader,void* context):impl_(std::make_unique<Impl>(limits,reader,context)){}
CookedByteReadWorker::~CookedByteReadWorker(){impl_->Stop();}
Core::RuntimeResult CookedByteReadWorker::BeginRead(const Asset::ByteReadDesc& desc,Asset::ByteReadTicket& output){
    auto& self=*impl_;if(!self.OnOwner()){return Error(Core::RuntimeResultCode::ThreadViolation,"Byte.Begin");}
    if(!self.valid){return Error(Core::RuntimeResultCode::InitializationFailed,"Byte.Begin");}
    if(!Asset::IsPortableCookedPath(desc.relativePath) || !desc.byteCount || !desc.sessionGeneration || desc.offset>UINT64_MAX-desc.byteCount){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Begin");}
    std::lock_guard<std::mutex> lock(self.mutex);
    if(self.stopping){return Error(Core::RuntimeResultCode::InvalidTransition,"Byte.Begin");}
    const auto reserved=(std::uint64_t(desc.byteCount)+63)&~std::uint64_t(63);
    if(desc.byteCount>self.limits.maxChunkBytes || self.stats.outstanding>=self.limits.maxRequests ||
        reserved>self.limits.maxReservedChunkBytes-self.stats.reservedBytes ||
        reserved>self.limits.maxCpuAllocationBytes-self.stats.metadataBytes-self.stats.reservedBytes){return Error(Core::RuntimeResultCode::CapacityExceeded,"Byte.Begin");}
    std::uint32_t index=0;
    for(;index<self.limits.maxRequests;++index){if(self.jobs[index].state==Impl::State::Free && self.jobs[index].generation!=0){break;}}
    if(index==self.limits.maxRequests){return Error(Core::RuntimeResultCode::CapacityExceeded,"Byte.Begin");}
    auto& job=self.jobs[index];
    // Reserve the actual alignment-rounded allocation before allocating/queuing.
    self.stats.reservedBytes+=reserved;
    try{job.buffer=std::make_unique<Impl::Block[]>(static_cast<std::size_t>(reserved/64));}
    catch(const std::bad_alloc&){self.stats.reservedBytes-=reserved;return Error(Core::RuntimeResultCode::CapacityExceeded,"Byte.Begin");}
    std::memcpy(job.path.data(),desc.relativePath,std::strlen(desc.relativePath)+1);
    job.offset=desc.offset;job.count=desc.byteCount;job.session=desc.sessionGeneration;job.reserved=reserved;
    job.cancel.store(false,std::memory_order_release);job.result=Core::RuntimeResult::Success();job.state=Impl::State::Queued;
    ++self.stats.outstanding;self.stats.peakOutstanding=std::max(self.stats.peakOutstanding,self.stats.outstanding);
    self.stats.peakReservedBytes=std::max(self.stats.peakReservedBytes,self.stats.reservedBytes);
    output=MakeTicket(index+1,job.generation);self.changed.notify_one();return Core::RuntimeResult::Success();
}
Core::RuntimeResult CookedByteReadWorker::Poll(Asset::ByteReadTicket ticket,Asset::ByteReadCompletion& output){
    auto& self=*impl_;if(!self.OnOwner()){return Error(Core::RuntimeResultCode::ThreadViolation,"Byte.Poll");}
    if(!self.valid || !Owns(ticket)){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Poll");}
    std::lock_guard<std::mutex> lock(self.mutex);auto* job=self.Find(ticket);if(!job){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Poll");}
    Asset::ByteReadCompletion result;
    if(job->state==Impl::State::Ready){result.state=Asset::ByteReadState::Ready;result.bytes={reinterpret_cast<const std::uint8_t*>(job->buffer.get()),job->count};}
    else if(job->state==Impl::State::Failed){result.state=Asset::ByteReadState::Failed;result.result=job->result;}
    else if(job->state==Impl::State::Cancelled){result.state=Asset::ByteReadState::Cancelled;result.result=job->result;}
    output=std::move(result);return Core::RuntimeResult::Success();
}
Core::RuntimeResult CookedByteReadWorker::Cancel(Asset::ByteReadTicket ticket){
    auto& self=*impl_;if(!self.OnOwner()){return Error(Core::RuntimeResultCode::ThreadViolation,"Byte.Cancel");}
    if(!self.valid || !Owns(ticket)){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Cancel");}
    std::lock_guard<std::mutex> lock(self.mutex);auto* job=self.Find(ticket);if(!job){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Cancel");}
    job->cancel.store(true,std::memory_order_release);
    if(job->state!=Impl::State::Reading){job->state=Impl::State::Cancelled;job->result=Error(Core::RuntimeResultCode::Cancelled,"Byte.Cancel");}
    self.changed.notify_one();return Core::RuntimeResult::Success();
}
Core::RuntimeResult CookedByteReadWorker::Release(Asset::ByteReadTicket ticket){
    auto& self=*impl_;if(!self.OnOwner()){return Error(Core::RuntimeResultCode::ThreadViolation,"Byte.Release");}
    if(!self.valid || !Owns(ticket)){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Release");}
    std::lock_guard<std::mutex> lock(self.mutex);auto* job=self.Find(ticket);if(!job){return Error(Core::RuntimeResultCode::InvalidArgument,"Byte.Release");}
    if(job->state==Impl::State::Reading || job->state==Impl::State::Queued){return Error(Core::RuntimeResultCode::InvalidTransition,"Byte.Release");}
    job->buffer.reset();self.stats.reservedBytes-=job->reserved;--self.stats.outstanding;
    job->reserved=0;job->state=Impl::State::Free;job->generation=job->generation==UINT64_MAX ? 0 : job->generation+1;
    return Core::RuntimeResult::Success();
}
CookedByteSourceStats CookedByteReadWorker::Stats() const {if(!impl_->OnOwner()){return {};}std::lock_guard<std::mutex> lock(impl_->mutex);return impl_->stats;}
void CookedByteReadWorker::StopAndJoin(){impl_->Stop();}
Core::RuntimeResult CookedByteReadWorker::Restart(){
    auto& self=*impl_;if(!self.OnOwner()){return Error(Core::RuntimeResultCode::ThreadViolation,"Byte.Start");}
    std::lock_guard<std::mutex> shutdown(self.shutdownMutex);std::lock_guard<std::mutex> lock(self.mutex);
    if(!self.valid){return Error(Core::RuntimeResultCode::InitializationFailed,"Byte.Start");}
    if(self.worker.joinable()){return Core::RuntimeResult::Success();}
    if(self.stats.outstanding){return Error(Core::RuntimeResultCode::InvalidTransition,"Byte.Start");}
    self.stopping=false;
    try{self.worker=std::thread([&self]{self.Run();});}catch(const std::exception&){self.stopping=true;return Error(Core::RuntimeResultCode::InitializationFailed,"Byte.Start");}
    return Core::RuntimeResult::Success();
}
} // namespace JetEngine::Launcher::Private
