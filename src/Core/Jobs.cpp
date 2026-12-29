#include "Core/Core.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <deque>
#include <algorithm>

namespace {
std::vector<DWORD_PTR> cores(){
    DWORD_PTR allowed=0,system=0;
    GetProcessAffinityMask(GetCurrentProcess(),&allowed,&system);
    DWORD bytes=0;
    GetLogicalProcessorInformation(nullptr,&bytes);
    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> cpu(bytes/sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
    std::vector<DWORD_PTR> result;
    if(GetLogicalProcessorInformation(cpu.data(),&bytes)){
        for(auto& entry:cpu){
            auto mask=entry.ProcessorMask&allowed;
            if(entry.Relationship==RelationProcessorCore && mask)result.push_back(mask&-mask);
        }
    }
    return result;
}
const auto masks=cores();
struct Batch {void (*run)(void*,unsigned);void* data;unsigned left;};
struct Job {Batch* batch;unsigned index;};
std::mutex guard, lifecycle;
std::condition_variable ready,done;
std::deque<Job> queue;
std::vector<std::thread> workers;
bool stopping=false;
thread_local bool workerThread=false;
void work(DWORD_PTR mask){
    workerThread=true;
    SetThreadAffinityMask(GetCurrentThread(),mask);
    std::unique_lock<std::mutex> lock(guard);
    for(;;){
        ready.wait(lock,[]{return stopping||!queue.empty();});
        if(stopping)return;
        auto job=queue.front();queue.pop_front();
        lock.unlock();
        job.batch->run(job.batch->data,job.index);
        lock.lock();
        if(!--job.batch->left)done.notify_all();
    }
}
}
unsigned NwxWorkerLimit(){return masks.empty()?0:unsigned(masks.size()-1);}
unsigned NwxWorkers(){std::lock_guard<std::mutex> lock(guard);return unsigned(workers.size());}
void NwxSetWorkers(unsigned n){
    std::lock_guard<std::mutex> serial(lifecycle);
    std::unique_lock<std::mutex> lock(guard);
    stopping=true;ready.notify_all();
    lock.unlock();
    for(auto& w:workers)w.join();
    lock.lock();
    workers.clear();stopping=false;
    for(unsigned i=0;i<std::min(n,NwxWorkerLimit());++i){
        try{workers.emplace_back(work,masks[i+1]);}catch(...){break;}
    }
}
void NwxParallel(unsigned count,void (*run)(void*,unsigned),void* data){
    if(!count)return;
    if(workerThread){for(unsigned i=0;i<count;++i)run(data,i);return;}
    std::lock_guard<std::mutex> serial(lifecycle);
    std::unique_lock<std::mutex> lock(guard);
    if(workers.empty()||count==1){
        lock.unlock();
        for(unsigned i=0;i<count;++i)run(data,i);
        return;
    }
    Batch batch{run,data,count};
    for(unsigned i=0;i<count;++i)queue.push_back({&batch,i});
    ready.notify_all();
    done.wait(lock,[&]{return batch.left==0;});
}
