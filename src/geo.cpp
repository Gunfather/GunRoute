// GunRoute - tabela de paises (codigo ISO -> nome em portugues, coordenadas para o mapa)
#include "geo.h"
#include "util.h"
#include <cstring>

static const GeoEntry kGeo[] = {
    {"PT", "Portugal", 39.5f, -8.0f}, {"ES", "Espanha", 40.2f, -3.7f},
    {"FR", "Franca", 46.6f, 1.9f}, {"DE", "Alemanha", 51.2f, 10.4f},
    {"NL", "Paises Baixos", 52.2f, 5.3f}, {"BE", "Belgica", 50.6f, 4.6f},
    {"LU", "Luxemburgo", 49.8f, 6.1f}, {"CH", "Suica", 46.8f, 8.2f},
    {"AT", "Austria", 47.6f, 14.1f}, {"IT", "Italia", 42.8f, 12.6f},
    {"GB", "Reino Unido", 54.0f, -2.5f}, {"IE", "Irlanda", 53.2f, -8.0f},
    {"IS", "Islandia", 64.9f, -18.6f}, {"SE", "Suecia", 62.0f, 15.0f},
    {"NO", "Noruega", 61.0f, 9.0f}, {"DK", "Dinamarca", 56.0f, 10.0f},
    {"FI", "Finlandia", 63.0f, 26.0f}, {"EE", "Estonia", 58.7f, 25.5f},
    {"LV", "Letonia", 56.9f, 24.6f}, {"LT", "Lituania", 55.3f, 23.9f},
    {"PL", "Polonia", 52.1f, 19.4f}, {"CZ", "Chequia", 49.8f, 15.5f},
    {"SK", "Eslovaquia", 48.7f, 19.7f}, {"HU", "Hungria", 47.2f, 19.4f},
    {"SI", "Eslovenia", 46.1f, 14.8f}, {"HR", "Croacia", 45.1f, 15.2f},
    {"BA", "Bosnia", 43.9f, 17.7f}, {"RS", "Servia", 44.0f, 21.0f},
    {"ME", "Montenegro", 42.7f, 19.4f}, {"MK", "Macedonia do Norte", 41.6f, 21.7f},
    {"AL", "Albania", 41.2f, 20.2f}, {"GR", "Grecia", 39.0f, 22.0f},
    {"BG", "Bulgaria", 42.7f, 25.5f}, {"RO", "Romenia", 45.9f, 25.0f},
    {"MD", "Moldavia", 47.0f, 28.9f}, {"UA", "Ucrania", 49.0f, 31.4f},
    {"BY", "Bielorrussia", 53.7f, 28.0f}, {"RU", "Russia", 56.5f, 40.0f},
    {"TR", "Turquia", 39.0f, 35.2f}, {"CY", "Chipre", 35.1f, 33.2f},
    {"MT", "Malta", 35.9f, 14.4f},
    {"US", "Estados Unidos", 39.8f, -98.5f}, {"CA", "Canada", 56.1f, -106.3f},
    {"MX", "Mexico", 23.6f, -102.5f}, {"BR", "Brasil", -10.0f, -52.0f},
    {"AR", "Argentina", -34.0f, -64.0f}, {"CL", "Chile", -35.7f, -71.5f},
    {"CO", "Colombia", 4.6f, -74.3f}, {"PE", "Peru", -9.2f, -75.0f},
    {"VE", "Venezuela", 7.1f, -66.2f}, {"EC", "Equador", -1.8f, -78.2f},
    {"UY", "Uruguai", -32.5f, -55.8f}, {"PY", "Paraguai", -23.4f, -58.4f},
    {"BO", "Bolivia", -16.3f, -63.6f}, {"CR", "Costa Rica", 9.7f, -83.8f},
    {"PA", "Panama", 8.5f, -80.8f}, {"GT", "Guatemala", 15.8f, -90.2f},
    {"DO", "Republica Dominicana", 18.7f, -70.2f}, {"CU", "Cuba", 21.5f, -77.8f},
    {"JM", "Jamaica", 18.1f, -77.3f}, {"TT", "Trindade e Tobago", 10.7f, -61.2f},
    {"AU", "Australia", -25.3f, 133.8f}, {"NZ", "Nova Zelandia", -41.0f, 174.0f},
    {"JP", "Japao", 36.2f, 138.3f}, {"KR", "Coreia do Sul", 36.5f, 127.9f},
    {"CN", "China", 35.9f, 104.2f}, {"TW", "Taiwan", 23.7f, 121.0f},
    {"HK", "Hong Kong", 22.3f, 114.2f}, {"SG", "Singapura", 1.35f, 103.8f},
    {"IN", "India", 22.0f, 79.0f}, {"ID", "Indonesia", -2.5f, 118.0f},
    {"TH", "Tailandia", 15.0f, 101.0f}, {"VN", "Vietname", 16.0f, 107.8f},
    {"MY", "Malasia", 4.2f, 102.0f}, {"PH", "Filipinas", 12.9f, 121.8f},
    {"PK", "Paquistao", 30.4f, 69.3f}, {"BD", "Bangladesh", 23.7f, 90.4f},
    {"LK", "Sri Lanka", 7.9f, 80.8f}, {"NP", "Nepal", 28.4f, 84.1f},
    {"KH", "Camboja", 12.6f, 104.9f}, {"MM", "Mianmar", 21.9f, 96.0f},
    {"MN", "Mongolia", 46.9f, 103.8f},
    {"IL", "Israel", 31.0f, 34.9f}, {"PS", "Palestina", 31.9f, 35.2f},
    {"LB", "Libano", 33.9f, 35.5f}, {"JO", "Jordania", 31.2f, 36.5f},
    {"SA", "Arabia Saudita", 23.9f, 45.1f}, {"AE", "Emirados Arabes", 23.4f, 53.8f},
    {"QA", "Catar", 25.3f, 51.2f}, {"KW", "Kuwait", 29.3f, 47.5f},
    {"BH", "Barein", 26.0f, 50.5f}, {"OM", "Oma", 21.5f, 56.0f},
    {"YE", "Iemen", 15.6f, 48.5f}, {"IQ", "Iraque", 33.2f, 43.7f},
    {"IR", "Irao", 32.4f, 53.7f}, {"AF", "Afeganistao", 33.9f, 67.7f},
    {"KZ", "Cazaquistao", 48.0f, 66.9f}, {"UZ", "Uzbequistao", 41.4f, 64.6f},
    {"GE", "Georgia", 42.3f, 43.4f}, {"AM", "Armenia", 40.1f, 45.0f},
    {"AZ", "Azerbaijao", 40.1f, 47.6f},
    {"EG", "Egito", 26.8f, 30.8f}, {"MA", "Marrocos", 31.8f, -7.1f},
    {"DZ", "Argelia", 28.0f, 1.7f}, {"TN", "Tunisia", 33.9f, 9.5f},
    {"LY", "Libia", 26.3f, 17.2f}, {"ZA", "Africa do Sul", -30.6f, 22.9f},
    {"NG", "Nigeria", 9.1f, 8.7f}, {"KE", "Quenia", 0.2f, 37.9f},
    {"GH", "Gana", 7.9f, -1.0f}, {"ET", "Etiopia", 8.6f, 39.9f},
    {"TZ", "Tanzania", -6.4f, 34.9f}, {"UG", "Uganda", 1.4f, 32.3f},
    {"SN", "Senegal", 14.5f, -14.5f}, {"CI", "Costa do Marfim", 7.5f, -5.5f},
    {"CM", "Camaroes", 5.7f, 12.7f}, {"AO", "Angola", -11.2f, 17.9f},
    {"MZ", "Mocambique", -18.7f, 35.5f}, {"ZW", "Zimbabue", -19.0f, 29.2f},
    {"ZM", "Zambia", -13.1f, 27.8f}, {"NA", "Namibia", -22.6f, 17.1f},
    {"BW", "Botsuana", -22.3f, 24.7f},
};

