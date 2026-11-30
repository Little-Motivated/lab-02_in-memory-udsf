#include "server.hpp"
#include "udsf.hpp"

#include <iostream>

int main(int argc, char **argv) {

    UDSFServer udsf_server;
    try {
        if (argc == 2) {
            udsf_server.run("127.0.0.1", 8080, argv[1]);
        } else {
            udsf_server.run("127.0.0.1", 8080);
        }
    } catch (std::exception &e) {
        std::cout << "Error: " << e.what() << "\n";
    }
}
