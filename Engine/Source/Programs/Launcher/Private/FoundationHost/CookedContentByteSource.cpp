#include "CookedContentByteSource.h"
#include "Common_3/Utilities/Interfaces/IFileSystem.h"
#include <algorithm>
#include <limits>

namespace JetEngine::Launcher::Private {
namespace {
Core::RuntimeResult Failed(Core::RuntimeResultCode code){
    return Core::RuntimeResult::Failure(code,"Byte.Native","Read failed.",Core::RuntimeResultSeverity::Recoverable);
}
Core::RuntimeResult ReadPackaged(void*,const char* path,std::uint64_t offset,std::uint8_t* output,
    std::size_t count,const std::atomic_bool& cancelled){
    if(cancelled.load(std::memory_order_acquire)){return Failed(Core::RuntimeResultCode::Cancelled);}
    struct Stream {
        FileStream value{};bool open=false;
        ~Stream(){if(open){fsCloseStream(&value);}}
    } stream;
    if(!fsOpenStreamFromPath(RD_OTHER_FILES,path,FM_READ,&stream.value)){
        return Failed(FS_ERR_CTX.code==FS_NOT_FOUND_ERR ? Core::RuntimeResultCode::NotFound : Core::RuntimeResultCode::IoFailure);
    }
    stream.open=true;
    const auto length=fsGetStreamFileSize(&stream.value);
    if(length<0 || offset>static_cast<std::uint64_t>(length) || count>static_cast<std::uint64_t>(length)-offset ||
        offset>static_cast<std::uint64_t>(std::numeric_limits<ssize_t>::max()) ||
        !fsSeekStream(&stream.value,SBO_START_OF_FILE,static_cast<ssize_t>(offset))){return Failed(Core::RuntimeResultCode::IoFailure);}
    std::size_t consumed=0;
    while(consumed<count){
        if(cancelled.load(std::memory_order_acquire)){return Failed(Core::RuntimeResultCode::Cancelled);}
        const auto read=fsReadFromStream(&stream.value,output+consumed,std::min<std::size_t>(count-consumed,64*1024));
        if(read==0 || read>count-consumed){return Failed(Core::RuntimeResultCode::IoFailure);}
        consumed+=read;
    }
    return Core::RuntimeResult::Success();
}
}
Core::Owned<CookedByteReadWorker> CreateCookedContentByteSource(CookedByteSourceLimits limits){
    return std::make_unique<CookedByteReadWorker>(limits,&ReadPackaged);
}
} // namespace JetEngine::Launcher::Private
