#include<bits/stdc++.h>
using namespace std;

struct Stats{
    long long netQuantity=0;
    long long turnOver=0;
};

int main(){
    map<string,Stats>mp;
    char buf[4096];
    string pending="";

    while(true){
        ssize_t n=read(0,buf,4096);
        if(n==0) break;

        pending.append(buf,n);
        size_t pos=0;

        while((pos=pending.find('\n'))!=string::npos){
            string line=pending.substr(0,pos);
            pending.erase(0,pos+1);

            if(line.empty()) continue;

            stringstream ss(line);
            long long timestamp,qty,price;
            string symbol;
            char side;

            ss>>timestamp>>symbol>>side>>qty>>price;

            if(side!='B' && side!='S') return 2;
            if(qty<0 || price<0) return 2;

            if(side=='B') mp[symbol].netQuantity+=qty;
            else mp[symbol].netQuantity-=qty;

            mp[symbol].turnOver+=(qty*price);
        }       
    }

    if(!pending.empty()){
        stringstream ss(pending);
        long long timestamp,qty,price;
        string symbol;
        char side;

        ss>>timestamp>>symbol>>side>>qty>>price;

        if(side!='B' && side!='S') return 2;
        if(qty<0 || price<0) return 2;

        if(side=='B') mp[symbol].netQuantity+=qty;
        else mp[symbol].netQuantity-=qty;

        mp[symbol].turnOver+=(qty*price);
    }

    for(auto[symbol,st]:mp){
        string output=symbol+" "+to_string(st.netQuantity)+" "+to_string(st.turnOver)+"\n";
        size_t sent=0;

        while(sent<output.size()){
            ssize_t w=write(1,output.data()+sent,output.size()-sent);
            sent+=w;
        }
    }

}