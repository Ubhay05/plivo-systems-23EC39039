#include <arpa/inet.h>
#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>

#define BUFFER_SIZE 4096

struct custom_packet {
    uint32_t current_seq;
    int is_parity;
    unsigned char payload[160];
} __attribute__((packed));

struct buffer_slot {
    bool valid = false;
    unsigned char payload[160];
};

buffer_slot jitter_buffer[BUFFER_SIZE];

int main() {
    int in_fd = socket(AF_INET, SOCK_DGRAM, 0);
    
    // 2ms timeout to keep polling the socket rapidly
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 2000; 
    setsockopt(in_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    int reuse = 1;
    setsockopt(in_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in in_addr{};
    in_addr.sin_family = AF_INET;
    in_addr.sin_port = htons(47002);
    in_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    
    if (bind(in_fd, (struct sockaddr *)&in_addr, sizeof(in_addr)) < 0) {
        return 1;
    }

    int out_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in player_addr{};
    player_addr.sin_family = AF_INET;
    player_addr.sin_port = htons(47020);
    player_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    custom_packet pkt;
    struct sockaddr_in from_addr{};
    socklen_t from_len = sizeof(from_addr);
    
    uint32_t next_expected_seq = 0;
    uint32_t highest_seq_seen = 0;
    unsigned char output_buf[164];
    bool buffer_primed = false;

    while (true) {
        ssize_t n = recvfrom(in_fd, &pkt, sizeof(pkt), 0, (struct sockaddr*)&from_addr, &from_len);
        
        if (n >= (ssize_t)sizeof(pkt)) {
            uint32_t seq = ntohl(pkt.current_seq);
            if (seq > highest_seq_seen) highest_seq_seen = seq;

            if (pkt.is_parity == 0) {
                int idx = seq % BUFFER_SIZE;
                std::memcpy(jitter_buffer[idx].payload, pkt.payload, 160);
                jitter_buffer[idx].valid = true;
            } else {
                int curr_idx = seq % BUFFER_SIZE;
                int prev_idx = (seq - 1) % BUFFER_SIZE;
                
                if (jitter_buffer[curr_idx].valid && !jitter_buffer[prev_idx].valid) {
                    for (int k = 0; k < 160; k++) {
                        jitter_buffer[prev_idx].payload[k] = jitter_buffer[curr_idx].payload[k] ^ pkt.payload[k];
                    }
                    jitter_buffer[prev_idx].valid = true;
                } else if (!jitter_buffer[curr_idx].valid && jitter_buffer[prev_idx].valid) {
                    for (int k = 0; k < 160; k++) {
                        jitter_buffer[curr_idx].payload[k] = jitter_buffer[prev_idx].payload[k] ^ pkt.payload[k];
                    }
                    jitter_buffer[curr_idx].valid = true;
                }
            }
        }

        // Give the buffer a 3-frame cushion headstart to absorb network jitter
        if (!buffer_primed) {
            if (highest_seq_seen >= 3) {
                buffer_primed = true;
            } else {
                continue; 
            }
        }

        while (true) {
            int out_idx = next_expected_seq % BUFFER_SIZE;
            
            // If the packet hasn't arrived yet, only skip it if the network stream has moved well past it
            if (!jitter_buffer[out_idx].valid && (highest_seq_seen < next_expected_seq + 3)) {
                break; 
            }

            uint32_t net_seq = htonl(next_expected_seq);
            std::memcpy(output_buf, &net_seq, 4);

            if (jitter_buffer[out_idx].valid) {
                std::memcpy(output_buf + 4, jitter_buffer[out_idx].payload, 160);
                jitter_buffer[out_idx].valid = false; // Reset slot
            } else {
                // CRITICAL FIX: Send a blank payload to keep the player aligned!
                std::memset(output_buf + 4, 0, 160);
            }
            
            sendto(out_fd, output_buf, 164, 0, (struct sockaddr *)&player_addr, sizeof(player_addr));
            next_expected_seq++;
        }
    }
    return 0;
}