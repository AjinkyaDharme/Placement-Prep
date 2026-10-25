#include<bits/stdc++.h>
using namespace std;

int readers = 0;
std::mutex readerMutex;
std::binary_semaphore roomEmpty(1);

void reader() {
    {
        std::lock_guard<std::mutex> lock(readerMutex);
        ++readers;
        if (readers == 1) {
            roomEmpty.acquire();
        }
    }

    // Read the shared resource.
    readData();

    {
        std::lock_guard<std::mutex> lock(readerMutex);
        --readers;
        if (readers == 0) {
            roomEmpty.release();
        }
    }
}

void writer() {
    roomEmpty.acquire();

    // Modify the shared resource.
    writeData();

    roomEmpty.release();
}


leads to Starvation if reader keeps coming up
