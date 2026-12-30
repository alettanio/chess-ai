#include "Core/Core.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <x86intrin.h>
#include <atomic>
#include <exception>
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
/** One loop. Whoever is free takes the next piece, the caller included, so a loop never waits for a thread that has not woken up. */
struct Batch {
    void (*run)(void*,unsigned);
    void* data;
    unsigned count,piece;
    std::atomic<unsigned> next{0};
    std::atomic<bool> failed{false};
    std::exception_ptr error;
    void Work(){
        for(;;){
            const unsigned first=next.fetch_add(piece,std::memory_order_relaxed);
            if(first>=count||failed.load(std::memory_order_relaxed))return;
            try{for(unsigned i=first,end=std::min(count,first+piece);i<end;++i)run(data,i);}
            catch(...){if(!failed.exchange(true))error=std::current_exception();}
        }
    }
};
std::mutex guard, lifecycle;
std::condition_variable ready,done;
Batch* current=nullptr;
unsigned number=0;                     // of the batch, so a thread works on each one once
std::atomic<unsigned> published{0},active{0};
std::vector<std::thread> workers;
bool stopping=false;
thread_local bool workerThread=false;
/** Loops of physics follow each other closely. Then looking around for a moment is cheaper than sleeping and waking.
    Threads do it only after two loops came shortly one after the other, so a single loop per frame costs nothing extra. */
std::atomic<bool> busy{false};
unsigned long long finished=0;
template<class F> void Spin(F&& until){for(int i=busy.load(std::memory_order_relaxed)?4000:0;i>0&&!until();--i)__builtin_ia32_pause();}
void work(DWORD_PTR mask){
    workerThread=true;
    SetThreadAffinityMask(GetCurrentThread(),mask);
    std::unique_lock<std::mutex> lock(guard);
    unsigned seen=number;
    for(;;){
        ready.wait(lock,[&]{return stopping||(current&&seen!=number);});
        if(stopping)return;
        seen=number;
        auto& batch=*current;
        ++active;
        lock.unlock();
        batch.Work();
        // The caller may leave as soon as nobody is active, so the batch is not touched after this.
        if(!--active){lock.lock();done.notify_all();lock.unlock();}
        Spin([&]{return published.load(std::memory_order_acquire)!=seen;});
        lock.lock();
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
    // A loop inside of another one runs on the thread that has it.
    if(workerThread||count==1){for(unsigned i=0;i<count;++i)run(data,i);return;}
    std::lock_guard<std::mutex> serial(lifecycle);
    std::unique_lock<std::mutex> lock(guard);
    if(workers.empty()){
        lock.unlock();
        workerThread=true;
        try{for(unsigned i=0;i<count;++i)run(data,i);}catch(...){workerThread=false;throw;}
        workerThread=false;
        return;
    }
    // Small pieces share uneven work well, but every piece costs a shared counter.
    Batch batch{run,data,count,std::max(1u,count/(unsigned(workers.size()+1)*8))};
    current=&batch;
    busy.store(__rdtsc()-finished<2000000,std::memory_order_relaxed);
    published.store(++number,std::memory_order_release);
    lock.unlock();
    ready.notify_all();
    workerThread=true;
    batch.Work();
    workerThread=false;
    lock.lock();
    current=nullptr;
    lock.unlock();
    Spin([]{return !active.load(std::memory_order_acquire);});
    lock.lock();
    done.wait(lock,[]{return !active.load();});
    finished=__rdtsc();
    lock.unlock();
    if(batch.error)std::rethrow_exception(batch.error);
}
