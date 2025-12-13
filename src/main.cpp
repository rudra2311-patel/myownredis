#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <csignal>
#include <cstring>
#include <iostream>
#include <thread>

#include "server/handler.h"

static volatile bool running = true;
void on_sigint(int) { running = false; }

int main() {
  std::signal(SIGINT, on_sigint);

  int server_fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd < 0) { std::cerr << "socket error: " << std::strerror(errno) << "\n"; return 1; }

  int yes = 1; ::setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

  sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_ANY); addr.sin_port = htons(6379);
  if (::bind(server_fd, (sockaddr*)&addr, sizeof(addr)) < 0) { std::cerr << "bind error: " << std::strerror(errno) << "\n"; ::close(server_fd); return 1; }
  if (::listen(server_fd, SOMAXCONN) < 0) { std::cerr << "listen error: " << std::strerror(errno) << "\n"; ::close(server_fd); return 1; }

  std::cout << "listening on 0.0.0.0:6379 (Ctrl+C to stop)\n";

  while (running) {
    sockaddr_in caddr{}; socklen_t clen = sizeof(caddr);
    int cfd = ::accept(server_fd, (sockaddr*)&caddr, &clen);
    if (cfd < 0) { if (errno == EINTR) continue; continue; }
    std::thread(serve_client, cfd).detach();
  }

  ::close(server_fd);
  return 0;
}
