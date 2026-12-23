#pragma once

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <cstdio>

// Only a short probe is broadcast. Pose packets always go to a unicast peer.
struct ReceiverLink {
    int fd=-1;
    sockaddr_in peer{}, candidate{};
    bool connected=false, ambiguous=false, collecting=false;
    double nextProbe=0, decideAt=0, lastReply=0;
    unsigned char probe[16]{};
    char label[48]="SEARCHING FOR PC";

    ~ReceiverLink(){ if(fd>=0)close(fd); }

    void reset(double now){
        if(fd>=0)close(fd);
        fd=-1;
        connected=ambiguous=collecting=false;
        peer={}; candidate={};
        nextProbe=now;
        strcpy(label,"SEARCHING FOR PC");
    }

    void selectPeer(sockaddr_in address,double now){
        peer=address;
        connected=true;
        lastReply=now;
        char ip[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET,&peer.sin_addr,ip,sizeof(ip));
        snprintf(label,sizeof(label),"%s : 17000",ip);
    }

    void poll(double now){
        if(connected && !DEST_IP[0] && now-lastReply>=3.0)reset(now);
        if(fd<0){
            if(now<nextProbe)return;
            fd=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK,0);
            if(fd<0){nextProbe=now+1;return;}
            if(DEST_IP[0]){
                sockaddr_in fixed{};
                fixed.sin_family=AF_INET;
                fixed.sin_port=htons(17000);
                if(inet_pton(AF_INET,DEST_IP,&fixed.sin_addr)==1)selectPeer(fixed,now);
                return;
            }
            int allow=1;
            if(setsockopt(fd,SOL_SOCKET,SO_BROADCAST,&allow,sizeof(allow))<0){
                reset(now+1);return;
            }
        }
        if(DEST_IP[0])return;
        // Bound the work per XR frame, even with unrelated traffic.
        for(int i=0;i<16;i++){
            unsigned char reply[17];
            sockaddr_in src{};
            socklen_t len=sizeof(src);
            auto n=recvfrom(fd,reply,sizeof(reply),MSG_DONTWAIT,(sockaddr*)&src,&len);
            if(n<0)break;
            if(n!=16 || src.sin_port!=htons(17000) || !src.sin_addr.s_addr ||
               IN_MULTICAST(ntohl(src.sin_addr.s_addr)) || src.sin_addr.s_addr==INADDR_BROADCAST ||
               memcmp(reply,"QPSOFFER",8) || memcmp(reply+8,probe+8,8))continue;
            if(connected){
                if(peer.sin_addr.s_addr==src.sin_addr.s_addr)lastReply=now;
            }else if(collecting){
                if(candidate.sin_addr.s_addr && candidate.sin_addr.s_addr!=src.sin_addr.s_addr)
                    ambiguous=true;
                else candidate=src;
            }
        }
        if(collecting && now>=decideAt){
            collecting=false;
            if(ambiguous)strcpy(label,"MULTIPLE PCS / KEEP ONE RECEIVER");
            else if(candidate.sin_addr.s_addr){
                int allow=0;
                if(setsockopt(fd,SOL_SOCKET,SO_BROADCAST,&allow,sizeof(allow))<0){
                    reset(now+1);return;
                }
                selectPeer(candidate,now);
            }else strcpy(label,"SEARCHING FOR PC");
        }
        if(now<nextProbe)return;
        sockaddr_in dst=peer;
        if(!connected){
            dst.sin_family=AF_INET;
            dst.sin_port=htons(17000);
            dst.sin_addr.s_addr=INADDR_BROADCAST;
            candidate={};
            ambiguous=false;
            collecting=true;
            decideAt=now+0.5;
        }
        memcpy(probe,"QPSFIND1",8);
        arc4random_buf(probe+8,8);
        if(sendto(fd,probe,sizeof(probe),MSG_DONTWAIT,(sockaddr*)&dst,sizeof(dst))<0){
            reset(now+1);return;
        }
        nextProbe=now+1;
    }

    bool transmit(const void* data,size_t size){
        return connected && sendto(fd,data,size,MSG_DONTWAIT,(sockaddr*)&peer,sizeof(peer))==ssize_t(size);
    }
};
