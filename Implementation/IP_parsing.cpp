#include<bits/stdc++.h>
using namespace std;

bool checkIPv4(string addr){
    int cnt=4;
    size_t start=0;
    while(cnt--){
        size_t p1=addr.find('.',start);
        string part=addr.substr(start,p1-start);
        
        if(part.empty() || part.size()>3) return false;
        
        for(char c:part){
            if(!isdigit(c)) return false;
        }
        
        if(part.size()>1 && part[0]=='0') return false;
        
        int x=stoi(part);
        if(x<0 || x>255) return false;
        
        if(cnt>0){
            if(p1==string::npos) return false;
            start=p1+1;
        }
        else {
            if(p1!=string::npos) return false;
        }
        
    }
    
    return true;
}

bool checkIPv6(string addr){
    int cnt=8;
    size_t start=0;
    while(cnt--){
        size_t p1=addr.find(':',start);
        string part=addr.substr(start,p1-start);
        
        if(part.empty() || part.size()>4) return false;
        
        for(char c:part){
            if(!isxdigit(c)) return false;
        }
        
        int x=stoi(part,nullptr,16);
        
        
        if(x<0 || x>65535) return false;
        
        if(cnt>0){
            if(p1==string::npos) return false;
            start=p1+1;
        }
        else {
            if(p1!=string::npos) return false;
        }
        
    }
    
    return true;
}

string IPAddr(string addr){

    if(checkIPv4(addr)) return "IPv4";
    else if(checkIPv6(addr)) return "IPv6";
    return "Invalid";
}