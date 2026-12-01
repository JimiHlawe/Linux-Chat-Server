#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>
#include <signal.h>

#define PATH "/tmp/chat.sock"
#define SIZE 256

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// Read one line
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

int send_line(int fd, char *text)
{
    if (write(fd, text, strlen(text)) < 0 ||
        write(fd, "\n", 1) < 0)

        return 0;

    return 1;
}

// Read keyboard input and send messages
void *send_messages(void *arg)
{
    int fd = *(int *)arg;
    char input[SIZE];

    while (1) {

        pthread_mutex_lock(&lock);

        printf("> ");
        fflush(stdout);

        pthread_mutex_unlock(&lock);

        if (!read_line(STDIN_FILENO, input, SIZE))
            break;

        if (strcmp(input, "/quit") == 0)
            break;

        if (!send_line(fd, input))
            break;
    }

    exit(0);
    return NULL;
}

int main(int argc, char *argv[])
{
    struct sockaddr_un addr = {0};
    pthread_t thread;
    char msg[SIZE * 2 + 4];

    if (argc != 2) {
        printf("Usage: ./client username\n");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0) {
        perror("socket");
        return 1;
    }

    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, PATH);

    if (connect(fd, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {

        perror("connect");
        close(fd);
        return 1;
    }

    // Send username
    if (!send_line(fd, argv[1])) {
        close(fd);
        return 1;
    }

    printf("Connected as %s\n", argv[1]);

    if (pthread_create(&thread, NULL,
        send_messages, &fd) != 0) {

        close(fd);
        return 1;
    }

    // Receive messages
    while (read_line(fd, msg, sizeof(msg))) {

        pthread_mutex_lock(&lock);

        printf("\n%s\n> ", msg);
        fflush(stdout);

        pthread_mutex_unlock(&lock);
    }

    pthread_mutex_lock(&lock);

    printf("\nServer disconnected\n");

    pthread_mutex_unlock(&lock);

    close(fd);

    return 0;
}
