#include <bits/stdc++.h>
#include <unistd.h>
#include <cerrno>

using namespace std;

struct Config {
    size_t workerCount;
    size_t queueCapacity;
};

struct Trade {
    uint64_t sequence;
    uint64_t timestampNs;
    string symbol;
    char side;
    uint32_t quantity;
    uint64_t pricePaise;
};

struct Stats {
    long long netQty=0;
    unsigned long long grossTurnover=0;

    uint64_t tradeCount=0;
    uint64_t buyCount=0;
    uint64_t sellCount=0;

    uint64_t firstTimestampNs=0;
    uint64_t lastTimestampNs=0;
};


// ============================================================
// BOUNDED BLOCKING QUEUE
// ============================================================

class BoundedQueue {
public:
    queue<Trade> q;
    size_t capacity;
    bool closed=false;

    mutex m;
    condition_variable notEmpty;
    condition_variable notFull;

    BoundedQueue(size_t cap) {
        capacity=cap;
    }

    bool push(Trade t) {
        unique_lock<mutex> lock(m);

        notFull.wait(lock,[&]{return closed || q.size()<capacity;});

        if(closed) return false;

        q.push(move(t));

        lock.unlock();
        notEmpty.notify_one();

        return true;
    }


    bool pop(Trade& t) {
        unique_lock<mutex> lock(m);

        notEmpty.wait(lock,[&]{return closed || !q.empty();});
            
        if(q.empty()) return false;

        t=move(q.front());

        q.pop();

        lock.unlock();
        notFull.notify_one();

        return true;
    }

    void close() {
        lock_guard<mutex> lock(m);

        closed=true;
        notEmpty.notify_all();
        notFull.notify_all();
    }
};


// ============================================================
// PARSE TRADE USING STRINGSTREAM
// ============================================================

bool parseTrade(const string& line,Trade& t) {
    string extra;
    stringstream ss(line);

    if(!(ss>>t.sequence>>t.timestampNs>>t.symbol>>t.side>>t.quantity>>t.pricePaise)) {
        return false;
    }

    // There should not be an extra field.
    if(ss>>extra) return false;

    if(t.side!='B' && t.side!='S') return false;
    if(t.quantity==0) return false;
    if(t.pricePaise==0) return false;
    if(t.symbol.empty() || t.symbol.size()>16) return false;

    return true;
}


// ============================================================
// WRITE ALL BYTES
// ============================================================

bool writeAll(int fd,const char* data,size_t n) {
    while(n>0) {
        ssize_t written=write(fd,data,n);

        if(written>0) {
            data+=written;
            n-=written;
        }
        else if(written<0 && errno==EINTR) {
            continue;
        }
        else {
            return false;
        }
    }

    return true;
}


// ============================================================
// MAIN FUNCTION
// ============================================================

