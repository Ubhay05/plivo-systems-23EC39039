#include <arpa/inet.h>
#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>

struct custom_packet {
    uint32_t current_seq;
    int is_parity;
    unsigned char payload[160];
} __attribute__((packed));

int main() {
    int in_fd = socket(AF_INET, SOCK_DGRAM, 0);
    
    int reuse = 1;
    setsockopt(in_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in in_addr{};
    in_addr.sin_family = AF_INET;
    in_addr.sin_port = htons(47010);
    in_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    
    if (bind(in_fd, (struct sockaddr *)&in_addr, sizeof(in_addr)) < 0) {
        std::perror("bind 47010");
        return 1;
    }

    int out_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in relay{};
    relay.sin_family = AF_INET;
    relay.sin_port = htons(47001);
    relay.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    unsigned char incoming_buf[2048];
    unsigned char prev_payload[160];
    bool has_pending_parity = false;

    while (true) {
        ssize_t n = recvfrom(in_fd, incoming_buf, sizeof(incoming_buf), 0, nullptr, nullptr);
        if (n < 164) continue;

        uint32_t network_seq;
        std::memcpy(&network_seq, incoming_buf, 4);
        uint32_t h_seq = ntohl(network_seq);
        
        custom_packet pkt{};
        pkt.current_seq = network_seq;
        pkt.is_parity = 0;
        std::memcpy(pkt.payload, incoming_buf + 4, 160);
        sendto(out_fd, &pkt, sizeof(pkt), 0, (struct sockaddr *)&relay, sizeof(relay));

        if (!has_pending_parity) {
            std::memcpy(prev_payload, incoming_buf + 4, 160);
            has_pending_parity = true;
        } else {
            custom_packet parity_pkt{};
            parity_pkt.current_seq = htonl(h_seq); 
            parity_pkt.is_parity = 1;
            
            for (int k = 0; k < 160; k++) {
                parity_pkt.payload[k] = incoming_buf[4 + k] ^ prev_payload[k];
            }
            sendto(out_fd, &parity_pkt, sizeof(parity_pkt), 0, (struct sockaddr *)&relay, sizeof(relay));
            has_pending_parity = false;
        }
    }
    return 0;
}