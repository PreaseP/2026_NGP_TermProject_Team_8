#include "NetworkClient.h"
#include <iostream>
#include <algorithm>
#include <limits>

#pragma comment(lib, "ws2_32.lib")

bool NetworkClient::InitNetwork()
{
    if (initialized) return true;

    WSADATA wsaData{};
    const int error = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (error != 0) {
        std::cerr << "WSAStartup failed: " << error << std::endl;
        return false;
    }

    initialized = true;
    return true;
}

bool NetworkClient::ConnectToServer(const char* ip, unsigned short port)
{
    if (!initialized) {
        std::cerr << "Call InitNetwork before ConnectToServer." << std::endl;
        return false;
    }
    if (IsConnected()) {
        std::cerr << "Already connected. Call Disconnect before reconnecting." << std::endl;
        return false;
    }

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(port);
    if (ip == nullptr || inet_pton(AF_INET, ip, &serverAddress.sin_addr) != 1) {
        std::cerr << "Invalid IPv4 address." << std::endl;
        return false;
    }

    sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        std::cerr << "socket failed: " << WSAGetLastError() << std::endl;
        return false;
    }

    u_long nonBlocking = 1;
    if (ioctlsocket(sock, FIONBIO, &nonBlocking) == SOCKET_ERROR) {
        std::cerr << "FIONBIO failed: " << WSAGetLastError() << std::endl;
        Disconnect();
        return false;
    }
    const BOOL noDelay = TRUE;
    if (setsockopt(sock, IPPROTO_TCP, TCP_NODELAY,
            reinterpret_cast<const char*>(&noDelay), sizeof(noDelay)) == SOCKET_ERROR) {
        std::cerr << "TCP_NODELAY failed: " << WSAGetLastError() << std::endl;
        Disconnect();
        return false;
    }
    if (connect(sock, reinterpret_cast<const sockaddr*>(&serverAddress), sizeof(serverAddress)) == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error != WSAEWOULDBLOCK) {
            std::cerr << "connect failed: " << error << std::endl;
            Disconnect();
            return false;
        }
        connecting = true;
        connectDeadline = GetTickCount64() + 3000;
    }
    return true;
}

bool NetworkClient::IsConnected() const
{
    return sock != INVALID_SOCKET;
}

// 호출자는 첫 바이트(size)만큼 유효한 protocol.h 패킷을 전달한다.
bool NetworkClient::QueuePacket(const void* packet)
{
    if (!IsConnected() || packet == nullptr) return false;

    const unsigned char* bytes = static_cast<const unsigned char*>(packet);
    const unsigned char packetSize = bytes[0];
    if (packetSize < sizeof(PacketHeader)) return false;

    sendBuffer.insert(sendBuffer.end(), bytes, bytes + packetSize);
    return true;
}

NET_RESULT NetworkClient::FlushSendBuffer()
{
    if (!IsConnected()) return NET_CLOSED;
    if (connecting) return NET_WOULD_BLOCK;

    while (!sendBuffer.empty()) {
        const std::size_t maxSendSize = std::numeric_limits<int>::max();
        const int sendSize = static_cast<int>(std::min(sendBuffer.size(), maxSendSize));
        const int sent = send(sock, reinterpret_cast<const char*>(sendBuffer.data()), sendSize, 0);

        if (sent == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) return NET_WOULD_BLOCK;

            std::cerr << "send failed: " << error << std::endl;
            return NET_ERROR;
        }
        if (sent == 0) return NET_CLOSED;

        sendBuffer.erase(sendBuffer.begin(), sendBuffer.begin() + sent);
    }

    return NET_OK;
}

NET_RESULT NetworkClient::PollConnect()
{
    if (!connecting) return IsConnected() ? NET_OK : NET_CLOSED;

    fd_set writeSet;
    fd_set errorSet;
    FD_ZERO(&writeSet);
    FD_ZERO(&errorSet);
    FD_SET(sock, &writeSet);
    FD_SET(sock, &errorSet);
    timeval noWait{};
    const int ready = select(0, nullptr, &writeSet, &errorSet, &noWait);
    if (ready == SOCKET_ERROR || FD_ISSET(sock, &errorSet)) {
        Disconnect();
        return NET_ERROR;
    }
    if (FD_ISSET(sock, &writeSet)) {
        connecting = false;
        return NET_OK;
    }
    if (GetTickCount64() >= connectDeadline) {
        Disconnect();
        return NET_ERROR;
    }
    return NET_WOULD_BLOCK;
}

void NetworkClient::Disconnect()
{
    connecting = false;
    if (sock != INVALID_SOCKET) {
        closesocket(sock);
        sock = INVALID_SOCKET;
    }
    sendBuffer.clear();
    recvBuffer.clear();
    recvReadOffset = 0;
}

void NetworkClient::Shutdown()
{
    Disconnect();
    if (initialized) {
        WSACleanup();
        initialized = false;
    }
}

NET_RESULT NetworkClient::ReceiveData()
{
    if (!IsConnected()) return NET_CLOSED;
    if (connecting) return NET_WOULD_BLOCK;

    if (recvReadOffset != 0) {
        recvBuffer.erase(recvBuffer.begin(), recvBuffer.begin() + recvReadOffset);
        recvReadOffset = 0;
    }

    unsigned char buffer[4096];
    bool receivedAny = false;

    while (true) {
        const int received = recv(sock, reinterpret_cast<char*>(buffer), static_cast<int>(sizeof(buffer)), 0);

        if (received == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) {
                if (receivedAny) {
                    return NET_OK;
                }
                return NET_WOULD_BLOCK;
            }

            std::cerr << "recv failed: " << error << std::endl;
            return NET_ERROR;
        }
        if (received == 0) return NET_CLOSED;

        recvBuffer.insert(recvBuffer.end(), buffer, buffer + received);
        receivedAny = true;
    }
}

NET_RESULT NetworkClient::ExtractPacket(unsigned char* out)
{
    if (out == nullptr) return NET_ERROR;
    const std::size_t available = recvBuffer.size() - recvReadOffset;
    if (available == 0) return NET_WOULD_BLOCK;

    const unsigned char packetSize = recvBuffer[recvReadOffset];
    if (packetSize < sizeof(PacketHeader)) return NET_ERROR;

    if (available < packetSize) return NET_WOULD_BLOCK;

    std::copy_n(recvBuffer.data() + recvReadOffset, packetSize, out);
    recvReadOffset += packetSize;
    return NET_OK;
}
