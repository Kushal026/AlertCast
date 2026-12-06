/*
 * AlertCast client - Windows / MinGW-w64 / Winsock2
 * Usage: client.exe <server-ip> <display-name>
 */

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SERVER_PORT 5003
#define LINE_SIZE 2300
#define NAME_SIZE 64

static SOCKET server_socket = INVALID_SOCKET;
static volatile LONG stop_receiver = 0;

static int send_all(SOCKET sock, const char *data, int length)
{
    int total = 0;
    while (total < length) {
        int n = send(sock, data + total, length - total, 0);
        if (n <= 0) return 0;
        total += n;
    }
    return 1;
}

static int receive_line(SOCKET sock, char *buffer, int capacity)
{
    int used = 0;
    char ch;

    if (capacity < 2) return 0;
    while (used < capacity - 1) {
        int n = recv(sock, &ch, 1, 0);
        if (n <= 0) return 0;
        if (ch == '\n') break;
        if (ch != '\r') buffer[used++] = ch;
    }
    buffer[used] = '\0';
    return 1;
}

static DWORD WINAPI receive_notifications(LPVOID unused)
{
    char line[LINE_SIZE];
    (void)unused;

    while (InterlockedCompareExchange(&stop_receiver, 0, 0) == 0) {
        char *first;
        char *second;

        if (!receive_line(server_socket, line, (int)sizeof(line))) break;

        first = strchr(line, '|');
        if (first != NULL) {
            *first = '\0';
            second = strchr(first + 1, '|');
            if (second != NULL) {
                *second = '\0';
                if (strcmp(line, "ALERT") == 0) {
                    printf("\n\n========== %s ALERT ==========\n%s\n",
                           first + 1, second + 1);
                    printf("====================================\n");
                    printf("Type /exit to disconnect.\n> ");
                    fflush(stdout);
                } else if (strcmp(line, "SERVER") == 0) {
                    printf("\n[SERVER] %s\n", second + 1);
                }
            }
        }
    }

    InterlockedExchange(&stop_receiver, 1);
    printf("\n[INFO] Server connection closed.\n");
    return 0;
}

int main(int argc, char *argv[])
{
    WSADATA wsa_data;
    struct sockaddr_in server_address;
    HANDLE receiver_thread;
    char greeting[NAME_SIZE + 16];
    char input[128];
    const char *server_ip;
    const char *display_name;

    if (argc != 3) {
        printf("Usage: %s <server-ip> <display-name>\n", argv[0]);
        printf("Example: %s 127.0.0.1 Student-PC-1\n", argv[0]);
        return 1;
    }

    server_ip = argv[1];
    display_name = argv[2];
    if (strlen(display_name) == 0 || strlen(display_name) >= NAME_SIZE ||
        strchr(display_name, '\n') != NULL || strchr(display_name, '\r') != NULL) {
        printf("Display name must contain 1 to %d characters.\n", NAME_SIZE - 1);
        return 1;
    }

    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("WSAStartup failed.\n");
        return 1;
    }

    server_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_socket == INVALID_SOCKET) {
        printf("socket() failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(SERVER_PORT);
    server_address.sin_addr.s_addr = inet_addr(server_ip);
    if (server_address.sin_addr.s_addr == INADDR_NONE) {
        printf("Invalid IPv4 address: %s\n", server_ip);
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    printf("Connecting to %s:%d...\n", server_ip, SERVER_PORT);
    if (connect(server_socket, (struct sockaddr *)&server_address,
                sizeof(server_address)) == SOCKET_ERROR) {
        printf("connect() failed: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    snprintf(greeting, sizeof(greeting), "NAME %s\n", display_name);
    if (!send_all(server_socket, greeting, (int)strlen(greeting))) {
        printf("Could not send display name to server.\n");
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    printf("Connected to AlertCast as %s.\n", display_name);
    printf("Waiting for announcements. Type /exit to disconnect.\n");

    receiver_thread = CreateThread(NULL, 0, receive_notifications, NULL, 0, NULL);
    if (receiver_thread == NULL) {
        printf("Could not create receiving thread.\n");
        shutdown(server_socket, SD_BOTH);
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    while (InterlockedCompareExchange(&stop_receiver, 0, 0) == 0) {
        printf("> ");
        fflush(stdout);
        if (fgets(input, sizeof(input), stdin) == NULL) break;
        input[strcspn(input, "\r\n")] = '\0';

        if (strcmp(input, "/exit") == 0) {
            const char *quit_message = "QUIT\n";
            send_all(server_socket, quit_message, (int)strlen(quit_message));
            break;
        }
        if (input[0] != '\0') {
            printf("This is a receive-only client. Use /exit to disconnect.\n");
        }
    }

    InterlockedExchange(&stop_receiver, 1);
    shutdown(server_socket, SD_BOTH);
    WaitForSingleObject(receiver_thread, 3000);
    CloseHandle(receiver_thread);
    closesocket(server_socket);
    WSACleanup();
    printf("Disconnected from AlertCast.\n");
    return 0;
}
