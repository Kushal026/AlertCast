/*
 * AlertCast - Multi-Client LAN-Based Alert and Announcement System
 * Windows / MinGW-w64 / Winsock2
 *
 * TCP is a byte stream, so messages are terminated with '\n'.
 * The server sends each announcement separately to every connected client.
 */

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SERVER_PORT 5003
#define MAX_CLIENTS 50
#define NAME_SIZE 64
#define LINE_SIZE 2048
#define HISTORY_FILE "announcement_history.txt"

typedef struct {
    SOCKET socket_value;
    char name[NAME_SIZE];
    HANDLE thread_handle;
    int active;
} ClientSlot;

static ClientSlot clients[MAX_CLIENTS];
static CRITICAL_SECTION clients_lock;
static SOCKET listen_socket = INVALID_SOCKET;
static volatile LONG shutting_down = 0;

static int send_all(SOCKET sock, const char *data, int length)
{
    int sent_total = 0;
    while (sent_total < length) {
        int sent_now = send(sock, data + sent_total, length - sent_total, 0);
        if (sent_now == SOCKET_ERROR || sent_now == 0) {
            return 0;
        }
        sent_total += sent_now;
    }
    return 1;
}

/* Read one newline-terminated message, keeping TCP packet boundaries irrelevant. */
static int receive_line(SOCKET sock, char *buffer, int capacity)
{
    int used = 0;
    char ch;

    if (capacity < 2) return 0;

    while (used < capacity - 1) {
        int received = recv(sock, &ch, 1, 0);
        if (received <= 0) return 0;
        if (ch == '\n') break;
        if (ch != '\r') buffer[used++] = ch;
    }

    buffer[used] = '\0';
    return 1;
}

static DWORD WINAPI client_handler(LPVOID parameter)
{
    int index = (int)(intptr_t)parameter;
    SOCKET client_socket;
    char line[LINE_SIZE];

    EnterCriticalSection(&clients_lock);
    client_socket = clients[index].socket_value;
    LeaveCriticalSection(&clients_lock);

    /* The client only sends a QUIT control line; it cannot chat with other clients. */
    while (InterlockedCompareExchange(&shutting_down, 0, 0) == 0) {
        if (!receive_line(client_socket, line, (int)sizeof(line))) break;
        if (strcmp(line, "QUIT") == 0) break;
    }

    EnterCriticalSection(&clients_lock);
    if (clients[index].active) {
        printf("\n[DISCONNECTED] %s\n", clients[index].name);
        clients[index].active = 0;
        clients[index].socket_value = INVALID_SOCKET;
        clients[index].name[0] = '\0';
    }
    LeaveCriticalSection(&clients_lock);

    shutdown(client_socket, SD_BOTH);
    closesocket(client_socket);
    return 0;
}

static void print_clients(void)
{
    int count = 0;
    int i;

    EnterCriticalSection(&clients_lock);
    printf("\n--- Connected clients ---\n");
    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active) {
            printf("%2d. %s\n", ++count, clients[i].name);
        }
    }
    printf("Total: %d\n", count);
    LeaveCriticalSection(&clients_lock);
}

static int register_client(SOCKET client_socket, const char *name)
{
    int i;
    DWORD thread_id;
    HANDLE thread_handle;

    EnterCriticalSection(&clients_lock);
    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (!clients[i].active) {
            /* Reclaim a completed handler's Windows thread handle before reusing its slot. */
            if (clients[i].thread_handle != NULL) {
                if (WaitForSingleObject(clients[i].thread_handle, 0) == WAIT_OBJECT_0) {
                    CloseHandle(clients[i].thread_handle);
                    clients[i].thread_handle = NULL;
                } else {
                    continue;
                }
            }

            clients[i].socket_value = client_socket;
            strncpy(clients[i].name, name, NAME_SIZE - 1);
            clients[i].name[NAME_SIZE - 1] = '\0';
            clients[i].active = 1;

            thread_handle = CreateThread(NULL, 0, client_handler,
                                         (LPVOID)(intptr_t)i, 0, &thread_id);
            if (thread_handle == NULL) {
                clients[i].active = 0;
                clients[i].socket_value = INVALID_SOCKET;
                clients[i].name[0] = '\0';
                LeaveCriticalSection(&clients_lock);
                return 0;
            }
            clients[i].thread_handle = thread_handle;
            printf("\n[CONNECTED] %s\n", clients[i].name);
            LeaveCriticalSection(&clients_lock);
            return 1;
        }
    }
    LeaveCriticalSection(&clients_lock);
    return 0;
}

