/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Mallas/ThumbnailMalla.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>

namespace funshi::mallas {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Punto3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Punto3 restar(const Punto3& a, const Punto3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Punto3 sumar(const Punto3& a, const Punto3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Punto3 multiplicar(const Punto3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double punto(const Punto3& a, const Punto3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Punto3 cruz(const Punto3& a, const Punto3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double longitud(const Punto3& a) { return std::sqrt(punto(a, a)); }
Punto3 normalizar(const Punto3& a) {
    const double l = longitud(a);
    if (l < 1e-12) return {0.0, 1.0, 0.0};
    return {a.x / l, a.y / l, a.z / l};
}

Punto3 convertir(const Vec3& v) { return {v.x, v.y, v.z}; }

struct Rotacion {
    double ca = 1.0, sa = 0.0, ce = 1.0, se = 0.0;

    Punto3 aplicar(const Punto3& p) const {
        const double x = p.x * ca + p.z * sa;
        const double z = -p.x * sa + p.z * ca;
        const double y = p.y * ce - z * se;
        const double z2 = p.y * se + z * ce;
        return {x, y, z2};
    }

    Punto3 aplicarDireccion(const Punto3& p) const {
        return aplicar(p);
    }
};

std::uint8_t aByte(double v) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(v * 255.0), 0L, 255L));
}

void pintarFondo(std::vector<std::uint8_t>& pixeles, int ancho, int alto,
                 const recursos::ColorRgba& fondo) {
    for (int y = 0; y < alto; ++y) {
        // Degradado vertical sutil para que el modelo no flote en un color plano.
        const double t = (alto > 1) ? static_cast<double>(y) / (alto - 1) : 0.0;
        const double factor = 0.78 + 0.34 * t;
        const std::uint8_t r = aByte(fondo.r * factor);
        const std::uint8_t g = aByte(fondo.g * factor);
        const std::uint8_t b = aByte(fondo.b * factor);
        for (int x = 0; x < ancho; ++x) {
            const std::size_t i = (static_cast<std::size_t>(y) * ancho + x) * 4;
            pixeles[i + 0] = r;
            pixeles[i + 1] = g;
            pixeles[i + 2] = b;
            pixeles[i + 3] = 255;
        }
    }
}

void reducir(const std::vector<std::uint8_t>& origen, int anchoOrigen, int altoOrigen,
             int factor, std::vector<std::uint8_t>& destino, int ancho, int alto) {
    destino.assign(static_cast<std::size_t>(ancho) * alto * 4, 0);
    if (factor <= 1) {
        destino = origen;
        return;
    }
    for (int y = 0; y < alto; ++y) {
        for (int x = 0; x < ancho; ++x) {
            unsigned int r = 0, g = 0, b = 0, a = 0;
            for (int dy = 0; dy < factor; ++dy) {
                for (int dx = 0; dx < factor; ++dx) {
                    const int ox = x * factor + dx;
                    const int oy = y * factor + dy;
                    if (ox >= anchoOrigen || oy >= altoOrigen) continue;
                    const std::size_t i =
                        (static_cast<std::size_t>(oy) * anchoOrigen + ox) * 4;
                    r += origen[i + 0];
                    g += origen[i + 1];
                    b += origen[i + 2];
                    a += origen[i + 3];
                }
            }
            const unsigned int n = static_cast<unsigned int>(factor * factor);
            const std::size_t i = (static_cast<std::size_t>(y) * ancho + x) * 4;
            destino[i + 0] = static_cast<std::uint8_t>(r / n);
            destino[i + 1] = static_cast<std::uint8_t>(g / n);
            destino[i + 2] = static_cast<std::uint8_t>(b / n);
            destino[i + 3] = static_cast<std::uint8_t>(a / n);
        }
    }
}

}  // namespace

bool renderizarMiniatura(const MallaObj& malla, const OpcionesMiniatura& opciones,
                         std::vector<std::uint8_t>& pixeles, std::string& error) {
    if (malla.posiciones.empty() || malla.caras.empty()) {
        error = "La malla no tiene vértices o caras para dibujar";
        return false;
    }
    const int ancho = std::clamp(opciones.ancho, 16, 2048);
    const int alto = std::clamp(opciones.alto, 16, 2048);
    const int factor = (ancho <= 512 && alto <= 512) ? 2 : 1;
    const int anchoOrigen = ancho * factor;
    const int altoOrigen = alto * factor;

    // Centro y tamaño de la malla, para rotar alrededor de su centro.
    Vec3 mn = malla.posiciones[0];
    Vec3 mx = malla.posiciones[0];
    for (const Vec3& p : malla.posiciones) {
        mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y); mn.z = std::min(mn.z, p.z);
        mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y); mx.z = std::max(mx.z, p.z);
    }
    const Punto3 centro{(mn.x + mx.x) * 0.5, (mn.y + mx.y) * 0.5, (mn.z + mx.z) * 0.5};

