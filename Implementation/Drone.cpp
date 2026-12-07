#include <bits/stdc++.h>
using namespace std;

struct DroneTelemetry {
    uint16_t droneId;
    uint64_t timestamp;
    double latitude;
    double longitude;
    double altitude;
    double speed;
    double heading;
    uint8_t battery;
    string model;
};

struct ReceiverStats {
    uint64_t bytesReceived=0;
    uint64_t packetsReceived=0;
    uint64_t validPackets=0;
    uint64_t corruptPackets=0;
    uint64_t duplicatePackets=0;
    uint64_t lastReceiveTimeNs=0;
};

struct DroneStats {
    uint64_t packetsReceived=0;
    uint64_t duplicatePackets=0;
    uint64_t messagesCompleted=0;
};

struct PendingMessage {
    uint16_t fragmentCount=0;
    int receivedCount=0;

    vector<vector<uint8_t>> fragments;
    vector<bool> received;
};

class DroneTelemetryParser {
public:

    map<uint16_t,vector<uint8_t>> buffers;

    map<uint16_t,ReceiverStats> receiverStats;
    map<uint16_t,DroneStats> droneStats;

    set<tuple<uint16_t,uint32_t,uint16_t>> seenFragments;

    map<pair<uint16_t,uint32_t>,PendingMessage> pending;

    map<uint16_t,DroneTelemetry> latestTelemetry;


    uint64_t read(int& pos,const vector<uint8_t>& data,int n){
        uint64_t value=0;
        for(int i=0;i<n;i++){
            value|=((uint64_t)data[pos++])<<(8*i);
        }
        return value;
    }


    uint16_t checksum(const vector<uint8_t>& data,int start,int len){
        uint32_t sum=0;
        for(int i=start;i<start+len;i++){
            sum+=data[i];
        }
        return sum%65536;
    }


    optional<DroneTelemetry> decodeTelemetry(uint16_t droneId,const vector<uint8_t>& message){

        /*
            Complete telemetry payload:

            timestamp       8 bytes
            latitude        4 bytes
            longitude       4 bytes
            altitude        4 bytes
            speed           2 bytes
            heading         2 bytes
            battery         1 byte
            model          16 bytes

            Total = 41 bytes
        */

        if(message.size()<41) return nullopt;

        int pos=0;

        DroneTelemetry res;

        res.droneId=droneId;

        res.timestamp=read(pos,message,8);

        int32_t latitudeRaw=(int32_t)read(pos,message,4);
        int32_t longitudeRaw=(int32_t)read(pos,message,4);

        int32_t altitudeRaw=(int32_t)read(pos,message,4);

        uint16_t speedRaw=read(pos,message,2);
        uint16_t headingRaw=read(pos,message,2);

        res.battery=read(pos,message,1);

        res.latitude=latitudeRaw/1e7;
        res.longitude=longitudeRaw/1e7;

        res.altitude=altitudeRaw/100.0;
        res.speed=speedRaw/100.0;
        res.heading=headingRaw/100.0;


        string model;

        for(int i=0;i<16;i++){
            char c=(char)message[pos++];
            if(c=='\0') break;
            model+=c;
        }
        res.model=model;

        return res;
    }


