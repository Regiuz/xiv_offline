#pragma once
#include "native.h"
#include <functional>

namespace native {
// One world process, one observer and one fresh database per measured leg.
struct Benchmark {
    std::string scenario, client;
    fs::path directory;
    void provision(Context&,const std::string& session,const std::string& account) const;
    void observe(Process&,const std::function<void()>& check) const;
    void retire(const Context&) const;
};
using PlayBenchmark=std::function<void(Context&,const fs::path&,const Benchmark&)>;
void runBenchmarks(const Context&,const std::vector<std::wstring>&,const PlayBenchmark&);
}
