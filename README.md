# AlertCast: A Multi-Client LAN-Based Alert and Announcement System

## 1. Project introduction

**AlertCast** is a small, centralized announcement system written in C using TCP sockets and Windows Winsock2. An administrator runs one server and sends an announcement. Every connected student/client computer receives the same announcement.

AlertCast is a **one-way notification system**, not a chat application. Clients can receive announcements and send only a small control message when they disconnect.

Example uses include college announcements, computer-lab instructions, examination notices, office announcements, and emergency alerts on a private local network.

## 2. Problem statement

In a college laboratory or office, an administrator may need to notify many computers at once. Telling each person individually takes time and may cause some people to miss an important instruction. AlertCast provides one central place to publish a message to all currently connected clients.

## 3. Project objectives

- Build a client-server application in standard C.
- Practise TCP socket programming with Winsock2.
- Support multiple simultaneous clients.
- Deliver NORMAL, IMPORTANT, and EMERGENCY announcements.
- Maintain a simple text-file history.
- Demonstrate threads, synchronization, and safe disconnection.

## 4. Main features

### Administrator/server
- Listens on TCP port **5003**.
- Accepts up to **50** active clients.
- Displays client names and connection/disconnection events.
- Supports `/clients`, `/history`, and `/quit`.
- Broadcasts messages entered with `NORMAL:`, `IMPORTANT:`, or `EMERGENCY:`.
- Reports how many client sockets accepted the complete send operation.
- Appends each announcement to `announcement_history.txt`.

### Student/client
- Connects using a server IPv4 address and a display name.
- Runs a receiving thread so notifications can appear while the terminal is waiting for input.
- Shows the priority label clearly.
- Supports `/exit`.
- Does not provide chat or client-to-client communication.

## 5. Technologies used

| Component | Technology |
|---|---|
| Programming language | C (C11) |
| Networking | TCP sockets |
| Windows socket API | Winsock2 (`ws2_32`) |
| Threads | Windows `CreateThread()` |
| Synchronization | Windows Critical Section |
| Compiler | MinGW-w64 GCC via MSYS2 UCRT64 |
| Operating system | Windows 10/11 |
| History | Plain text file |

No database, internet service, third-party networking framework, or extra hardware is required.

## 6. System architecture

```text
                    ADMINISTRATOR COMPUTER
                 +-----------------------------+
                 |        AlertCast Server     |
                 |                             |
                 | Admin console               |
                 | Accept-client thread        |
                 | Client handler threads      |
                 | Shared client list + lock   |
                 | announcement_history.txt   |
                 +--------------+--------------+
                                |
                       TCP / port 5003
                 +--------------+--------------+
                 |              |              |
             Client 1        Client 2       Client N
           receiving       receiving       receiving
             thread          thread          thread
```

The server has one thread dedicated to accepting new connections and one handler thread for each connected client. The administrator's main thread reads commands and sends announcements.

## 7. How TCP client-server communication works

1. The server calls `WSAStartup()` to initialise Winsock.
2. It creates a TCP socket with `socket()`.
3. It assigns port 5003 using `bind()`.
4. It starts listening using `listen()`.
5. A client creates its own socket and calls `connect()` with the server's IP address and port.
6. The client sends its display name as a line beginning with `NAME `.
7. The server accepts the connection and starts a handler thread.
8. The server sends announcement data using `send()`. The client receives it using `recv()`.
9. The client sends `QUIT` only when `/exit` is selected.

### Why newline framing is used

TCP is a byte stream. It does not preserve the boundaries of individual `send()` calls. A receiver might get part of a message or several messages together. AlertCast ends each protocol message with a newline (`\n`) and reads until that newline. This makes the simple text protocol easy to follow.

### How broadcasting works

TCP does **not** provide a direct broadcast operation for a group of connected TCP clients. AlertCast achieves broadcasting by looping through the active client list and sending the same newline-terminated announcement separately over each client's TCP connection.

The server's sent count means the complete message was accepted by each socket's `send()` calls. It is not an application-level acknowledgement that a person read the message.

## 8. Multi-client handling and synchronization

- The accept thread waits for new connections using `accept()`.
- Each accepted client gets a slot in a fixed-size array and a dedicated handler thread.
- Each handler watches its client's socket for a `QUIT` line or connection closure.
- The client list is shared by the accept thread, administrator thread, and handler threads.
- A Windows **Critical Section** protects changes and reads of the shared client list.
- The client has its own receiving thread, so incoming notifications can be printed while the main thread waits for `/exit`.
- When a client disconnects, its handler marks the slot inactive and closes the socket.
- On `/quit`, the server stops accepting connections, shuts down active sockets, waits for handler threads, and cleans up Winsock.

## 9. Priority-based announcements

