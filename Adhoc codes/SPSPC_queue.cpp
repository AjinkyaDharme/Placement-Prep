// Thread safe queue implementation using locks


using namespace std;
template <typename T>
struct DataWrapper{
    T data{ };
    bool is_last_chunk{ false };
};

template <typename T, typename Callback>
class SPSC
{
public:
    Callback callback_;
    queue<DataWrapper<T>>queue_;
    mutex m;
    condition_variable cv;
    bool shutdown_{false};
    thread consumer_;

    SPSC(Callback callback):callback_{callback},consumer_{[this]{Consume();}} {}

    SPSC(const SPSC&)=delete;
    SPSC& operator=(const SPSC&)=delete;
    SPSC(SPSC&&)=delete;
    SPSC& operator=(SPSC&&)=delete;

    void PushWork(const DataWrapper<T>& wrapper){
        {
            lock_guard<mutex> lp(m);
            queue_.push(wrapper);
        }
        cv.notify_one();
    }

    void Consume(){
        while(true){
            DataWrapper<T>work;
            {
                unique_lock<mutex> lc(m);
                cv.wait(lc,[this]{ return !queue_.empty()||shutdown_ ;});

                if(shutdown_ && queue_.empty()) return;

                work=queue_.front();
                queue_.pop();
            }
            callback_(work.data);
            if(work.is_last_chunk) return;
        }
    }

    ~SPSC(){
        {
            lock_guard<mutex> lock(m);
            shutdown_=true;
        }
        cv.notify_one();
        consumer_.join();
    }
};