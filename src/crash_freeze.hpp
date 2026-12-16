// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "crash_archive.hpp"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace standalone::reports {
// Only a bounded public projection crosses to this writer. Neither the
// private dump/JSON path nor the fatal-exit writer joins a slow freeze save.
template<class Sink> struct PublicFreezes {
    Sink save;
    explicit PublicFreezes(Sink fn):save(std::move(fn)){}
    std::mutex mutex;
    std::condition_variable_any wake;
    std::deque<Snapshot> queue;
    std::jthread worker;
    void Submit(Snapshot snap){
        if(!worker.joinable())worker=std::jthread([this](std::stop_token stop){
            for(;;){
                std::unique_lock lock(mutex);
                wake.wait(lock,stop,[&]{return !queue.empty();});
                if(queue.empty())return;
                auto item=std::move(queue.front());queue.pop_front();
                lock.unlock();
                try {save(item);}catch(...){}
            }
        });
        std::lock_guard lock(mutex);
        if(queue.size()==5)queue.pop_front();
        queue.push_back(std::move(snap));wake.notify_one();
    }
};
}
