
#include <algorithm>
#include <cctype>
#include <iostream>
#include <string>
#include <vector>
#include "net.hpp"

const int MAX_CLIENTS = 60;
const int MAX_LINE = 1024;

struct Client {
    net::Socket socket;
    std::string name;
    std::string inbuf;
    bool closing;
};

bool send_line(net::Socket& socket, const std::string& message) {
    return net::send_all(socket.get(), message.c_str(), message.size());
}

void broadcast(std::vector<Client>& clients, const std::string& message) {
    for (Client& client : clients) {
        send_line(client.socket, message + "\n");
    }
}

bool name_exists(const std::vector<Client>& clients,
                 const std::string& name,
                 int current) {
    for (int i = 0; i < static_cast<int>(clients.size()); i++) {
        if (i != current && clients[i].name == name) {
            return true;
        }
    }
    return false;
}

bool valid_name(const std::string& name) {
    if (name.empty() || name.size() > 16) {
        return false;
    }

    for (unsigned char c : name) {
        if (!std::isalnum(c) && c != '_') {
            return false;
        }
    }

    return true;
}

std::string make_default_name(const std::vector<Client>& clients,
                              int& next_id) {
    while (true) {
        std::string name = "user" + std::to_string(next_id);
        next_id++;

        bool used = false;

        for (const Client& client : clients) {
            if (client.name == name) {
                used = true;
                break;
            }
        }

        if (!used) {
            return name;
        }
    }
}

void handle_line(std::vector<Client>& clients,
                 int index,
                 const std::string& line) {
    if (line.empty()) {
        return;
    }

    Client& client = clients[index];

    if (line == "/quit") {
        client.closing = true;
        return;
    }

    if (line == "/who") {
        std::string users = "Users:";

        for (const Client& c : clients) {
            users += " " + c.name;
        }

        send_line(client.socket, users + "\n");
        return;
    }

    if (line.rfind("/nick ", 0) == 0) {
        std::string new_name = line.substr(6);

        if (!valid_name(new_name)) {
            send_line(client.socket, "Error: invalid name\n");
            return;
        }

        if (name_exists(clients, new_name, index)) {
            send_line(client.socket, "Error: that name is in use\n");
            return;
        }

        std::string old_name = client.name;
        client.name = new_name;

        broadcast(clients, old_name + " is now " + new_name);
        return;
    }

    if (line[0] == '/') {
        send_line(client.socket, "Error: unknown command\n");
        return;
    }

    std::string message = client.name + ": " + line;

    for (int i = 0; i < static_cast<int>(clients.size()); i++) {
        if (i != index) {
            send_line(clients[i].socket, message + "\n");
        }
    }
}

int main(int argc, char** argv) {
    const char* port = (argc > 1) ? argv[1] : "6000";

    try {
        net::Runtime runtime;

        net::Socket listener = net::tcp_listen(port, MAX_CLIENTS);

        std::vector<Client> clients;
        int next_id = 1;

        std::cout << "Chat server listening on port "
                  << port << std::endl;

        while (true) {
            fd_set readfds;
            FD_ZERO(&readfds);

            FD_SET(listener.get(), &readfds);

            for (Client& client : clients) {
                FD_SET(client.socket.get(), &readfds);
            }

            int result = select(
                FD_SETSIZE,
                &readfds,
                nullptr,
                nullptr,
                nullptr
            );

            if (result <= 0) {
                continue;
            }

            if (FD_ISSET(listener.get(), &readfds)) {
                net::Socket new_socket(
                    accept(listener.get(), nullptr, nullptr)
                );

                if (!new_socket.valid()) {
                    continue;
                }

                if (clients.size() >= MAX_CLIENTS) {
                    send_line(new_socket, "Error: server is full\n");
                    continue;
                }

                std::string name =
                    make_default_name(clients, next_id);

                clients.push_back(
                    Client{
                        std::move(new_socket),
                        name,
                        "",
                        false
                    }
                );

                send_line(
                    clients.back().socket,
                    "Welcome! Your name is " + name + "\n"
                );

                broadcast(clients, name + " joined");

                std::cout << name << " connected" << std::endl;
            }

            for (int i = 0; i < static_cast<int>(clients.size()); i++) {
                if (clients[i].closing) {
                    continue;
                }

                if (!FD_ISSET(clients[i].socket.get(), &readfds)) {
                    continue;
                }

                char buffer[2048];

                long long received = net::recv_some(
                    clients[i].socket.get(),
                    buffer,
                    sizeof(buffer)
                );

                if (received <= 0) {
                    clients[i].closing = true;
                    continue;
                }

                clients[i].inbuf.append(
                    buffer,
                    static_cast<size_t>(received)
                );

                if (clients[i].inbuf.size() > MAX_LINE &&
                    clients[i].inbuf.find('\n') == std::string::npos) {
                    send_line(
                        clients[i].socket,
                        "Error: message too long\n"
                    );

                    clients[i].closing = true;
                    continue;
                }

                while (true) {
                    size_t pos = clients[i].inbuf.find('\n');

                    if (pos == std::string::npos) {
                        break;
                    }

                    std::string line =
                        clients[i].inbuf.substr(0, pos);

                    clients[i].inbuf.erase(0, pos + 1);

                    if (!line.empty() && line.back() == '\r') {
                        line.pop_back();
                    }

                    if (line.size() > MAX_LINE) {
                        send_line(
                            clients[i].socket,
                            "Error: message too long\n"
                        );

                        clients[i].closing = true;
                        break;
                    }

                    handle_line(clients, i, line);

                    if (clients[i].closing) {
                        break;
                    }
                }
            }

            for (int i = static_cast<int>(clients.size()) - 1;
                 i >= 0;
                 i--) {
                if (clients[i].closing) {
                    std::string name = clients[i].name;

                    clients.erase(clients.begin() + i);

                    broadcast(clients, name + " left");

                    std::cout << name << " disconnected"
                              << std::endl;
                }
            }
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