static DWORD WINAPI accept_clients(LPVOID unused)
{
    (void)unused;

    while (InterlockedCompareExchange(&shutting_down, 0, 0) == 0) {
        SOCKET client_socket = accept(listen_socket, NULL, NULL);
        char greeting[LINE_SIZE];
        char name[NAME_SIZE];

        if (client_socket == INVALID_SOCKET) {
            if (InterlockedCompareExchange(&shutting_down, 0, 0) != 0) break;
            printf("\n[WARNING] accept() failed: %d\n", WSAGetLastError());
            continue;
        }

        /* Do not let a peer that never sends its name block server shutdown. */
        {
            DWORD greeting_timeout_ms = 5000;
            DWORD blocking_mode = 0;
            setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO,
                       (const char *)&greeting_timeout_ms, sizeof(greeting_timeout_ms));
            if (!receive_line(client_socket, greeting, (int)sizeof(greeting)) ||
                strncmp(greeting, "NAME ", 5) != 0) {
                closesocket(client_socket);
                continue;
            }
            /* Normal client handlers should wait for disconnects without a timeout. */
            setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO,
                       (const char *)&blocking_mode, sizeof(blocking_mode));
        }

        strncpy(name, greeting + 5, NAME_SIZE - 1);
        name[NAME_SIZE - 1] = '\0';
        if (name[0] == '\0') {
            closesocket(client_socket);
            continue;
        }

        if (!register_client(client_socket, name)) {
            const char *full_message = "SERVER|ERROR|Server is full or could not create a handler.\n";
            send_all(client_socket, full_message, (int)strlen(full_message));
            shutdown(client_socket, SD_BOTH);
            closesocket(client_socket);
        } else {
            print_clients();
        }
    }
    return 0;
}

static void save_history(const char *priority, const char *message)
{
    FILE *file = fopen(HISTORY_FILE, "a");
    time_t now = time(NULL);
    struct tm *local_time_value;
    char time_text[32] = "unknown time";

    if (now != (time_t)-1) {
        local_time_value = localtime(&now);
        if (local_time_value != NULL) {
            strftime(time_text, sizeof(time_text), "%Y-%m-%d %H:%M:%S", local_time_value);
        }
    }

    if (file == NULL) {
        printf("[WARNING] Could not open %s for writing.\n", HISTORY_FILE);
        return;
    }
    fprintf(file, "[%s] %s: %s\n", time_text, priority, message);
    fclose(file);
}

static int broadcast_announcement(const char *priority, const char *message)
{
    char packet[LINE_SIZE + 128];
    int packet_length;
    int sent_count = 0;
    int i;

    packet_length = snprintf(packet, sizeof(packet), "ALERT|%s|%s\n", priority, message);
    if (packet_length < 0 || packet_length >= (int)sizeof(packet)) {
        printf("[ERROR] Announcement is too long; not sent.\n");
        return 0;
    }

    EnterCriticalSection(&clients_lock);
    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active) {
            if (send_all(clients[i].socket_value, packet, packet_length)) {
                ++sent_count;
            } else {
                /* Wake the handler; it will remove this client after recv() returns. */
                shutdown(clients[i].socket_value, SD_BOTH);
            }
        }
    }
    LeaveCriticalSection(&clients_lock);

    save_history(priority, message);
    printf("[SENT] %s announcement delivered to %d client(s).\n",
           priority, sent_count);
    return sent_count;
}

static void show_history(void)
{
    FILE *file = fopen(HISTORY_FILE, "r");
    char line[LINE_SIZE];

    printf("\n--- Announcement history ---\n");
    if (file == NULL) {
        printf("No history file yet. It will be created when the first announcement is sent.\n");
        return;
    }
    while (fgets(line, sizeof(line), file) != NULL) fputs(line, stdout);
    fclose(file);
}

static void close_all_clients(void)
{
    int i;

    EnterCriticalSection(&clients_lock);
    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active && clients[i].socket_value != INVALID_SOCKET) {
            shutdown(clients[i].socket_value, SD_BOTH);
        }
    }
    LeaveCriticalSection(&clients_lock);

    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].thread_handle != NULL) {
            WaitForSingleObject(clients[i].thread_handle, INFINITE);
            CloseHandle(clients[i].thread_handle);
            clients[i].thread_handle = NULL;
        }
    }
}

