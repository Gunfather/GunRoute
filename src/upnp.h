// GunRoute - IP real do ISP sem depender da VPN (UPnP IGD: GetExternalIPAddress)
#pragma once
#include <string>

// Tenta obter o IP publico do router (WAN) por UPnP IGD, na rede local.
// Funciona mesmo com a VPN ligada (o router sabe sempre o IP real do ISP).
// Devolve true se obteve um IPv4 publico valido.
bool UpnpGetExternalIp(std::string* ipOut);
