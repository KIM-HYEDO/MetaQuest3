// Run on Linux with g++ -std=c++17 tests/discovery.cpp -o /tmp/quest-check && /tmp/quest-check
// Replace all socket operations so this test never sends data on the LAN.
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <cassert>
#include <cstring>
#include <deque>
#include <array>
#define DEST_IP ""
struct Response {sockaddr_in from; std::array<unsigned char,16> data;};
std::deque<Response> queue;
Response last{};
ssize_t test_send(int,const void* bytes,size_t count,int,const sockaddr* to,socklen_t){
    last.from=*reinterpret_cast<const sockaddr_in*>(to);
    if(count==16)memcpy(last.data.data(),bytes,16);
    else assert(last.from.sin_addr.s_addr!=INADDR_BROADCAST);
    return count;
}
ssize_t test_recv(int,void* bytes,size_t,int,sockaddr* from,socklen_t*){
    if(queue.empty())return -1;
    auto r=queue.front();queue.pop_front();
    memcpy(from,&r.from,sizeof(r.from));memcpy(bytes,r.data.data(),16);return 16;
}
#define socket(...) 100
#define setsockopt(...) ((void)allow,0)
#define close(...) ((void)0)
#define recvfrom test_recv
#define sendto test_send
#include "../discovery.h"
#undef socket
#undef setsockopt
#undef close
#undef recvfrom
#undef sendto
void offer(const char* ip,bool valid=true){
    Response r=last;inet_pton(AF_INET,ip,&r.from.sin_addr);
    memcpy(r.data.data(),"QPSOFFER",8);
    if(!valid)r.data[8]^=1;
    queue.push_back(r);
}
int main(){
    ReceiverLink s;
    s.poll(0);
    assert(!s.connected && last.from.sin_addr.s_addr==INADDR_BROADCAST);
    offer("192.0.2.4");offer("192.0.2.5");s.poll(.51);
    assert(!s.connected && s.ambiguous && !s.transmit("abc",3));
    s.poll(1.01);
    offer("192.0.2.4",false);offer("192.0.2.5");offer("192.0.2.5");
    s.poll(1.52);assert(s.connected && !strcmp(s.label,"192.0.2.5 : 17000"));
    assert(s.transmit("abc",3));
    s.poll(2.02);assert(last.from.sin_addr.s_addr==inet_addr("192.0.2.5"));
    offer("192.0.2.4");s.poll(2.05);
    s.poll(4.54);assert(!s.connected && last.from.sin_addr.s_addr==INADDR_BROADCAST);
    offer("192.0.2.8");s.poll(5.05);
    assert(s.connected && !strcmp(s.label,"192.0.2.8 : 17000"));
    puts("PASS: ambiguous, stale replies, duplicates, unicast, timeout, changed IP");
}