int main(void)
{
    WSADATA wsa_data;
    struct sockaddr_in server_address;
    HANDLE accept_thread;
    char input[LINE_SIZE];

    memset(clients, 0, sizeof(clients));
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        clients[i].socket_value = INVALID_SOCKET;
    }
    InitializeCriticalSection(&clients_lock);

    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("WSAStartup failed.\n");
        DeleteCriticalSection(&clients_lock);
        return 1;
    }

    listen_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_socket == INVALID_SOCKET) {
        printf("socket() failed: %d\n", WSAGetLastError());
        WSACleanup();
        DeleteCriticalSection(&clients_lock);
        return 1;
    }

    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_ANY);
    server_address.sin_port = htons(SERVER_PORT);

    if (bind(listen_socket, (struct sockaddr *)&server_address,
             sizeof(server_address)) == SOCKET_ERROR) {
        printf("bind() failed: %d\n", WSAGetLastError());
        closesocket(listen_socket);
        WSACleanup();
        DeleteCriticalSection(&clients_lock);
        return 1;
    }

    if (listen(listen_socket, SOMAXCONN) == SOCKET_ERROR) {
        printf("listen() failed: %d\n", WSAGetLastError());
        closesocket(listen_socket);
        WSACleanup();
        DeleteCriticalSection(&clients_lock);
        return 1;
    }

    printf("=============================================\n");
    printf(" AlertCast server started.\n");
    printf(" Listening on TCP port %d.\n", SERVER_PORT);
    printf(" Waiting for clients (maximum %d)...\n", MAX_CLIENTS);
    printf("=============================================\n");

    accept_thread = CreateThread(NULL, 0, accept_clients, NULL, 0, NULL);
    if (accept_thread == NULL) {
        printf("Could not create the client-accept thread.\n");
        closesocket(listen_socket);
        WSACleanup();
        DeleteCriticalSection(&clients_lock);
        return 1;
    }

    printf("\nCommands:\n");
    printf("  NORMAL: message\n  IMPORTANT: message\n  EMERGENCY: message\n");
    printf("  /clients  /history  /quit\n\n");

    while (InterlockedCompareExchange(&shutting_down, 0, 0) == 0) {
        char *message;

        printf("AlertCast> ");
        fflush(stdout);
        if (fgets(input, sizeof(input), stdin) == NULL) break;
        input[strcspn(input, "\r\n")] = '\0';

        if (strcmp(input, "/clients") == 0) {
            print_clients();
        } else if (strcmp(input, "/history") == 0) {
            show_history();
        } else if (strcmp(input, "/quit") == 0) {
            InterlockedExchange(&shutting_down, 1);
            break;
        } else if (strncmp(input, "NORMAL:", 7) == 0) {
            message = input + 7;
            while (*message == ' ') ++message;
            if (*message == '\0') printf("Please enter a message after NORMAL:.\n");
            else broadcast_announcement("NORMAL", message);
        } else if (strncmp(input, "IMPORTANT:", 10) == 0) {
            message = input + 10;
            while (*message == ' ') ++message;
            if (*message == '\0') printf("Please enter a message after IMPORTANT:.\n");
            else broadcast_announcement("IMPORTANT", message);
        } else if (strncmp(input, "EMERGENCY:", 10) == 0) {
            message = input + 10;
            while (*message == ' ') ++message;
            if (*message == '\0') printf("Please enter a message after EMERGENCY:.\n");
            else broadcast_announcement("EMERGENCY", message);
        } else if (input[0] != '\0') {
            printf("Unknown command. Use NORMAL:, IMPORTANT:, EMERGENCY:, /clients, /history or /quit.\n");
        }
    }

    printf("\nShutting down AlertCast...\n");
    InterlockedExchange(&shutting_down, 1);
    shutdown(listen_socket, SD_BOTH);
    closesocket(listen_socket);
    listen_socket = INVALID_SOCKET;
    WaitForSingleObject(accept_thread, INFINITE);
    CloseHandle(accept_thread);

    close_all_clients();
    DeleteCriticalSection(&clients_lock);
    WSACleanup();
    printf("AlertCast server stopped safely.\n");
    return 0;
}
