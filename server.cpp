#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <mswsock.h>
#include <cstdio>

namespace {

bool sendFile(SOCKET client, HANDLE file, LPFN_TRANSMITFILE transmitFile) {
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) {
        return false;
    }

    // Both programs run on Windows and use the same 8-byte file size.
    const char* header = reinterpret_cast<const char*>(&size.QuadPart);
    const int headerSize = sizeof(size.QuadPart);
    for (int sent = 0; sent < headerSize;) {
        const int count = send(client, header + sent, headerSize - sent, 0);
        if (count <= 0) {
            return false;
        }
        sent += count;
    }

    constexpr LONGLONG chunkSize = 1024LL * 1024 * 1024;
    for (LARGE_INTEGER offset{}; offset.QuadPart < size.QuadPart;) {
        const LONGLONG remaining = size.QuadPart - offset.QuadPart;
        const DWORD count = static_cast<DWORD>(
            remaining < chunkSize ? remaining : chunkSize);
        if (!SetFilePointerEx(file, offset, nullptr, FILE_BEGIN) ||
            !transmitFile(client, file, count, 0, nullptr, nullptr, 0)) {
            return false;
        }
        offset.QuadPart += count;
    }
    return true;
}

bool serve(SOCKET listener, HANDLE file) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(12345);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) ==
            SOCKET_ERROR ||
        listen(listener, 1) == SOCKET_ERROR) {
        return false;
    }

    GUID extension = WSAID_TRANSMITFILE;
    LPFN_TRANSMITFILE transmitFile = nullptr;
    DWORD bytesReturned = 0;
    if (WSAIoctl(listener, SIO_GET_EXTENSION_FUNCTION_POINTER, &extension,
                 sizeof(extension), &transmitFile, sizeof(transmitFile),
                 &bytesReturned, nullptr, nullptr) == SOCKET_ERROR) {
        return false;
    }

    std::puts("Listening on 127.0.0.1:12345");
    SOCKET client = accept(listener, nullptr, nullptr);
    if (client == INVALID_SOCKET) {
        return false;
    }
    const bool sent = sendFile(client, file, transmitFile);
    closesocket(client);
    return sent;
}

}

int wmain(int argc, wchar_t* argv[]) {
    if (argc != 2) {
        std::fputs("Usage: server.exe <source-file>\n", stderr);
        return 1;
    }

    HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::fprintf(stderr, "Cannot open source file (%lu)\n", GetLastError());
        return 1;
    }

    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        std::fputs("WSAStartup failed\n", stderr);
        CloseHandle(file);
        return 1;
    }

    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    bool sent = false;
    if (listener != INVALID_SOCKET) {
        sent = serve(listener, file);
        closesocket(listener);
    }
    WSACleanup();
    CloseHandle(file);

    if (!sent) {
        std::fputs("File transfer failed\n", stderr);
        return 1;
    }
    return 0;
}
