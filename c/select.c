#include <arpa/inet.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

struct client_state {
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
    static const size_t clients_cap = 10000;
    int *clients = malloc(clients_cap * sizeof *clients);
    assert(clients != NULL);

    size_t sleep_front = 0;
    size_t sleep_back = 0;
    static const size_t sleep_cap = 10000;
    struct client_state *sleep_queue = malloc(sleep_cap * sizeof *sleep_queue);
    assert(sleep_queue != NULL);

    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(serverfd, &readfds);
    while (1) {
        struct timeval now;
        gettimeofday(&now, NULL);

        // check if server ready for accept() or clients read for read()
        fd_set temp_readfds = readfds;
        struct timeval timeout = { .tv_sec = 0, .tv_usec = 0, };
        if (select(FD_SETSIZE, &temp_readfds, NULL, NULL, &timeout) < 0) {
            perror("select()");
            return 1;
        }

        // handle server
        if (FD_ISSET(serverfd, &temp_readfds)) {
            int new_clientfd = accept(serverfd, NULL, NULL);
            if (new_clientfd < 0) {
                perror("accept()");
                return 1;
            } else {
                if (n_clients == clients_cap) {
                    fprintf(stderr, "Too many clients\n");
                    return 1;
                }
                if (new_clientfd >= FD_SETSIZE) {
                    fprintf(stderr, "fds too high for select()\n");
                    return 1;
                }
                FD_SET(new_clientfd, &readfds);
                // NOTE: could technically be zero
                clients[n_clients] = new_clientfd;
                n_clients += 1;
            }
        }

        // handle clients
        for (size_t i = 0; i < n_clients; i++) {
            int clientfd = clients[i];
            if (!FD_ISSET(clientfd, &temp_readfds)) {
                continue;
            }
            FD_CLR(clientfd, &readfds);
            struct client_state *client = &sleep_queue[sleep_back];
            ssize_t in = recv(clientfd, client->in_buffer, sizeof client->in_buffer, 0);
            if (in < 0) {
                perror("recv()");
                return 1;
            } else {
                client->fd = clientfd;
                client->in = in;
                client->sleep_since = now;

                // push back to sleep queue
                sleep_back += 1;
                if (sleep_back == sleep_front) {
                    fprintf(stderr, "Too many clients sleeping\n");
                    return 1;
                }
                if (sleep_back == sleep_cap) {
                    sleep_back = 0;
                }

                // swap and pop
                // NOTE: this skips the swapped-in client
                n_clients -= 1;
                clients[i] = clients[n_clients];
            }
        }

        // check sleeping clients
        while (sleep_front != sleep_back) {
            // peek front
            struct client_state *client = &sleep_queue[sleep_front];
            if (elapsed_us(&client->sleep_since, &now) < 100) {
                break;
            }

            // immediately handle sending because I am lazy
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

            // pop front from sleep queue
            sleep_front += 1;
            if (sleep_front == sleep_cap) {
                sleep_front = 0;
            }
        }
    }

    return 0;
}
