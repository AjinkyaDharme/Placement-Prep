#include<bits/stdc++.h>
using namespace std;

template<typename T>
class Vector{
    public:
        T* data;
        size_t size;
        size_t cap;

        void resize(){
            size_t new_cap=(cap==0)?1:2*cap;
            T* new_data= new T[new_cap];
            for(int i=0;i<size;i++){
                new_data[i]=data[i];
            }

            delete[] data;
            cap=new_cap;
            data=new_data;  
        }

        Vector(): data{nullptr},size{0},cap{0} {}

        ~Vector(){
            delete[] data;
        }
        
        Vector(const Vector& other){
            data= new T[other.cap];
            size=other.size;
            cap=other.cap;
            for(int i=0;i<size;i++){
                data[i]=other.data[i];
            }
        }

        Vector(Vector&& other){
            data=other.data;
            size=other.size;
            cap=other.cap;
            other.data=nullptr;
            other.size=0;
            other.cap=0;
        }

        Vector& operator=(const Vector& other){
            if(this==&other) return *this;
            T* new_data= new T[other.cap];
            for(int i=0;i<other.size;i++){
                new_data[i]=other.data[i];
            }
            
            delete[] data;
            data=new_data;
            cap=other.cap;
            size=other.size;

            return *this;
        }

        Vector& operator=(Vector&& other){
            if(this==&other) return *this;

            delete[] data;
        
            data=other.data;
            size=other.size;
            cap=other.cap;
            other.data=nullptr;
            other.size=0;
            other.cap=0;

            return *this;
        }

        void push_back(const T& ele){
            if(size==cap) resize();
            data[size++]=ele;
        }

        void push_back(T&& ele){
            if(size==cap) {
                T temp=std::move(ele);
                resize();
                data[size++]=std::move(ele);
            }
            else data[size++]=std::move(ele);
        }

        void pop_back(){
            size--;
        }

        T& operator[](int idx){
            return data[idx];
        }

};