    vector<DroneTelemetry> onData(uint16_t receiverId,uint64_t receiveTimeNs,const vector<uint8_t>& chunk){

        vector<DroneTelemetry> ans;

        receiverStats[receiverId].bytesReceived+=chunk.size();
        receiverStats[receiverId].lastReceiveTimeNs=receiveTimeNs;


        // Every receiver needs its own stream buffer.
        vector<uint8_t>& buffer=buffers[receiverId];
        
        buffer.insert(buffer.end(),chunk.begin(),chunk.end());

        while(buffer.size()>=2){

            // =================================================
            // 1. Find packet beginning AA 55
            // =================================================

            if(buffer[0]!=0xAA || buffer[1]!=0x55){
                buffer.erase(buffer.begin());
                continue;
            }

            // =================================================
            // 2. Need full fixed header first
            // =================================================

            if(buffer.size()<15) break;

            // =================================================
            // 3. Decode packet header
            // =================================================

            int pos=2;

            uint8_t version=read(pos,buffer,1);
            uint16_t droneId=read(pos,buffer,2);
            uint32_t messageId=read(pos,buffer,4);
            uint16_t fragmentIndex=read(pos,buffer,2);
            uint16_t fragmentCount=read(pos,buffer,2);
            uint16_t payloadLength=read(pos,buffer,2);

            /*
                At this point: pos = 15 because:

                magic          2
                version        1
                droneId        2
                messageId      4
                fragmentIndex  2
                fragmentCount  2
                payloadLength  2
                              ----
                               15
            */


            // =================================================
            // 4. Validate header
            // =================================================

            if(version!=1){
                buffer.erase(buffer.begin());
                continue;
            }

            if(fragmentCount==0 || fragmentIndex>=fragmentCount){
                buffer.erase(buffer.begin());
                continue;
            }

            if(payloadLength>4096){
                buffer.erase(buffer.begin());
                continue;
            }


            // =================================================
            // 5. Calculate complete packet size
            // =================================================

            int packetSize=15+payloadLength+2;

            // Packet is incomplete.
            if(buffer.size()<packetSize) break;


            receiverStats[receiverId].packetsReceived++;

            // =================================================
            // 6. Verify checksum
            // =================================================

            uint16_t calculatedChecksum=checksum(buffer,0,15+payloadLength);
            int checksumPos=15+payloadLength;
            uint16_t receivedChecksum=read(checksumPos,buffer,2);

            if(calculatedChecksum!=receivedChecksum){
                receiverStats[receiverId].corruptPackets++;
                /*
                    We don't trust this packet.
                    Remove only ONE byte.
                    Why?
                    Because AA 55 may appear shortly afterwards
                    and we want to resynchronize.
                */
                buffer.erase(buffer.begin());
                continue;
            }


            receiverStats[receiverId].validPackets++;


            // =================================================
            // 7. Extract payload
            // =================================================

            vector<uint8_t> payload;

            for(int i=0;i<payloadLength;i++){
                payload.push_back(buffer[15+i]);
            }


            // =================================================
            // 8. Duplicate detection
            // =================================================

            auto fragmentKey=make_tuple(droneId,messageId,fragmentIndex);


            if(seenFragments.count(fragmentKey)){
                receiverStats[receiverId].duplicatePackets++;
                droneStats[droneId].duplicatePackets++;
                // Remove complete packet from stream.
                buffer.erase(buffer.begin(),buffer.begin()+packetSize);
                continue;
            }


            seenFragments.insert(fragmentKey);

            droneStats[droneId].packetsReceived++;


            // =================================================
            // 9. Find/create pending message
            // =================================================

            auto messageKey=make_pair(droneId,messageId);


            if(!pending.count(messageKey)){

                PendingMessage temp;
                temp.fragmentCount=fragmentCount;
                temp.fragments.resize(fragmentCount);
                temp.received.resize(fragmentCount,false);
                pending[messageKey]=temp;
            }


            PendingMessage& msg=pending[messageKey];


            // =================================================
            // 10. Check consistency
            // =================================================

            if(msg.fragmentCount!=fragmentCount){
                pending.erase(messageKey);
                buffer.erase(buffer.begin(),buffer.begin()+packetSize);
                continue;
            }


            // =================================================
            // 11. Store fragment
            // =================================================

            if(!msg.received[fragmentIndex]){
                msg.fragments[fragmentIndex]=payload;
                msg.received[fragmentIndex]=true;
                msg.receivedCount++;
            }


            // =================================================
            // 12. Complete message available?
            // =================================================

            if(msg.receivedCount==msg.fragmentCount){

                vector<uint8_t> completeMessage;

                for(int i=0;i<msg.fragmentCount;i++){
                    for(uint8_t byte:msg.fragments[i]){
                        completeMessage.push_back(byte);
                    }
                }


                // =============================================
                // 13. Decode telemetry
                // =============================================

                auto telemetry=decodeTelemetry(droneId,completeMessage);


                if(telemetry.has_value()){

                    DroneTelemetry res=telemetry.value();
                    latestTelemetry[droneId]=res;
                    droneStats[droneId].messagesCompleted++;
                    ans.push_back(res);
                }


                // Message is finished.
                pending.erase(messageKey);
            }


            // =================================================
            // 14. Remove complete packet from receiver buffer
            // =================================================

            buffer.erase(buffer.begin(),buffer.begin()+packetSize);
        }

        return ans;
    }
};