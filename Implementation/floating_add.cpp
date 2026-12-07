#include<bits/stdc++.h>
using namespace std;

string add(string s1,string s2){
    size_t p1=s1.find('.');
    size_t p2=s2.find('.');
    if(p1==string::npos){
        s1+='.';
        p1=s1.size()-1;
    }
    if(p2==string::npos){
        s2+='.';
        p2=s2.size()-1;
    }

    size_t after_dec1=s1.size()-p1-1;
    size_t after_dec2=s2.size()-p2-1;
    size_t common_dec=max(after_dec1,after_dec2);
    if(after_dec1<after_dec2) s1.append(common_dec-after_dec1,'0');
    else if(after_dec1>after_dec2) s2.append(common_dec-after_dec2,'0');

    size_t common_int = max(p1, p2);
    s1.insert(0, common_int - p1, '0');
    s2.insert(0, common_int - p2, '0');

    int i=s1.size()-1;
    int carry=0;
    string res;
    while(i>=0){
        if(s1[i]=='.'){
            res+='.';
            i--;
            continue;
        }
        int ans=(s1[i]-'0')+(s2[i]-'0')+carry;
        if(ans>9){
            res+=to_string(ans%10);
            carry=1;
        }
        else{
            res+=to_string(ans);
            carry=0;
        }
        i--;
    }
    if(carry) res+='1';

    
    reverse(res.begin(),res.end());
    if(res.back()=='.') res.pop_back();
    return res;

}

int main(){
    string s1="129";
    string s2="89.89990";
    cout<<add(s1,s2)<<endl;
}