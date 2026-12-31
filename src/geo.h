// GunRoute - tabela de paises (codigo ISO -> nome em portugues, coordenadas para o mapa)
#pragma once
#include <string>

struct GeoEntry {
    const char* cc;
    const char* name;
    float lat;
    float lon;
};

const GeoEntry* FindGeo(const std::string& cc);
std::wstring CountryNameW(const std::string& cc); // nome PT ou o proprio codigo