Enter one of these prefixes in the server terminal:

```text
NORMAL: Lab session begins at 10:00 AM.
IMPORTANT: Submit your assignments before 4 PM.
EMERGENCY: The laboratory is closing. Please save your work.
```

The prefix is sent as a priority field. Each client displays the priority prominently. The program does not implement different delivery guarantees for different priorities; the labels help users recognise urgency.

## 10. Folder structure

```text
AlertCast - A Multi-Client LAN-Based Alert and Announcement System/
├── server.c
├── client.c
├── README.md
├── compile_server.bat
├── compile_client.bat
├── run_server.bat
├── run_client_localhost.bat
├── announcement_history.txt
└── .gitignore
```

The history file is included empty in the project and is also created automatically when the first announcement is recorded.

## 11. Install MSYS2 and MinGW-w64

1. Download and install MSYS2 from [https://www.msys2.org/](https://www.msys2.org/).
2. Open **MSYS2 UCRT64** from the Start menu. Do not use the plain MSYS terminal for this project.
3. Update the package database and installed packages:

   ```bash
   pacman -Syu
   ```

   If MSYS2 asks you to close the terminal, close it, reopen **MSYS2 UCRT64**, and run the update command again if requested.

4. Install the UCRT64 GCC toolchain:

   ```bash
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc
   ```

5. Confirm GCC is available:

   ```bash
   gcc --version
   ```

6. In VS Code or Antigravity, open a terminal configured to use the MSYS2 UCRT64 environment, or add `C:\msys64\ucrt64\bin` to the Windows PATH and open a new terminal. Confirm that `gcc --version` works.

## 12. Compilation

Open a terminal in the project folder. Run the exact commands:

```bash
gcc server.c -o server.exe -Wall -Wextra -std=c11 -lws2_32
gcc client.c -o client.exe -Wall -Wextra -std=c11 -lws2_32
```

Or double-click/run the batch files:

```bat
compile_server.bat
compile_client.bat
```

The two programs are separate executables. Compile both before starting the demonstration.

## 13. Execution

Start the server:

```powershell
.\server.exe
```

Start a client using:

```powershell
.\client.exe 127.0.0.1 Student-PC-1
```

The IP address `127.0.0.1` means this same computer (localhost). The client command-line arguments are:

```text
client.exe <server-ip> <display-name>
```

`run_server.bat` starts the server. `run_client_localhost.bat` starts a localhost client named `Student-PC-1`.

## 14. Five-minute demonstration (three terminals)

First compile both executables. Then open three terminals in the project directory.

### Step 1 — Start the server (Terminal 1)

```powershell
.\server.exe
```

Expected startup messages include:
- AlertCast server started.
- Listening on TCP port 5003.
- Waiting for clients.

### Step 2 — Connect the first client (Terminal 2)

```powershell
.\client.exe 127.0.0.1 Student-PC-1
```

### Step 3 — Connect the second client (Terminal 3)

```powershell
.\client.exe 127.0.0.1 Student-PC-2
```

The server terminal displays both client names.

### Step 4 — Send a NORMAL notification (Terminal 1)

```text
NORMAL: Lab session begins at 10:00 AM.
```

Both clients should display the announcement with the NORMAL priority.

### Step 5 — Send an IMPORTANT notification

```text
IMPORTANT: Assignment submission deadline is 4 PM.
```

Both clients should display IMPORTANT.

### Step 6 — Send an EMERGENCY notification

```text
EMERGENCY: Please save your work. The laboratory is closing.
```

Both clients should display EMERGENCY.

### Step 7 — Show client management and history

In Terminal 1, enter:

```text
/clients
/history
```

The first command lists active clients. The second prints the saved announcements.

### Step 8 — Disconnect one client

In Terminal 3, enter:

```text
/exit
```

The server should print a disconnection event and update its client list. Run `/clients` again to see the remaining client.

### Step 9 — Shut down

In Terminal 1, enter:

```text
/quit
```

The server shuts down its client sockets and exits.

## 15. Optional two-computer LAN demonstration

Both Windows computers must be connected to the same private Wi-Fi or wired LAN. No public internet, router port forwarding, or public server exposure is needed.

### On the server computer

1. Run `ipconfig` in Command Prompt.
2. Find the active Wi-Fi or Ethernet adapter.
3. Note its **IPv4 Address**, for example `192.168.1.10`.
4. Start `server.exe`.

### Allow the port through Windows Defender Firewall

On the server computer, open **Windows Defender Firewall with Advanced Security** → **Inbound Rules** → **New Rule**:

1. Select **Port**.
2. Select **TCP** and enter local port `5003`.
3. Select **Allow the connection**.
4. Apply the rule to **Private** networks only.
5. Give it a name such as `AlertCast TCP 5003`.

Only create this rule on a trusted private network. Do not enable it for Public networks.

### On the client computer

Open a terminal in the project folder and run (replace the example IP with the server computer's actual IPv4 address):

```powershell
.\client.exe 192.168.1.10 Student-PC-1
```

The client connects to the server on TCP port 5003. If it cannot connect, check that both computers are on the same LAN, the server is running, the IP is correct, and the private firewall rule is enabled.

## 16. Advantages

- Simple centralised announcements.
- Multiple clients receive the same notification.
- TCP provides reliable, ordered byte-stream delivery while a connection remains healthy.
- No database or internet connection is needed.
- Text history is easy to inspect.
- The project demonstrates sockets, threads, and synchronization.

## 17. Limitations

- Windows-only implementation because it uses Winsock2 and Windows threads.
- Maximum of 50 simultaneous client slots.
- Plain-text messages are not encrypted.
- No login or administrator authentication.
- A client must already be connected to receive a live announcement.
- No delivery/read receipt; the server counts successful socket sends, not confirmed display or reading.
- The server uses a simple line-based protocol and is intended for a trusted LAN classroom demonstration, not an exposed production service.
- The administrator enters one announcement per console line.

## 18. Future enhancements

- Add administrator authentication.
- Add optional acknowledgement messages from clients.
- Add a graphical user interface.
- Add message categories or scheduled announcements.
- Add configurable server port and client capacity.
- Add a searchable/exportable history viewer.
- Add a cross-platform POSIX sockets version as a separate project.

## 19. Conclusion

AlertCast demonstrates how a C TCP server can accept multiple Windows clients and distribute central announcements. It uses Winsock2 for networking, Windows threads for concurrency, a Critical Section for shared client-list protection, and a text file for history. It is a compact project suitable for learning and demonstrating basic client-server networking concepts.

## 20. Viva questions and short answers

1. **What is socket programming?**  
   Socket programming is a way for programs to communicate over a network using sockets as communication endpoints.

2. **What is TCP?**  
   TCP is a connection-oriented transport protocol that provides reliable, ordered delivery of a byte stream.

3. **Difference between TCP and UDP?**  
   TCP establishes a connection and provides reliable ordered delivery. UDP sends independent datagrams without guaranteeing delivery or order.

4. **What is a server?**  
   A server is a program that waits for client connections or requests and provides a service.

5. **What is a client?**  
   A client is a program that connects to a server to use its service.

6. **What is a socket?**  
   A socket is a software endpoint used to send and receive data over a network.

7. **What is the purpose of `WSAStartup()`?**  
   It initialises the Winsock library before a Windows program uses socket functions.

8. **What is the purpose of `bind()`?**  
   It assigns a local IP address and port to a socket.

9. **What is `listen()`?**  
   It marks a TCP socket as a listening socket that can queue incoming connection requests.

10. **What is `accept()`?**  
    It accepts a pending connection and returns a new socket for communicating with that client.

11. **What is `connect()`?**  
    It asks a client socket to establish a connection to a server address and port.

12. **What are `send()` and `recv()`?**  
    `send()` transmits bytes through a socket and `recv()` receives bytes from a socket.

13. **How does the server handle multiple clients?**  
    It has an accept thread and creates a separate handler thread for each connected client.

14. **Why are threads used?**  
    Threads let the server handle clients while the administrator can continue entering commands.

15. **Why are Critical Sections used?**  
    They protect the shared client list so threads do not modify or read it simultaneously in unsafe ways.

16. **What is localhost?**  
    Localhost refers to the same computer, commonly using IPv4 address `127.0.0.1`.

17. **What is an IP address?**  
    An IP address identifies a device or network interface on an IP network.

18. **What is a port number?**  
    A port number identifies a particular application endpoint on a device. AlertCast uses port 5003.

19. **How does AlertCast broadcast a notification?**  
    The server loops through connected clients and sends the same message separately on each TCP connection. TCP itself has no group-broadcast send operation.

20. **What are the three notification priorities?**  
    NORMAL, IMPORTANT, and EMERGENCY.

21. **How is announcement history maintained?**  
    The server appends each sent announcement, its priority, and a timestamp to `announcement_history.txt`.

22. **What happens when a client disconnects?**  
    Its handler detects the closed connection, marks its slot inactive, closes the socket, and the server's client list is updated.

23. **Does AlertCast require internet access?**  
    No. It works on one computer using localhost or between computers on the same LAN.

24. **Is AlertCast a chat application?**  
    No. It is a one-way announcement system. Clients receive alerts and only send a disconnect control message.

25. **What are real-world applications of AlertCast?**  
    College labs, examination centres, offices, libraries, and other organisations that need central announcements on a local network.
