template <typename Iter, typename Value>
Value DoParallelCalc(const Iter startIter, const Iter endIter, Value initialValue = {}) {

    auto n=std::distance(startIter,endIter);
    if(n==0) return initialValue;
    
    int num_threads=thread::hardware_concurrency();
    vector<thread>threads(num_threads-1);
    int chunk_size=(n+num_threads-1)/num_threads;
    vector<Value>results(num_threads);
    
    auto dowork=[&](int index,auto blockStart,auto blockEnd){
        results[index]=accumulate(blockStart,blockEnd,Value{});
    };

    auto blockStart=startIter;
    for(int i=0;i<num_threads-1;i++){
        auto blockEnd=blockStart+chunk_size;
        threads[i]=thread(dowork,i,blockStart,blockEnd);
        blockStart=blockEnd;
    }

    results[num_threads-1]=accumulate(blockStart,endIter,Value{});
    for(auto& x:threads) x.join();

    return accumulate(results.begin(),results.end(),initialValue);

}