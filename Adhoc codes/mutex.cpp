class Mutex
{
public:
    void lock(){
        for(int i=0;i<100;i++){
            if(!flag.test_and_set()) return;
        }

        while(flag.test_and_set()){
            this_thread::yield();
        }
    }

    void unlock(){
        flag.clear();
    }

private:
    atomic_flag flag{false};
};