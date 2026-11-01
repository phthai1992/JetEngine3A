#pragma once
#include "Common_3/Graphics/Interfaces/IGraphics.h"
#include "Common_3/Utilities/Interfaces/ILog.h"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#if defined(ANDROID)
#include <sys/system_properties.h>
#endif
namespace JetEngine::ForgeBackend::Private {
class GpuTimestampTelemetry final {
public:
    void Initialize(Renderer* renderer,Queue* queue){
#if defined(ANDROID)
        char value[PROP_VALUE_MAX]={};const bool enabled=__system_property_get("debug.jetengine.p2_profile",value)>0&&value[0]=='1';
#else
        const char* value=std::getenv("JETENGINE_P2_PROFILE");const bool enabled=value&&value[0]=='1';
#endif
        if(!enabled)return;
        if(!renderer->pGpu->mTimestampQueries){RAW_LOGF(eINFO,"JetEngineP2Gpu status=Unsupported;reason=TimestampQueries");return;}
        getTimestampFrequency(queue,&frequency_);if(!std::isfinite(frequency_)||frequency_<=0)return;
        for(auto& pool:pools_){QueryPoolDesc desc{};desc.mType=QUERY_TYPE_TIMESTAMP;desc.mQueryCount=1;initQueryPool(renderer,&desc,&pool);}
        window_=std::chrono::steady_clock::now();
    }
    void Completed(Renderer* renderer,unsigned slot){
        if(!pools_[slot]||!pending_[slot])return;pending_[slot]=false;
        QueryData value{};getQueryData(renderer,pools_[slot],0,&value);
        if(!value.mValid || value.mEndTimestamp<value.mBeginTimestamp){++invalid_;return;}
        const double ms=1000.0*double(value.mEndTimestamp-value.mBeginTimestamp)/frequency_;
        const auto bucket=ms>=63.5?127:static_cast<unsigned>(ms*2);++bins_[bucket];++samples_;
        const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-window_).count();
        if(seconds>=10){RAW_LOGF(eINFO,"JetEngineP2Gpu samples=%llu;seconds=%.3f;p95_ms=%.3f;p99_ms=%.3f;invalid=%llu;tail=%llu;source=FenceConfirmedTimestamp;binWidth_ms=0.5\n",(unsigned long long)samples_,seconds,Percentile(95),Percentile(99),(unsigned long long)invalid_,(unsigned long long)bins_[127]);bins_={};samples_=invalid_=0;window_=std::chrono::steady_clock::now();}
    }
    void Begin(Cmd* command,unsigned slot){if(!pools_[slot])return;cmdResetQuery(command,pools_[slot],0,1);QueryDesc query{};cmdBeginQuery(command,pools_[slot],&query);}
    void End(Cmd* command,unsigned slot){if(!pools_[slot])return;QueryDesc query{};cmdEndQuery(command,pools_[slot],&query);cmdResolveQuery(command,pools_[slot],0,1);}
    void Submitted(unsigned slot){if(pools_[slot])pending_[slot]=true;}
    void Discard(unsigned slot){pending_[slot]=false;}
    void Shutdown(Renderer* renderer){for(auto& pool:pools_)if(pool){exitQueryPool(renderer,pool);pool=nullptr;}pending_={};}
private:
    double Percentile(unsigned percent)const{const auto rank=(samples_*percent+99)/100;std::uint64_t count=0;for(unsigned i=0;i<128;++i){count+=bins_[i];if(count>=rank)return i==127?-1.0:(i+1)*0.5;}return -1;}
    std::array<QueryPool*,2> pools_{};std::array<bool,2> pending_{};std::array<std::uint64_t,128> bins_{};
    double frequency_=0;std::uint64_t samples_=0,invalid_=0;std::chrono::steady_clock::time_point window_{};
};
}
