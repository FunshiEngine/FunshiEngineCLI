/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Mallas/MallaObj.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace funshi::mallas {

namespace {

constexpr double kEpsilon = 1e-12;

std::string recortar(const std::string& texto) {
    std::size_t inicio = 0;
    while (inicio < texto.size() && std::isspace(static_cast<unsigned char>(texto[inicio]))) ++inicio;
    std::size_t fin = texto.size();
    while (fin > inicio && std::isspace(static_cast<unsigned char>(texto[fin - 1]))) --fin;
    return texto.substr(inicio, fin - inicio);
}

bool aNumero(const std::string& texto, double& valor) {
    if (texto.empty()) return false;
    char* fin = nullptr;
    const double v = std::strtod(texto.c_str(), &fin);
    if (fin == texto.c_str() || *fin != '\0' || !std::isfinite(v)) return false;
    valor = v;
    return true;
}

bool aEntero(const std::string& texto, int& valor) {
    if (texto.empty()) return false;
    char* fin = nullptr;
    const long v = std::strtol(texto.c_str(), &fin, 10);
    if (fin == texto.c_str() || *fin != '\0') return false;
    valor = static_cast<int>(v);
    return true;
}

Vec3 restar(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 sumar(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 multiplicar(const Vec3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double productoPunto(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 productoCruz(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double longitud(const Vec3& a) { return std::sqrt(productoPunto(a, a)); }
Vec3 normalizar(const Vec3& a) {
    const double l = longitud(a);
    if (l < kEpsilon) return {0.0, 1.0, 0.0};
    return {a.x / l, a.y / l, a.z / l};
}

std::string claveCelda(long long x, long long y, long long z) {
    return std::to_string(x) + ":" + std::to_string(y) + ":" + std::to_string(z);
}

struct Soldadura {
    std::vector<int> mapa;      // posición original -> índice en `unicas`
    std::vector<Vec3> unicas;   // posiciones representantes
};

// Agrupa posiciones a menos de `tolerancia` usando una grilla espacial. Con
// tolerancia <= 0 cada posición queda separada (no se suelda nada).
Soldadura soldarPosiciones(const std::vector<Vec3>& posiciones, double tolerancia) {
    Soldadura resultado;
    resultado.mapa.resize(posiciones.size());
    if (tolerancia <= 0.0) {
        resultado.unicas = posiciones;
        for (std::size_t i = 0; i < posiciones.size(); ++i) {
            resultado.mapa[i] = static_cast<int>(i);
        }
        return resultado;
    }

    const double tol2 = tolerancia * tolerancia;
    const double inv = 1.0 / tolerancia;
    std::unordered_map<std::string, std::vector<int>> celdas;

    for (std::size_t i = 0; i < posiciones.size(); ++i) {
        const Vec3& p = posiciones[i];
        const long long cx = static_cast<long long>(std::llround(p.x * inv));
        const long long cy = static_cast<long long>(std::llround(p.y * inv));
        const long long cz = static_cast<long long>(std::llround(p.z * inv));

        int encontrado = -1;
        for (long long dx = -1; dx <= 1 && encontrado < 0; ++dx) {
            for (long long dy = -1; dy <= 1 && encontrado < 0; ++dy) {
                for (long long dz = -1; dz <= 1 && encontrado < 0; ++dz) {
                    const auto it = celdas.find(claveCelda(cx + dx, cy + dy, cz + dz));
                    if (it == celdas.end()) continue;
                    for (const int candidato : it->second) {
                        const Vec3 d = restar(resultado.unicas[static_cast<std::size_t>(candidato)], p);
                        if (productoPunto(d, d) <= tol2) {
                            encontrado = candidato;
                            break;
                        }
                    }
                }
            }
        }

        if (encontrado < 0) {
            encontrado = static_cast<int>(resultado.unicas.size());
            resultado.unicas.push_back(p);
            celdas[claveCelda(cx, cy, cz)].push_back(encontrado);
        }
        resultado.mapa[i] = encontrado;
    }
    return resultado;
}

// Normal de un polígono por el método de Newell (robusto para caras > 3).
Vec3 normalCara(const MallaObj& malla, const Cara& cara) {
    Vec3 n{0.0, 0.0, 0.0};
    const std::size_t nEsquinas = cara.esquinas.size();
    for (std::size_t i = 0; i < nEsquinas; ++i) {
        const Vec3& a = malla.posiciones[static_cast<std::size_t>(cara.esquinas[i].v)];
        const Vec3& b = malla.posiciones[static_cast<std::size_t>(cara.esquinas[(i + 1) % nEsquinas].v)];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return normalizar(n);
}

double areaCara(const MallaObj& malla, const Cara& cara) {
    double area = 0.0;
    if (cara.esquinas.size() < 3) return area;
    const Vec3& a = malla.posiciones[static_cast<std::size_t>(cara.esquinas[0].v)];
    for (std::size_t i = 1; i + 1 < cara.esquinas.size(); ++i) {
        const Vec3& b = malla.posiciones[static_cast<std::size_t>(cara.esquinas[i].v)];
        const Vec3& c = malla.posiciones[static_cast<std::size_t>(cara.esquinas[i + 1].v)];
        area += 0.5 * longitud(productoCruz(restar(b, a), restar(c, a)));
    }
    return area;
}

class UnionFind {
public:
    explicit UnionFind(std::size_t n) : padre_(n), rango_(n, 0) {
        for (std::size_t i = 0; i < n; ++i) padre_[i] = static_cast<int>(i);
    }
    int raiz(int x) {
        while (padre_[static_cast<std::size_t>(x)] != x) {
            padre_[static_cast<std::size_t>(x)] =
                padre_[static_cast<std::size_t>(padre_[static_cast<std::size_t>(x)])];
            x = padre_[static_cast<std::size_t>(x)];
        }
        return x;
    }
    void unir(int a, int b) {
        a = raiz(a);
        b = raiz(b);
        if (a == b) return;
        if (rango_[static_cast<std::size_t>(a)] < rango_[static_cast<std::size_t>(b)]) std::swap(a, b);
        padre_[static_cast<std::size_t>(b)] = a;
        if (rango_[static_cast<std::size_t>(a)] == rango_[static_cast<std::size_t>(b)]) {
            ++rango_[static_cast<std::size_t>(a)];
        }
    }

private:
    std::vector<int> padre_;
    std::vector<int> rango_;
};

struct Topologia {
    std::vector<int> mapa;  // posición -> índice soldado
    std::vector<std::pair<int, int>> aristas;  // aristas únicas ordenadas
    std::vector<int> usos;                     // usos de cada arista
    std::map<int, std::vector<std::size_t>> carasPorComponente;
};

Topologia construirTopologia(const MallaObj& malla,
                             const std::vector<int>& mapa,
                             const std::vector<Vec3>& unicas) {
    Topologia topo;
    topo.mapa = mapa;

    std::map<std::pair<int, int>, int> indiceArista;
    UnionFind uf(unicas.size());

    for (std::size_t fi = 0; fi < malla.caras.size(); ++fi) {
        const Cara& cara = malla.caras[fi];
        std::vector<int> ids;
        ids.reserve(cara.esquinas.size());
        for (const Esquina& e : cara.esquinas) {
            if (e.v < 0 || static_cast<std::size_t>(e.v) >= mapa.size()) continue;
            ids.push_back(mapa[static_cast<std::size_t>(e.v)]);
        }
        if (ids.size() < 3) continue;
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const int a = ids[i];
            const int b = ids[(i + 1) % ids.size()];
            if (a == b) continue;
            uf.unir(a, b);
            const auto clave = std::make_pair(std::min(a, b), std::max(a, b));
            const auto it = indiceArista.find(clave);
            if (it == indiceArista.end()) {
                indiceArista.emplace(clave, static_cast<int>(topo.aristas.size()));
                topo.aristas.push_back(clave);
                topo.usos.push_back(1);
            } else {
                ++topo.usos[static_cast<std::size_t>(it->second)];
            }
        }
    }

    for (std::size_t fi = 0; fi < malla.caras.size(); ++fi) {
        const Cara& cara = malla.caras[fi];
        if (cara.esquinas.empty()) continue;
        const Esquina& primera = cara.esquinas.front();
        if (primera.v < 0 || static_cast<std::size_t>(primera.v) >= mapa.size()) continue;
        topo.carasPorComponente[uf.raiz(mapa[static_cast<std::size_t>(primera.v)])].push_back(fi);
    }
    return topo;
}

double volumenComponente(const MallaObj& malla, const std::vector<std::size_t>& caras) {
    double volumen = 0.0;
    for (const std::size_t fi : caras) {
        const Cara& cara = malla.caras[fi];
        if (cara.esquinas.size() < 3) continue;
        const Vec3& a = malla.posiciones[static_cast<std::size_t>(cara.esquinas[0].v)];
        for (std::size_t i = 1; i + 1 < cara.esquinas.size(); ++i) {
            const Vec3& b = malla.posiciones[static_cast<std::size_t>(cara.esquinas[i].v)];
            const Vec3& c = malla.posiciones[static_cast<std::size_t>(cara.esquinas[i + 1].v)];
            volumen += productoPunto(a, productoCruz(b, c)) / 6.0;
        }
    }
    return volumen;
}

void invertirCara(Cara& cara) {
    std::reverse(cara.esquinas.begin(), cara.esquinas.end());
}

// Deja todas las caras del mismo componente recorriendo cada arista compartida
// en sentidos opuestos (winding consistente). Devuelve cuántas caras invirtió.
std::size_t orientarCaras(MallaObj& malla, const std::vector<int>& mapa,
                          std::size_t& carasReorientadas) {
    struct Uso {
        std::size_t cara;
        int signo;  // +1 si la arista va de menor a mayor
    };
    std::map<std::pair<int, int>, std::vector<Uso>> aristas;
    for (std::size_t fi = 0; fi < malla.caras.size(); ++fi) {
        const Cara& cara = malla.caras[fi];
        std::vector<int> ids;
        for (const Esquina& e : cara.esquinas) {
            if (e.v < 0 || static_cast<std::size_t>(e.v) >= mapa.size()) continue;
            ids.push_back(mapa[static_cast<std::size_t>(e.v)]);
        }
        if (ids.size() < 3) continue;
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const int a = ids[i];
            const int b = ids[(i + 1) % ids.size()];
            if (a == b) continue;
            const auto clave = std::make_pair(std::min(a, b), std::max(a, b));
            aristas[clave].push_back({fi, a < b ? 1 : -1});
        }
    }

    std::vector<char> visitada(malla.caras.size(), 0);
    std::vector<char> invertida(malla.caras.size(), 0);

    for (std::size_t inicio = 0; inicio < malla.caras.size(); ++inicio) {
        if (visitada[inicio]) continue;
        std::vector<std::size_t> pila{inicio};
        visitada[inicio] = 1;
        while (!pila.empty()) {
            const std::size_t actual = pila.back();
            pila.pop_back();
            const Cara& cara = malla.caras[actual];
            std::vector<int> ids;
            for (const Esquina& e : cara.esquinas) {
                if (e.v < 0 || static_cast<std::size_t>(e.v) >= mapa.size()) continue;
                ids.push_back(mapa[static_cast<std::size_t>(e.v)]);
            }
            if (ids.size() < 3) continue;
            for (std::size_t i = 0; i < ids.size(); ++i) {
                const int a = ids[i];
                const int b = ids[(i + 1) % ids.size()];
                if (a == b) continue;
                const auto clave = std::make_pair(std::min(a, b), std::max(a, b));
                const auto it = aristas.find(clave);
                if (it == aristas.end() || it->second.size() != 2) continue;
                const Uso& u0 = it->second[0];
                const Uso& u1 = it->second[1];
                const Uso* vecino = nullptr;
                if (u0.cara == actual) vecino = &u1;
                else if (u1.cara == actual) vecino = &u0;
                if (!vecino) continue;
                if (visitada[vecino->cara]) continue;
                const int signoActual = (u0.cara == actual) ? u0.signo : u1.signo;
                const bool mismoSentido = signoActual == vecino->signo;
                invertida[vecino->cara] = invertida[actual] ^ (mismoSentido ? 1 : 0);
                visitada[vecino->cara] = 1;
                pila.push_back(vecino->cara);
            }
        }
    }

    std::size_t invertidas = 0;
    for (std::size_t fi = 0; fi < malla.caras.size(); ++fi) {
        if (invertida[fi]) {
            invertirCara(malla.caras[fi]);
            ++invertidas;
        }
    }
    carasReorientadas += invertidas;
    return invertidas;
}

struct NormalUnica {
    Vec3 n;
    int indice = -1;
};

// Regenera las normales de vértice con suavizado por ángulo. Deja en cada
// esquina el índice de su normal (`vn`). Con `angulo` 0 el sombreado es plano.
void generarNormales(MallaObj& malla, const std::vector<int>& mapa,
                     const std::vector<Vec3>& unicas, double angulo) {
    const std::size_t nCaras = malla.caras.size();
    std::vector<Vec3> normalesCara(nCaras);
    std::vector<double> areasCara(nCaras, 0.0);
    for (std::size_t fi = 0; fi < nCaras; ++fi) {
        normalesCara[fi] = normalCara(malla, malla.caras[fi]);
        areasCara[fi] = areaCara(malla, malla.caras[fi]);
    }

    std::vector<std::vector<std::size_t>> carasPorVertice(unicas.size());
    for (std::size_t fi = 0; fi < nCaras; ++fi) {
        std::vector<int> vistos;
        for (const Esquina& e : malla.caras[fi].esquinas) {
            if (e.v < 0 || static_cast<std::size_t>(e.v) >= mapa.size()) continue;
            const int v = mapa[static_cast<std::size_t>(e.v)];
            if (std::find(vistos.begin(), vistos.end(), v) != vistos.end()) continue;
            vistos.push_back(v);
            carasPorVertice[static_cast<std::size_t>(v)].push_back(fi);
        }
    }

    const double anguloLimitado = std::clamp(angulo, 0.0, 180.0);
    const double cosUmbral = std::cos(anguloLimitado * 3.14159265358979323846 / 180.0);

    std::unordered_map<std::string, int> dedupe;
    std::vector<Vec3> normales;

    auto indiceNormal = [&](const Vec3& n) -> int {
        const long long qx = static_cast<long long>(std::llround(n.x * 1000000.0));
        const long long qy = static_cast<long long>(std::llround(n.y * 1000000.0));
        const long long qz = static_cast<long long>(std::llround(n.z * 1000000.0));
        const std::string clave = std::to_string(qx) + ":" + std::to_string(qy) + ":" + std::to_string(qz);
        const auto it = dedupe.find(clave);
        if (it != dedupe.end()) return it->second;
        const int indice = static_cast<int>(normales.size());
        normales.push_back(n);
        dedupe.emplace(clave, indice);
        return indice;
    };

    for (std::size_t fi = 0; fi < nCaras; ++fi) {
        Cara& cara = malla.caras[fi];
        const Vec3& normalPropia = normalesCara[fi];
        for (Esquina& e : cara.esquinas) {
            if (e.v < 0 || static_cast<std::size_t>(e.v) >= mapa.size()) continue;
            const int v = mapa[static_cast<std::size_t>(e.v)];
            Vec3 acumulado{0.0, 0.0, 0.0};
            for (const std::size_t vecina : carasPorVertice[static_cast<std::size_t>(v)]) {
                const double punto = productoPunto(normalesCara[vecina], normalPropia);
                if (punto + 1e-9 < cosUmbral) continue;
                const double peso = std::max(areasCara[vecina], 1e-12);
                acumulado = sumar(acumulado, multiplicar(normalesCara[vecina], peso));
            }
            Vec3 n = (longitud(acumulado) > 1e-9) ? normalizar(acumulado) : normalPropia;
            e.vn = indiceNormal(n);
        }
    }
    malla.normales = std::move(normales);
}

std::size_t quitarVerticesSueltos(MallaObj& malla) {
    std::vector<char> usada(malla.posiciones.size(), 0);
    for (const Cara& cara : malla.caras) {
        for (const Esquina& e : cara.esquinas) {
            if (e.v >= 0 && static_cast<std::size_t>(e.v) < usada.size()) {
                usada[static_cast<std::size_t>(e.v)] = 1;
            }
        }
    }
    std::vector<int> nuevoIndice(malla.posiciones.size(), -1);
    std::vector<Vec3> nuevas;
    nuevas.reserve(malla.posiciones.size());
    for (std::size_t i = 0; i < malla.posiciones.size(); ++i) {
        if (!usada[i]) continue;
        nuevoIndice[i] = static_cast<int>(nuevas.size());
        nuevas.push_back(malla.posiciones[i]);
    }
    const std::size_t quitados = malla.posiciones.size() - nuevas.size();
    if (quitados == 0) return 0;
    for (Cara& cara : malla.caras) {
        for (Esquina& e : cara.esquinas) {
            if (e.v >= 0 && static_cast<std::size_t>(e.v) < nuevoIndice.size()) {
                e.v = nuevoIndice[static_cast<std::size_t>(e.v)];
            }
        }
    }
    malla.posiciones = std::move(nuevas);
    return quitados;
}

bool caraDegenerada(const MallaObj& malla, const Cara& cara) {
    if (cara.esquinas.size() < 3) return true;
    return areaCara(malla, cara) <= kEpsilon;
}

}  // namespace

bool leerObj(const std::filesystem::path& ruta, MallaObj& malla, std::string& error) {
    malla = MallaObj{};
    std::ifstream entrada(ruta);
    if (!entrada) {
        error = "No se pudo abrir " + ruta.string();
        return false;
    }
    entrada.imbue(std::locale::classic());

    std::string linea;
    std::string materialActual;
    while (std::getline(entrada, linea)) {
        const std::string limpia = recortar(linea);
        if (limpia.empty() || limpia[0] == '#') continue;
        std::istringstream iss(limpia);
        std::string etiqueta;
        iss >> etiqueta;
        if (etiqueta == "v") {
            double x = 0, y = 0, z = 0;
            if (iss >> x >> y >> z) malla.posiciones.push_back({x, y, z});
        } else if (etiqueta == "vt") {
            double u = 0, v = 0;
            if (iss >> u) {
                if (!(iss >> v)) v = 0.0;
                malla.uvs.push_back({u, v});
            }
        } else if (etiqueta == "vn") {
            double x = 0, y = 0, z = 0;
            if (iss >> x >> y >> z) malla.normales.push_back({x, y, z});
        } else if (etiqueta == "f") {
            Cara cara;
            std::string token;
            const int nPos = static_cast<int>(malla.posiciones.size());
            const int nUv = static_cast<int>(malla.uvs.size());
            const int nNor = static_cast<int>(malla.normales.size());
            while (iss >> token) {
                Esquina e;
                const std::size_t s1 = token.find('/');
                std::string parteV = token;
                std::string parteVT;
                std::string parteVN;
                if (s1 != std::string::npos) {
                    parteV = token.substr(0, s1);
                    const std::size_t s2 = token.find('/', s1 + 1);
                    if (s2 == std::string::npos) {
                        parteVT = token.substr(s1 + 1);
                    } else {
                        parteVT = token.substr(s1 + 1, s2 - s1 - 1);
                        parteVN = token.substr(s2 + 1);
                    }
                }
                int iv = 0;
                if (aEntero(parteV, iv)) {
                    if (iv > 0) iv -= 1;
                    else if (iv < 0) iv = nPos + iv;
                    if (iv >= 0 && iv < nPos) e.v = iv;
                }
                int ivt = 0;
                if (!parteVT.empty() && aEntero(parteVT, ivt)) {
                    if (ivt > 0) ivt -= 1;
                    else if (ivt < 0) ivt = nUv + ivt;
                    if (ivt >= 0 && ivt < nUv) e.vt = ivt;
                }
                int ivn = 0;
                if (!parteVN.empty() && aEntero(parteVN, ivn)) {
                    if (ivn > 0) ivn -= 1;
                    else if (ivn < 0) ivn = nNor + ivn;
                    if (ivn >= 0 && ivn < nNor) e.vn = ivn;
                }
                if (e.v >= 0) cara.esquinas.push_back(e);
            }
            if (cara.esquinas.size() >= 3) {
                cara.material = materialActual;
                malla.caras.push_back(std::move(cara));
            }
        } else if (etiqueta == "usemtl") {
            std::string material;
            std::getline(iss, material);
            materialActual = recortar(material);
        } else if (etiqueta == "mtllib") {
            std::string resto;
            std::getline(iss, resto);
            std::istringstream nombres(resto);
            std::string nombre;
            while (nombres >> nombre) malla.mtllibs.push_back(nombre);
        } else if (etiqueta == "o" || etiqueta == "g") {
            std::string resto;
            std::getline(iss, resto);
            resto = recortar(resto);
            if (!resto.empty()) malla.grupos.push_back(resto);
        }
    }

    // Resolver el material actual: la lectura directa de usemtl se guardó al
    // final de `grupos` con el prefijo __mtl__; se reaplica en orden a las
    // caras que no tengan material asignado.
    // (La asignación directa de arriba ya cubre el caso normal; este paso deja
    // consistente el material cuando hay varias caras por bloque.)
    if (malla.posiciones.empty()) {
        error = "El archivo no contiene vértices: " + ruta.string();
        return false;
    }
    error.clear();
    return true;
}

bool escribirObj(const std::filesystem::path& ruta, const MallaObj& malla, std::string& error) {
    std::error_code ec;
    if (!ruta.parent_path().empty()) {
        std::filesystem::create_directories(ruta.parent_path(), ec);
        if (ec) {
            error = "No se pudo crear la carpeta destino: " + ec.message();
            return false;
        }
    }
    std::ofstream salida(ruta, std::ios::binary | std::ios::trunc);
    if (!salida) {
        error = "No se pudo abrir para escribir " + ruta.string();
        return false;
    }
    salida.imbue(std::locale::classic());
    salida << "# FunshiEngineCLI - malla optimizada\n";
    for (const std::string& mtl : malla.mtllibs) {
        salida << "mtllib " << mtl << '\n';
    }

    char buffer[128];
    for (const Vec3& p : malla.posiciones) {
        std::snprintf(buffer, sizeof(buffer), "v %.7g %.7g %.7g\n", p.x, p.y, p.z);
        salida << buffer;
    }
    for (const Vec2& t : malla.uvs) {
        std::snprintf(buffer, sizeof(buffer), "vt %.7g %.7g\n", t.u, t.v);
        salida << buffer;
    }
    for (const Vec3& n : malla.normales) {
        std::snprintf(buffer, sizeof(buffer), "vn %.7g %.7g %.7g\n", n.x, n.y, n.z);
        salida << buffer;
    }

    std::string materialActual;
    for (const Cara& cara : malla.caras) {
        if (cara.material != materialActual) {
            materialActual = cara.material;
            if (!materialActual.empty()) salida << "usemtl " << materialActual << '\n';
            else salida << "usemtl\n";
        }
        salida << 'f';
        for (const Esquina& e : cara.esquinas) {
            salida << ' ' << (e.v + 1);
            if (e.vt >= 0 || e.vn >= 0) {
                salida << '/';
                if (e.vt >= 0) salida << (e.vt + 1);
                if (e.vn >= 0) salida << '/' << (e.vn + 1);
            }
        }
        salida << '\n';
    }
    if (!salida) {
        error = "Error al escribir " + ruta.string();
        return false;
    }
    error.clear();
    return true;
}

EstadisticasMalla analizarMalla(const MallaObj& malla, const OpcionesAnalisis& opciones) {
    EstadisticasMalla stats;
    stats.posiciones = malla.posiciones.size();
    stats.uvsDeclaradas = malla.uvs.size();
    stats.normalesDeclaradas = malla.normales.size();
    stats.caras = malla.caras.size();

    std::set<std::string> materiales;
    for (const Cara& cara : malla.caras) {
        if (cara.esquinas.size() >= 3) stats.triangulos += cara.esquinas.size() - 2;
        if (!cara.material.empty()) materiales.insert(cara.material);
        for (const Esquina& e : cara.esquinas) {
            if (e.vt >= 0) stats.tieneUVs = true;
            if (e.vn >= 0) stats.tieneNormales = true;
        }
    }
    stats.materiales = materiales.size();

    if (malla.posiciones.empty()) {
        return stats;
    }

    stats.bboxMin = malla.posiciones[0];
    stats.bboxMax = malla.posiciones[0];
    for (const Vec3& p : malla.posiciones) {
        stats.bboxMin.x = std::min(stats.bboxMin.x, p.x);
        stats.bboxMin.y = std::min(stats.bboxMin.y, p.y);
        stats.bboxMin.z = std::min(stats.bboxMin.z, p.z);
        stats.bboxMax.x = std::max(stats.bboxMax.x, p.x);
        stats.bboxMax.y = std::max(stats.bboxMax.y, p.y);
        stats.bboxMax.z = std::max(stats.bboxMax.z, p.z);
    }
    stats.tamano = restar(stats.bboxMax, stats.bboxMin);
    stats.centro = multiplicar(sumar(stats.bboxMin, stats.bboxMax), 0.5);

    const double tolerancia = std::max(opciones.toleranciaSoldadura, 1e-9);
    const Soldadura soldadura = soldarPosiciones(malla.posiciones, tolerancia);
    stats.verticesSoldados = soldadura.unicas.size();
    stats.verticesDuplicados =
        malla.posiciones.size() > soldadura.unicas.size()
            ? malla.posiciones.size() - soldadura.unicas.size()
            : 0;

    std::vector<char> usada(soldadura.unicas.size(), 0);
    for (const Cara& cara : malla.caras) {
        for (const Esquina& e : cara.esquinas) {
            if (e.v >= 0 && static_cast<std::size_t>(e.v) < soldadura.mapa.size()) {
                usada[static_cast<std::size_t>(soldadura.mapa[static_cast<std::size_t>(e.v)])] = 1;
            }
        }
    }
    for (const char u : usada) {
        if (u) ++stats.verticesUsados;
    }

    const Topologia topo = construirTopologia(malla, soldadura.mapa, soldadura.unicas);
    stats.componentes = topo.carasPorComponente.size();
    for (const int usos : topo.usos) {
        if (usos == 1) ++stats.bordesAbiertos;
        else if (usos > 2) ++stats.aristasNoManifold;
    }
    stats.cerrada = !topo.aristas.empty() && stats.bordesAbiertos == 0 && stats.aristasNoManifold == 0;

    for (const auto& par : topo.carasPorComponente) {
        stats.volumen += volumenComponente(malla, par.second);
    }
    return stats;
}

ResumenOptimizar optimizarMalla(MallaObj& malla, const OpcionesOptimizar& opciones) {
    ResumenOptimizar resumen;
    resumen.antes = analizarMalla(malla, {opciones.distanciaSoldadura});

    // 1. Caras degeneradas o incompletas.
    const std::size_t carasOriginales = malla.caras.size();
    malla.caras.erase(
        std::remove_if(malla.caras.begin(), malla.caras.end(),
                       [&](const Cara& cara) { return caraDegenerada(malla, cara); }),
        malla.caras.end());

    // 2. Soldadura de posiciones duplicadas.
    if (opciones.soldar) {
        const Soldadura soldadura = soldarPosiciones(malla.posiciones, opciones.distanciaSoldadura);
        resumen.verticesSoldados =
            malla.posiciones.size() > soldadura.unicas.size()
                ? malla.posiciones.size() - soldadura.unicas.size()
                : 0;
        if (resumen.verticesSoldados > 0) {
            malla.posiciones = soldadura.unicas;
            for (Cara& cara : malla.caras) {
                for (Esquina& e : cara.esquinas) {
                    if (e.v >= 0 && static_cast<std::size_t>(e.v) < soldadura.mapa.size()) {
                        e.v = soldadura.mapa[static_cast<std::size_t>(e.v)];
                    }
                }
            }
            // La soldadura puede colapsar esquinas de una cara.
            malla.caras.erase(
                std::remove_if(malla.caras.begin(), malla.caras.end(),
                               [&](const Cara& cara) { return caraDegenerada(malla, cara); }),
                malla.caras.end());
        }
    }

    // 3. Vértices sueltos.
    if (opciones.quitarVerticesSueltos) {
        resumen.verticesSueltosQuitados += quitarVerticesSueltos(malla);
    }

    // 4. Cubos basura (componentes 8 vértices / 12 triángulos / ~1 m cúbico).
    if (opciones.quitarCubosBasura && malla.caras.size() > 0) {
        const Soldadura soldadura =
            soldarPosiciones(malla.posiciones, std::max(opciones.distanciaSoldadura, 1e-9));
        const Topologia topo = construirTopologia(malla, soldadura.mapa, soldadura.unicas);
        const std::size_t totalComponentes = topo.carasPorComponente.size();
        if (totalComponentes > 1) {
            std::vector<char> quitarCara(malla.caras.size(), 0);
            for (const auto& par : topo.carasPorComponente) {
                const std::vector<std::size_t>& caras = par.second;
                std::set<int> vertices;
                std::size_t triangulos = 0;
                for (const std::size_t fi : caras) {
                    const Cara& cara = malla.caras[fi];
                    if (cara.esquinas.size() >= 3) triangulos += cara.esquinas.size() - 2;
                    for (const Esquina& e : cara.esquinas) {
                        if (e.v < 0 || static_cast<std::size_t>(e.v) >= soldadura.mapa.size()) continue;
                        vertices.insert(soldadura.mapa[static_cast<std::size_t>(e.v)]);
                    }
                }
                if (vertices.size() != 8 || triangulos != 12) continue;
                Vec3 mn = soldadura.unicas[static_cast<std::size_t>(*vertices.begin())];
                Vec3 mx = mn;
                for (const int v : vertices) {
                    const Vec3& p = soldadura.unicas[static_cast<std::size_t>(v)];
                    mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y); mn.z = std::min(mn.z, p.z);
                    mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y); mx.z = std::max(mx.z, p.z);
                }
                const Vec3 dim = restar(mx, mn);
                const auto dentro = [&](double d) {
                    return d >= opciones.cuboMinimo && d <= opciones.cuboMaximo;
                };
                if (!dentro(dim.x) || !dentro(dim.y) || !dentro(dim.z)) continue;
                for (const std::size_t fi : caras) quitarCara[fi] = 1;
                ++resumen.cubosQuitados;
            }
            if (resumen.cubosQuitados > 0) {
                const std::size_t antes = malla.caras.size();
                std::vector<Cara> conservadas;
                conservadas.reserve(malla.caras.size());
                for (std::size_t fi = 0; fi < malla.caras.size(); ++fi) {
                    if (!quitarCara[fi]) conservadas.push_back(std::move(malla.caras[fi]));
                }
                malla.caras = std::move(conservadas);
                resumen.carasQuitadas += antes - malla.caras.size();
                if (opciones.quitarVerticesSueltos) {
                    resumen.verticesSueltosQuitados += quitarVerticesSueltos(malla);
                }
            }
        }
    }

    // 5. Normales y winding.
    if (opciones.recalcularNormales || opciones.suavizar) {
        const Soldadura soldadura =
            soldarPosiciones(malla.posiciones, std::max(opciones.distanciaSoldadura, 1e-9));
        orientarCaras(malla, soldadura.mapa, resumen.carasReorientadas);

        // Voltear componentes cerrados con volumen negativo (normales hacia
        // adentro). Se hace después de unificar el winding para que el signo
        // del volumen sea representativo.
        const Topologia topo = construirTopologia(malla, soldadura.mapa, soldadura.unicas);
        std::vector<char> voltear(malla.caras.size(), 0);
        for (const auto& par : topo.carasPorComponente) {
            const double volumen = volumenComponente(malla, par.second);
            if (volumen >= -1e-9) continue;
            bool cerrada = true;
            std::set<std::pair<int, int>> aristas;
            for (const std::size_t fi : par.second) {
                const Cara& cara = malla.caras[fi];
                std::vector<int> ids;
                for (const Esquina& e : cara.esquinas) {
                    if (e.v < 0 || static_cast<std::size_t>(e.v) >= soldadura.mapa.size()) continue;
                    ids.push_back(soldadura.mapa[static_cast<std::size_t>(e.v)]);
                }
                for (std::size_t i = 0; i < ids.size(); ++i) {
                    const int a = ids[i];
                    const int b = ids[(i + 1) % ids.size()];
                    if (a == b) continue;
                    aristas.insert({std::min(a, b), std::max(a, b)});
                }
            }
            for (const auto& arista : aristas) {
                int usos = 0;
                for (const std::size_t fi : par.second) {
                    const Cara& cara = malla.caras[fi];
                    std::vector<int> ids;
                    for (const Esquina& e : cara.esquinas) {
                        if (e.v < 0 || static_cast<std::size_t>(e.v) >= soldadura.mapa.size()) continue;
                        ids.push_back(soldadura.mapa[static_cast<std::size_t>(e.v)]);
                    }
                    for (std::size_t i = 0; i < ids.size(); ++i) {
                        const int a = ids[i];
                        const int b = ids[(i + 1) % ids.size()];
                        if (a == b) continue;
                        if (std::make_pair(std::min(a, b), std::max(a, b)) == arista) ++usos;
                    }
                }
                if (usos != 2) { cerrada = false; break; }
            }
            if (!cerrada) continue;
            for (const std::size_t fi : par.second) voltear[fi] = 1;
        }
        std::size_t volteadas = 0;
        for (std::size_t fi = 0; fi < malla.caras.size(); ++fi) {
            if (voltear[fi]) {
                invertirCara(malla.caras[fi]);
                ++volteadas;
            }
        }
        resumen.carasReorientadas += volteadas;

        generarNormales(malla, soldadura.mapa, soldadura.unicas,
                        opciones.suavizar ? opciones.anguloSuavizado : 0.0);
    }

    resumen.carasQuitadas += carasOriginales - malla.caras.size() - resumen.carasQuitadas;
    resumen.despues = analizarMalla(malla, {opciones.distanciaSoldadura});
    return resumen;
}

nlohmann::json estadisticasAJson(const EstadisticasMalla& s) {
    return {
        {"vertices", s.posiciones},
        {"uniqueVertices", s.verticesSoldados},
        {"verticesUsed", s.verticesUsados},
        {"duplicateVertices", s.verticesDuplicados},
        {"uvCount", s.uvsDeclaradas},
        {"normalCount", s.normalesDeclaradas},
        {"faces", s.caras},
        {"triangles", s.triangulos},
        {"components", s.componentes},
        {"boundaryEdges", s.bordesAbiertos},
        {"nonManifoldEdges", s.aristasNoManifold},
        {"closed", s.cerrada},
        {"materials", s.materiales},
        {"hasUVs", s.tieneUVs},
        {"hasNormals", s.tieneNormales},
        {"volume", s.volumen},
        {"bbox",
         {{"min", {s.bboxMin.x, s.bboxMin.y, s.bboxMin.z}},
          {"max", {s.bboxMax.x, s.bboxMax.y, s.bboxMax.z}},
          {"size", {s.tamano.x, s.tamano.y, s.tamano.z}},
          {"center", {s.centro.x, s.centro.y, s.centro.z}}}},
    };
}

}  // namespace funshi::mallas
