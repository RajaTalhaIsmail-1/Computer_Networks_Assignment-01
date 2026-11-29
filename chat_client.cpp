
#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include "net.hpp"

int main(int argc, char** argv) {
    const char* host = (argc > 1) ? argv[1] : "127.0.0.1";
    const char* port = (argc > 2) ? argv[2] : "6000";

    try {
        net::Runtime runtime;

        net::Socket socket = net::tcp_connect(host, port);

        std::atomic<bool> connected(true);

        std::thread receiver([&]() {
            char buffer[2048];

            while (connected) {
                long long received = net::recv_some(
                    socket.get(),
                    buffer,
                    sizeof(buffer)
                );

                if (received <= 0) {
                    break;
                }

                std::cout << "\n";

                std::cout.write(
                    buffer,
                    static_cast<std::streamsize>(received)
                );

                std::cout << "> " << std::flush;
            }

            connected = false;

            std::cout << "\nDisconnected from server."
                      << std::endl;
        });

        std::cout << "Connected to chat server."
                  << std::endl;

        std::cout << "Type /nick NAME, /who, or /quit."
                  << std::endl;

        std::string line;
        bool sent_quit = false;

        std::cout << "> " << std::flush;

        while (connected && std::getline(std::cin, line)) {
            line += "\n";

            if (!net::send_all(
                    socket.get(),
                    line.c_str(),
                    line.size())) {
                std::cout << "Send failed." << std::endl;
                break;
            }

            if (line == "/quit\n") {
                sent_quit = true;
                break;
            }

            std::cout << "> " << std::flush;
        }

        if (!sent_quit && connected) {
            std::string quit_message = "/quit\n";

            net::send_all(
                socket.get(),
                quit_message.c_str(),
                quit_message.size()
            );
        }

        receiver.join();
    }
    catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
