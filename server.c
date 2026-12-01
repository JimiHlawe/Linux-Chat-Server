#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>
#include <signal.h>
#include <errno.h>

#define PATH "/tmp/chat.sock"
#define MAX_CLIENTS 10
#define SIZE 256

struct client {
    int fd;
    char name[SIZE];
};

struct client clients[MAX_CLIENTS];
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void stop(int sig)
{
    (void)sig;
    unlink(PATH);
    _exit(0);
}

// Read one line from a socket
int read_line(int fd, char *text, int size)
{
    int i = 0;
    char c;

    while (read(fd, &c, 1) == 1) {
        if (c == '\n') {
            text[i] = '\0';
            return 1;
        }

        if (i == size - 1)
            return 0;

        text[i++] = c;
    }

    return 0;
}

// Send to other clients
void broadcast(char *msg, struct client *sender)
{
    printf("%s", msg);
    fflush(stdout);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (&clients[i] != sender &&
            clients[i].fd >= 0 && clients[i].name[0]) {

            if (write(clients[i].fd, msg, strlen(msg)) < 0)
                perror("write");
        }
    }
}

void *handle_client(void *arg)
{
    struct client *c = arg;
    char text[SIZE];
    char msg[SIZE * 2 + 4];

    // First line is the username
    if (read_line(c->fd, text, SIZE) && text[0]) {

        pthread_mutex_lock(&lock);

        strcpy(c->name, text);

        snprintf(msg, sizeof(msg),
                 "%s joined the chat\n", c->name);

        broadcast(msg, c);

        pthread_mutex_unlock(&lock);

        // Read chat messages
        while (read_line(c->fd, text, SIZE)) {

            pthread_mutex_lock(&lock);

            snprintf(msg, sizeof(msg),
                     "%s: %s\n", c->name, text);

            broadcast(msg, c);

            pthread_mutex_unlock(&lock);
        }
    }

    // Client disconnected
    pthread_mutex_lock(&lock);

    close(c->fd);
    c->fd = -1;

    if (c->name[0]) {
        snprintf(msg, sizeof(msg),
                 "%s left the chat\n", c->name);

        broadcast(msg, c);
    }

    c->name[0] = '\0';

    pthread_mutex_unlock(&lock);

    return NULL;
}

int main(void)
{
    struct sockaddr_un addr = {0};
    pthread_t thread;
    pthread_attr_t attr;

    signal(SIGPIPE, SIG_IGN);

    int server = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server < 0) {
        perror("socket");
        return 1;
    }

    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, PATH);

    unlink(PATH);

    if (bind(server, (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {

        perror("bind");
        close(server);
        return 1;
    }

    signal(SIGINT, stop);
    signal(SIGTERM, stop);

    if (listen(server, MAX_CLIENTS) < 0) {
        perror("listen");
        close(server);
        unlink(PATH);
        return 1;
    }

    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i].fd = -1;

    // Create detached threads
    pthread_attr_init(&attr);

    pthread_attr_setdetachstate(
        &attr, PTHREAD_CREATE_DETACHED);

    printf("Chat server started\n");
    fflush(stdout);

    while (1) {

        int fd = accept(server, NULL, NULL);

        if (fd < 0) {
            if (errno == EINTR)
                continue;

            perror("accept");
            break;
        }

        pthread_mutex_lock(&lock);

        int i;

        for (i = 0; i < MAX_CLIENTS; i++) {

            if (clients[i].fd == -1) {

                clients[i].fd = fd;

                if (pthread_create(&thread, &attr,
                    handle_client, &clients[i]) != 0) {

                    close(fd);
                    clients[i].fd = -1;
                }

                break;
            }
        }

        // Server is full
        if (i == MAX_CLIENTS)
            close(fd);

        pthread_mutex_unlock(&lock);
    }

    pthread_attr_destroy(&attr);

    close(server);
    unlink(PATH);

    return 0;
}