    Rotacion rotacion;
    const double az = opciones.azimut * kPi / 180.0;
    const double el = opciones.elevacion * kPi / 180.0;
    rotacion.ca = std::cos(az);
    rotacion.sa = std::sin(az);
    rotacion.ce = std::cos(el);
    rotacion.se = std::sin(el);

    std::vector<Punto3> proyectados;
    proyectados.reserve(malla.posiciones.size());
    double minX = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();
    for (const Vec3& original : malla.posiciones) {
        const Punto3 p = rotacion.aplicar(restar(convertir(original), centro));
        proyectados.push_back(p);
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    const double rangoX = std::max(maxX - minX, 1e-9);
    const double rangoY = std::max(maxY - minY, 1e-9);
    const double margen = 0.90;
    double ajuste = std::min(anchoOrigen * margen / rangoX, altoOrigen * margen / rangoY);
    if (!(ajuste > 0.0) || !std::isfinite(ajuste)) ajuste = 1.0;
    if (opciones.zoom > 0.0) ajuste *= opciones.zoom;

    const double centroPantallaX = anchoOrigen * 0.5;
    const double centroPantallaY = altoOrigen * 0.5;
    const double centroModeloX = (minX + maxX) * 0.5;
    const double centroModeloY = (minY + maxY) * 0.5;

    std::vector<std::uint8_t> origen(static_cast<std::size_t>(anchoOrigen) * altoOrigen * 4, 0);
    pintarFondo(origen, anchoOrigen, altoOrigen, opciones.fondo);

    std::vector<float> zbuffer(static_cast<std::size_t>(anchoOrigen) * altoOrigen,
                               -std::numeric_limits<float>::infinity());

    const Punto3 luz = normalizar({0.45, 0.72, 0.53});

    auto proyectar = [&](const Punto3& p) {
        const double sx = centroPantallaX + (p.x - centroModeloX) * ajuste;
        const double sy = centroPantallaY - (p.y - centroModeloY) * ajuste;
        return Punto3{sx, sy, p.z};
    };

    std::vector<Punto3> pantalla;
    pantalla.reserve(malla.posiciones.size());
    for (const Punto3& p : proyectados) pantalla.push_back(proyectar(p));

    for (const Cara& cara : malla.caras) {
        if (cara.esquinas.size() < 3) continue;
        // Normal de Nuevaell para la iluminación.
        Punto3 normal{0.0, 0.0, 0.0};
        for (std::size_t i = 0; i < cara.esquinas.size(); ++i) {
            const int ia = cara.esquinas[i].v;
            const int ib = cara.esquinas[(i + 1) % cara.esquinas.size()].v;
            if (ia < 0 || ib < 0) continue;
            const Punto3 a = restar(convertir(malla.posiciones[static_cast<std::size_t>(ia)]), centro);
            const Punto3 b = restar(convertir(malla.posiciones[static_cast<std::size_t>(ib)]), centro);
            normal.x += (a.y - b.y) * (a.z + b.z);
            normal.y += (a.z - b.z) * (a.x + b.x);
            normal.z += (a.x - b.x) * (a.y + b.y);
        }
        normal = normalizar(rotacion.aplicarDireccion(normal));
        const double lambert = std::abs(punto(normal, luz));
        const double brillo = 0.22 + 0.78 * lambert;
        const std::uint8_t r = aByte(opciones.color.r * brillo);
        const std::uint8_t g = aByte(opciones.color.g * brillo);
        const std::uint8_t b = aByte(opciones.color.b * brillo);

        for (std::size_t i = 1; i + 1 < cara.esquinas.size(); ++i) {
            const int i0 = cara.esquinas[0].v;
            const int i1 = cara.esquinas[i].v;
            const int i2 = cara.esquinas[i + 1].v;
            if (i0 < 0 || i1 < 0 || i2 < 0) continue;
            if (static_cast<std::size_t>(i0) >= pantalla.size() ||
                static_cast<std::size_t>(i1) >= pantalla.size() ||
                static_cast<std::size_t>(i2) >= pantalla.size()) {
                continue;
            }
            const Punto3 a = pantalla[static_cast<std::size_t>(i0)];
            const Punto3 b2 = pantalla[static_cast<std::size_t>(i1)];
            const Punto3 c = pantalla[static_cast<std::size_t>(i2)];

            const double area = (b2.x - a.x) * (c.y - a.y) - (b2.y - a.y) * (c.x - a.x);
            if (std::abs(area) < 1e-9) continue;

            const int minPx = std::max(0, static_cast<int>(std::floor(std::min({a.x, b2.x, c.x}))));
            const int maxPx = std::min(anchoOrigen - 1, static_cast<int>(std::ceil(std::max({a.x, b2.x, c.x}))));
            const int minPy = std::max(0, static_cast<int>(std::floor(std::min({a.y, b2.y, c.y}))));
            const int maxPy = std::min(altoOrigen - 1, static_cast<int>(std::ceil(std::max({a.y, b2.y, c.y}))));
            for (int py = minPy; py <= maxPy; ++py) {
                for (int px = minPx; px <= maxPx; ++px) {
                    const double sampleX = px + 0.5;
                    const double sampleY = py + 0.5;
                    const double w0 = ((b2.x - sampleX) * (c.y - sampleY) -
                                       (b2.y - sampleY) * (c.x - sampleX)) / area;
                    const double w1 = ((c.x - sampleX) * (a.y - sampleY) -
                                       (c.y - sampleY) * (a.x - sampleX)) / area;
                    const double w2 = 1.0 - w0 - w1;
                    if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
                    const double z = w0 * a.z + w1 * b2.z + w2 * c.z;
                    const std::size_t idx = static_cast<std::size_t>(py) * anchoOrigen + px;
                    if (z <= zbuffer[idx]) continue;
                    zbuffer[idx] = static_cast<float>(z);
                    const std::size_t i4 = idx * 4;
                    origen[i4 + 0] = r;
                    origen[i4 + 1] = g;
                    origen[i4 + 2] = b;
                    origen[i4 + 3] = 255;
                }
            }
        }
    }

    if (factor > 1) {
        reducir(origen, anchoOrigen, altoOrigen, factor, pixeles, ancho, alto);
    } else {
        pixeles = std::move(origen);
    }
    error.clear();
    return true;
}

bool guardarMiniatura(const MallaObj& malla, const std::filesystem::path& destino,
                      const OpcionesMiniatura& opciones, std::string& error) {
    std::vector<std::uint8_t> pixeles;
    if (!renderizarMiniatura(malla, opciones, pixeles, error)) return false;
    std::error_code ec;
    if (!destino.parent_path().empty()) {
        std::filesystem::create_directories(destino.parent_path(), ec);
        if (ec) {
            error = "No se pudo crear la carpeta destino: " + ec.message();
            return false;
        }
    }
    const int ancho = std::clamp(opciones.ancho, 16, 2048);
    const int alto = std::clamp(opciones.alto, 16, 2048);
    if (!recursos::guardarPngRgba(destino, ancho, alto, pixeles.data(), error)) {
        return false;
    }
    return true;
}

}  // namespace funshi::mallas
