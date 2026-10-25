#include<bits/stdc++.h>
using namespace std;

int main(){
    int** arr = new int*[3];
    
    for(int i = 0; i < 3; i++) {
        arr[i] = new int[4];
    }
    
    arr[1][2] = 50;      // *(*(arr + i) + j)
    cout << arr[1][2];  // 50 
    
    for (int i = 0; i < 3; i++) {
        delete[] arr[i];
    }
    delete[] arr;

}

