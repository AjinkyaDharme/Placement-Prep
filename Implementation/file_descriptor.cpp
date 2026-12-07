#include<bits/stdc++.h>
using namespace std;

const int MAX_FD = 10;

struct File {
    string name;
    int offset;
    bool readable;
    bool writable;

    File(string n, bool r, bool w)
        : name(n), offset(0), readable(r), writable(w) {}
};

class Process {
private:
    File* fd_table[MAX_FD];

public:
    Process() {
        for (int i = 0; i < MAX_FD; i++)
            fd_table[i] = nullptr;
    }

    // Open a file and return its file descriptor
    int openFile(string name, bool readable, bool writable) {

        // Find free FD
        for (int fd = 0; fd < MAX_FD; fd++) {

            if (fd_table[fd] == nullptr) {

                fd_table[fd] =
                    new File(name, readable, writable);

                return fd;
            }
        }

        return -1; // No free FD
    }

    void closeFile(int fd) {

        if (fd < 0 || fd >= MAX_FD ||
            fd_table[fd] == nullptr) {
            cout << "Invalid FD\n";
            return;
        }

        delete fd_table[fd];
        fd_table[fd] = nullptr;
    }

    void printFDTable() {

        for (int fd = 0; fd < MAX_FD; fd++) {

            if (fd_table[fd] != nullptr) {

                cout << "FD " << fd
                     << " -> "
                     << fd_table[fd]->name
                     << ", offset = "
                     << fd_table[fd]->offset
                     << '\n';
            }
        }
    }
};