const GeoEntry* FindGeo(const std::string& cc) {
    std::string up = cc;
    for (auto& c : up) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    for (const auto& g : kGeo) {
        if (up == g.cc) return &g;
    }
    return nullptr;
}

// Nomes em ingles (o resto usa o nome PT como fallback). g_lang==1 usa esta tabela.
static const GeoEntry kGeoEn[] = {
    {"PT","Portugal",0,0},{"ES","Spain",0,0},{"FR","France",0,0},{"DE","Germany",0,0},{"NL","Netherlands",0,0},
    {"BE","Belgium",0,0},{"LU","Luxembourg",0,0},{"CH","Switzerland",0,0},{"AT","Austria",0,0},{"IT","Italy",0,0},
    {"GB","United Kingdom",0,0},{"IE","Ireland",0,0},{"IS","Iceland",0,0},{"SE","Sweden",0,0},{"NO","Norway",0,0},
    {"DK","Denmark",0,0},{"FI","Finland",0,0},{"EE","Estonia",0,0},{"LV","Latvia",0,0},{"LT","Lithuania",0,0},
    {"PL","Poland",0,0},{"CZ","Czechia",0,0},{"SK","Slovakia",0,0},{"HU","Hungary",0,0},{"SI","Slovenia",0,0},
    {"HR","Croatia",0,0},{"BA","Bosnia",0,0},{"RS","Serbia",0,0},{"ME","Montenegro",0,0},{"MK","North Macedonia",0,0},
    {"AL","Albania",0,0},{"GR","Greece",0,0},{"BG","Bulgaria",0,0},{"RO","Romania",0,0},{"MD","Moldova",0,0},
    {"UA","Ukraine",0,0},{"BY","Belarus",0,0},{"RU","Russia",0,0},{"TR","Turkey",0,0},{"CY","Cyprus",0,0},
    {"MT","Malta",0,0},{"US","United States",0,0},{"CA","Canada",0,0},{"MX","Mexico",0,0},{"BR","Brazil",0,0},
    {"AR","Argentina",0,0},{"CL","Chile",0,0},{"CO","Colombia",0,0},{"PE","Peru",0,0},{"VE","Venezuela",0,0},
    {"EC","Ecuador",0,0},{"UY","Uruguay",0,0},{"PY","Paraguay",0,0},{"BO","Bolivia",0,0},{"CR","Costa Rica",0,0},
    {"PA","Panama",0,0},{"GT","Guatemala",0,0},{"DO","Dominican Republic",0,0},{"CU","Cuba",0,0},{"JM","Jamaica",0,0},
    {"TT","Trinidad and Tobago",0,0},{"AU","Australia",0,0},{"NZ","New Zealand",0,0},{"JP","Japan",0,0},{"KR","South Korea",0,0},
    {"CN","China",0,0},{"TW","Taiwan",0,0},{"HK","Hong Kong",0,0},{"SG","Singapore",0,0},{"IN","India",0,0},
    {"ID","Indonesia",0,0},{"TH","Thailand",0,0},{"VN","Vietnam",0,0},{"MY","Malaysia",0,0},{"PH","Philippines",0,0},
    {"PK","Pakistan",0,0},{"BD","Bangladesh",0,0},{"LK","Sri Lanka",0,0},{"NP","Nepal",0,0},{"KH","Cambodia",0,0},
    {"MM","Myanmar",0,0},{"MN","Mongolia",0,0},{"IL","Israel",0,0},{"PS","Palestine",0,0},{"LB","Lebanon",0,0},
    {"JO","Jordan",0,0},{"SA","Saudi Arabia",0,0},{"AE","United Arab Emirates",0,0},{"QA","Qatar",0,0},{"KW","Kuwait",0,0},
    {"BH","Bahrain",0,0},{"OM","Oman",0,0},{"YE","Yemen",0,0},{"IQ","Iraq",0,0},{"IR","Iran",0,0},
    {"AF","Afghanistan",0,0},{"KZ","Kazakhstan",0,0},{"UZ","Uzbekistan",0,0},{"GE","Georgia",0,0},{"AM","Armenia",0,0},
    {"AZ","Azerbaijan",0,0},{"EG","Egypt",0,0},{"MA","Morocco",0,0},{"DZ","Algeria",0,0},{"TN","Tunisia",0,0},
    {"LY","Libya",0,0},{"ZA","South Africa",0,0},{"NG","Nigeria",0,0},{"KE","Kenya",0,0},{"GH","Ghana",0,0},
    {"ET","Ethiopia",0,0},{"TZ","Tanzania",0,0},{"UG","Uganda",0,0},{"SN","Senegal",0,0},{"CI","Ivory Coast",0,0},
    {"CM","Cameroon",0,0},{"AO","Angola",0,0},{"MZ","Mozambique",0,0},{"ZW","Zimbabwe",0,0},{"ZM","Zambia",0,0},
    {"NA","Namibia",0,0},{"BW","Botswana",0,0},
};

std::wstring CountryNameW(const std::string& cc) {
    const GeoEntry* g = FindGeo(cc);
    if (g) {
        if (g_lang == 1) {
            for (const auto& e : kGeoEn) if (strcmp(e.cc, g->cc) == 0) return U2W(e.name);
        }
        return U2W(g->name);
    }
    if (cc.empty()) return g_lang == 1 ? L"Unknown" : L"Desconhecido";
    return U2W(cc);
}