int processTrades(const vector<int>& inputFds,int outputFd,const Config& cfg) {
    if(cfg.workerCount==0 || cfg.queueCapacity==0) return 1;

    BoundedQueue workQueue(cfg.queueCapacity);

    map<string,Stats> stats;

    mutex statsMutex;

    atomic<uint64_t> valid{0};
    atomic<uint64_t> malformed{0};
    atomic<uint64_t> duplicates{0};
    atomic<uint64_t> missingSeq{0};
    atomic<uint64_t> readErrors{0};

    atomic<int> activeReaders{(int)inputFds.size()};

    atomic<bool> fatal{false};

    if(inputFds.empty()) {
        workQueue.close();
    }


    // ========================================================
    // WORKERS
    // ========================================================

    vector<thread> workers;

    for(size_t i=0;i<cfg.workerCount;i++) {
        workers.emplace_back([&]() {
            Trade t;

            while(workQueue.pop(t)) {
                lock_guard<mutex> lock(statsMutex);

                Stats& s=stats[t.symbol];

                if(t.side=='B') {
                    s.netQty+=t.quantity;
                    s.buyCount++;
                }
                else {
                    s.netQty-=t.quantity;
                    s.sellCount++;
                }

                s.grossTurnover+=(unsigned long long)t.quantity*t.pricePaise;

                s.tradeCount++;

                if(s.tradeCount==1) {
                    s.firstTimestampNs=t.timestampNs;
                    s.lastTimestampNs=t.timestampNs;
                }
                else {
                    s.firstTimestampNs=min(s.firstTimestampNs,t.timestampNs);
                    s.lastTimestampNs=max(s.lastTimestampNs,t.timestampNs);
                }
            }
        });
    }


    // ========================================================
    // READERS
    // ========================================================

    vector<thread> readers;

    for(int fd:inputFds) {
        readers.emplace_back([&,fd]() {
            string pending;

            bool haveLastSeq=false;
            uint64_t lastSeq=0;

            char buf[4096];

            while(!fatal.load()) {
                ssize_t n=read(fd,buf,sizeof(buf));

                // =================================================
                // DATA RECEIVED
                // =================================================

                if(n>0) {
                    pending.append(buf,n);

                    // Process every complete line currently available.
                    while(true) {
                        size_t pos=pending.find('\n');

                        if(pos==string::npos) break;

                        string line=pending.substr(0,pos);

                        pending.erase(0,pos+1);

                        if(line.size()>256) {
                            malformed++;
                            continue;
                        }

                        Trade t;

                        // =========================================
                        // PARSE
                        // =========================================

                        if(!parseTrade(line,t)) {
                            malformed++;
                            continue;
                        }

                        // =========================================
                        // SEQUENCE CHECK
                        // =========================================

                        if(haveLastSeq) {

                            if(t.sequence<=lastSeq) {
                                duplicates++;
                                continue;
                            }

                            if(t.sequence>lastSeq+1) {
                                missingSeq+=t.sequence-lastSeq-1;
                            }
                        }

                        lastSeq=t.sequence;

                        haveLastSeq=true;

                        // =========================================
                        // SEND TO WORKERS
                        // =========================================

                        if(!workQueue.push(move(t))) break;

                        valid++;
                    }
                }

                // =================================================
                // EOF
                // =================================================

                else if(n==0) {

                    // Final line may not end with '\n'.
                    if(!pending.empty()) {
                        if(pending.size()>256) {
                            malformed++;
                        }
                        else {
                            Trade t;

                            if(!parseTrade(pending,t)) {
                                malformed++;
                            }
                            else {
                                bool accept=true;

                                if(haveLastSeq) {

                                    if(t.sequence<=lastSeq) {
                                        duplicates++;
                                        accept=false;
                                    }

                                    else if(t.sequence>lastSeq+1) {
                                        missingSeq+=t.sequence-lastSeq-1;
                                    }
                                }

                                if(accept) {
                                    lastSeq=t.sequence;

                                    haveLastSeq=true;

                                    if(workQueue.push(move(t))) {
                                        valid++;
                                    }
                                }
                            }
                        }
                    }

                    break;
                }

                // =================================================
                // INTERRUPTED SYSTEM CALL
                // =================================================

                else if(errno==EINTR) {
                    continue;
                }

                // =================================================
                // REAL READ ERROR
                // =================================================

                else {
                    readErrors++;

                    fatal=true;

                    workQueue.close();

                    break;
                }
            }

            // Last reader closes queue.
            if(activeReaders.fetch_sub(1)==1) {
                workQueue.close();
            }
        });
    }



    for(thread& t:readers) t.join();

    for(thread& t:workers) t.join();


    if(fatal.load()) return 2;


    string output;

    for(auto& [symbol,s]:stats) {
        output+=symbol+" "+
                to_string(s.netQty)+" "+
                to_string(s.grossTurnover)+" "+
                to_string(s.tradeCount)+" "+
                to_string(s.buyCount)+" "+
                to_string(s.sellCount)+" "+
                to_string(s.firstTimestampNs)+" "+
                to_string(s.lastTimestampNs)+"\n";
    }


    output+="SUMMARY valid="+to_string(valid.load())+
            " malformed="+to_string(malformed.load())+
            " duplicates="+to_string(duplicates.load())+
            " missingSeq="+to_string(missingSeq.load())+
            " readErrors="+to_string(readErrors.load())+"\n";


    if(!writeAll(outputFd,output.data(),output.size())) return 3;

    return 0;
}