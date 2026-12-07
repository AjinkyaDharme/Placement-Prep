#include<bits/stdc++.h>
using namespace std;

class String{
  public:
    char* data_;
    size_t size_;

    String():data_{new char[1]},size_{0} {
        data_[0]='\0';
    }
    
    String(const char* str){
        size_=strlen(str);
        data_=new char[size_+1];
        memcpy(data_,str,size_+1);
    }

    String(const String& other){
        size_=other.size_;
        data_=new char[size_+1];
        memcpy(data_,other.data_,size_+1);
    }

    String(String&& other){
        data_=other.data_;
        size_=other.size_;
        other.data_=nullptr;
        other.size_=0;
    }

    ~String(){
        delete[] data_;
    }

    String& operator=(const String& other){
        size_=other.size_;
        delete[] data_;
        data_=new char[size_+1];
        memcpy(data_,other.data_,size_+1);

        return *this;
    }

    String& operator=(String&& other){
        delete[] data_;
        data_=other.data_;
        size_=other.size_;
        other.data_=nullptr;
        other.size_=0;

        return *this;
    }
};





