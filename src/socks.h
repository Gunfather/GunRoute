// GunRoute - cliente SOCKS5 (Tor), tunel HTTP CONNECT e utilitarios de sockets
#pragma once
#include "util.h"

void CloseSocket(socket_t& s);
void SetSocketTimeout(socket_t s, int recvMs, int sendMs);
socket_t TcpConnect(const std::string& host, uint16_t port, int timeoutMs);
bool SendAll(socket_t s, const void* data, size_t len);
bool RecvExact(socket_t s, void* data, size_t len);

// 1 = pronto para leitura, 0 = timeout, -1 = erro
int SelectReadSock(socket_t s, int timeoutMs);
// espera por leitura em a e/ou b
int SelectPair(socket_t a, socket_t b, bool& aReady, bool& bReady, int timeoutMs);

// Handshake SOCKS5 + CONNECT num socket ja ligado ao proxy SOCKS (Tor).
// host pode ser dominio (resolvido remotamente pelo proxy) ou IPv4/IPv6.
bool Socks5Handshake(socket_t s, const std::string& user, const std::string& pass,
                     const std::string& host, uint16_t port, int timeoutMs, std::string* err);

socket_t SocksConnectRaw(const std::string& proxyHost, uint16_t proxyPort,
                         const std::string& user, const std::string& pass,
                         const std::string& destHost, uint16_t destPort,
                         int timeoutMs, std::string* err);

// Envia CONNECT host:port por um socket ja estabelecido (ligado a um proxy HTTP) e verifica "200".
bool HttpProxyTunnel(socket_t s, const std::string& host, uint16_t port, int timeoutMs, std::string* err);

// Le ate \r\n\r\n; header inclui o terminador; leftover = bytes ja recebidos depois do header.
bool ReadHttpHeader(socket_t s, std::string& header, std::string& leftover, int timeoutMs, size_t maxBytes = 131072);

// Le o que estiver disponivel para dentro de out (acrescenta).
bool RecvSome(socket_t s, std::string& out, size_t maxBytes, int timeoutMs, int* got);
