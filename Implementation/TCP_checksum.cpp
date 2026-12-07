#include <bits/stdc++.h>
using namespace std;

struct DroneTelemetry {
    uint8_t droneId;
    uint16_t sequenceNumber;
    double altitude;   
    double speed;      
    uint8_t battery;
    double latitude;   
};

class DroneTelemetryParser {
    public:

    vector<uint8_t>buffer;

    uint64_t read(int& pos,const vector<uint8_t>&chunk,int n){
        uint64_t value=0;
        for(int i=0;i<n;i++){
            value|=((uint64_t)chunk[pos++])<<(8*i); // Casting to uint64_t before shifting is important
        }
        
        return value;
    }

    vector<DroneTelemetry> processBytes(const vector<uint8_t>& chunk) {
        vector<DroneTelemetry> ans;
        
        buffer.insert(buffer.end(),chunk.begin(),chunk.end());

        while(buffer.size()>=2){

            if(buffer[0]!=0xAA || buffer[1]!=0x55){
                buffer.erase(buffer.begin());
                continue;
            }

            if(buffer.size()<15) break;

            uint64_t val=0;
            for(size_t i=0;i<13;i++){
                val=(val+buffer[i])%65536;
            }

            int cpos=13;
            uint64_t expected=read(cpos,buffer,2);
            if(val!=expected){
                buffer.erase(buffer.begin());
                continue;
            }
            
            int pos=2;
            DroneTelemetry res;
            res.droneId=read(pos,buffer,1);
            res.sequenceNumber=read(pos,buffer,2);
            res.altitude=read(pos,buffer,2);
            res.speed=read(pos,buffer,2);
            res.battery=read(pos,buffer,1);
            res.latitude=read(pos,buffer,3);

            ans.push_back(res);

            buffer.erase(buffer.begin(),buffer.begin()+15);
            
        }
        
        return ans;
         
    }
};