# Computer_Networks_Assignment-01
This is a repository for Assignment 1 of CN. It has a code that built a multi-chat system.
# Technologies Used:
C++

MinGW-w64 G++ Compiler

TCP Socket Programming

# Features:
Multiple clients can connect to the server through this code. The usernames are assigned automatically to the users connecting to sever. Also the messages can be sent and received. The users can change their names using command /nick and users connected to the server can be viewed using /who. The users can disconnect using /quit. Notification appears when users join or leave.

# Compilation:
To compile the server:
g++ -std=c++17 -Wall -Wextra -pthread chat_server.cpp -o chat_server.exe -lws2_32

To compile the client:
g++ -std=c++17 -Wall -Wextra -pthread chat_client.cpp -o chat_client.exe -lws2_32

# Execution:
 To start the server:
 .\chat_server.exe 6000

 To start a client in another terminal:
.\chat_client.exe 127.0.0.1 6000

