#include <arpa/inet.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

enum client_step {
    RECEIVING,
    SLEEPING,
    SENDING,
};

struct client_state {
    enum client_step step;
    int fd;
    ssize_t in;
    char in_buffer[512];
    struct timeval sleep_since;
};

int64_t elapsed_us(struct timeval *start, struct timeval *end) {
    return (end->tv_sec - start->tv_sec) * 1000000 + (end->tv_usec - start->tv_usec);
}

int main(void) {
    int serverfd = socket(AF_INET, SOCK_STREAM, 0);
    if (serverfd < 0) {
        perror("socket");
        return 1;
    }

    if (setsockopt(serverfd, SOL_SOCKET, SO_REUSEPORT, (int[1]){1}, sizeof(int)) < 0) {
        perror("setsockopt()");
        return 1;
    }

    int flags = fcntl(serverfd, F_GETFL);
    if (flags < 0) {
        perror("fcntl(F_GETFL)");
        return 1;
    }

    if (fcntl(serverfd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl(F_SETFL)");
        return 1;
    }

    struct in_addr addr;
    if (inet_aton("127.0.0.1", &addr) != 1) {
        perror("inet_aton()");
        return 1;
    }

    struct sockaddr_in sockaddr = {
        .sin_family = AF_INET,
        .sin_addr = addr,
        .sin_port = htons(8080),
    };

    if (bind(serverfd, (const struct sockaddr *) &sockaddr, sizeof sockaddr) < 0) {
        perror("bind()");
        return 1;
    }

    if (listen(serverfd, 1) < 0) {
        perror("listen()");
        return 1;
    }

    size_t n_clients = 0;
    struct client_state clients[1000];

    while (1) {
        struct timeval now;
        gettimeofday(&now, NULL);

        int new_clientfd = accept(serverfd, NULL, NULL);
        if (new_clientfd < 0) {
            if (errno != EAGAIN) {
                perror("accept()");
                return 1;
            }
        } else {
            if (n_clients == (sizeof clients) / (sizeof *clients)) {
                fprintf(stderr, "Too many clients\n");
                return 1;
            }
            // NOTE: could technically be zero
            clients[n_clients] = (struct client_state) {
                .step = RECEIVING,
                .fd = new_clientfd,
            };
            n_clients += 1;
        }

        for (size_t i = 0; i < n_clients; i++) {
            struct client_state *client = &clients[i];
            switch (client->step) {
                case RECEIVING: {
                    ssize_t in = recv(client->fd, client->in_buffer, sizeof client->in_buffer, MSG_DONTWAIT);
                    if (in < 0) {
                        if (errno != EAGAIN) {
                            perror("recv()");
                            return 1;
                        }
                    } else {
                        client->in = in;
                        client->sleep_since = now;
                        client->step = SLEEPING;
                    }
                    break;
                }
                case SLEEPING:
                    if (elapsed_us(&client->sleep_since, &now) < 100) {
                        continue;
                    }
                    client->step = SENDING;
                    break;
                case SENDING: {
                    char out_buffer[1024];
                    ssize_t out = snprintf(out_buffer, sizeof out_buffer, "HTTP/1.1 200 OK\n\n%.*s", (int) client->in, client->in_buffer);
                    if (out < 0) {
                        perror("snprintf()");
                        return 1;
                    }

                    if (send(client->fd, out_buffer, (size_t) out, 0) < 0) {
                        perror("send()");
                        return 1;
                    }

                    if (close(client->fd) < 0) {
                        perror("close()");
                        return 1;
                    }

                    // swap and pop
                    // NOTE: this skips the swapped-in client
                    n_clients -= 1;
                    if (client != &clients[n_clients]) {
                        memcpy(client, &clients[n_clients], sizeof clients[0]);
                    }

                    break;
                }
            }
        }
    }

    return 0;
}
