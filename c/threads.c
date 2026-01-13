#include <arpa/inet.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

void *handle_request(void *arg) {
    int clientfd = (int) arg;

    char in_buffer[512];
    ssize_t in = recv(clientfd, in_buffer, sizeof in_buffer, 0);
    if (in < 0) {
        perror("recv()");
        return NULL;
    }

    usleep(100);

    char out_buffer[1024];
    ssize_t out = snprintf(out_buffer, sizeof out_buffer, "HTTP/1.1 200 OK\n\n%.*s", (int) in, in_buffer);
    if (out < 0) {
        perror("snprintf()");
        return NULL;
    }

    if (send(clientfd, out_buffer, (size_t) out, 0) < 0) {
        perror("send()");
        return NULL;
    }

    if (close(clientfd) < 0) {
        perror("close()");
        return NULL;
    }

    return NULL;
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

    struct in_addr addr;
    if (inet_aton("127.0.0.1", &addr) < 0) {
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

    while (1) {
        int clientfd = accept(serverfd, NULL, NULL);
        if (clientfd < 0) {
            perror("accept()");
            return 1;
        }

        pthread_t thread;
        pthread_create(&thread, NULL, handle_request, (void*) clientfd);
    }

    return 0;
}
