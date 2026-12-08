#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <cstdio>
#include <cstdint>

namespace {

bool receiveFile(SOCKET server, const wchar_t* path) {
    std::uint64_t remaining = 0;
    const int headerSize = sizeof(remaining);
    if (recv(server, reinterpret_cast<char*>(&remaining), headerSize,
             MSG_WAITALL) != headerSize) {
        return false;
    }

    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::fprintf(stderr, "Cannot create destination file (%lu)\n", GetLastError());
        return false;
    }

    char buffer[64 * 1024];
    while (remaining > 0) {
        const int requested = static_cast<int>(
            remaining < sizeof(buffer) ? remaining : sizeof(buffer));
        const int received = recv(server, buffer, requested, 0);
        DWORD written = 0;
        if (received <= 0 ||
            !WriteFile(file, buffer, static_cast<DWORD>(received), &written, nullptr) ||
            written != static_cast<DWORD>(received)) {
            break;
        }
        remaining -= written;
    }

    CloseHandle(file);
    if (remaining != 0) {
        DeleteFileW(path);
        return false;
    }
    return true;
}

}

int wmain(int argc, wchar_t* argv[]) {
    if (argc != 2) {
        std::fputs("Usage: client.exe <destination-file>\n", stderr);
        return 1;
    }

    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        std::fputs("WSAStartup failed\n", stderr);
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(12345);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    bool received = false;
    if (server != INVALID_SOCKET) {
        received = connect(server, reinterpret_cast<sockaddr*>(&address),
                           sizeof(address)) == 0 &&
                   receiveFile(server, argv[1]);
        closesocket(server);
    }
    WSACleanup();

    if (!received) {
        std::fputs("File download failed\n", stderr);
        return 1;
    }
    return 0;
}
