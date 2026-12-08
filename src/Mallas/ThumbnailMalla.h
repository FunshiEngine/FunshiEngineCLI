/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Miniatura PNG de una malla OBJ, sin OpenGL: se rasteriza en CPU con z-buffer
// y sombreado plano, y se codifica con el escritor PNG de FunshiEngineAssets.
#ifndef FUNSHI_MALLAS_THUMBNAIL_MALLA_H
#define FUNSHI_MALLAS_THUMBNAIL_MALLA_H

#include "Mallas/MallaObj.h"

#include <funshi_assets/ImagenesAsset.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace funshi::mallas {

struct OpcionesMiniatura {
    int ancho = 256;
    int alto = 256;
    recursos::ColorRgba fondo{0.11f, 0.12f, 0.15f, 1.0f};
    recursos::ColorRgba color{0.78f, 0.81f, 0.88f, 1.0f};
    // Ángulos de la cámara alrededor del modelo (grados).
    double azimut = 35.0;
    double elevacion = 22.0;
    // 0 = encuadre automático; > 0 multiplica ese encuadre.
    double zoom = 1.0;
};

// Rasteriza la malla en un buffer RGBA8 (fila 0 arriba).
bool renderizarMiniatura(const MallaObj& malla, const OpcionesMiniatura& opciones,
                         std::vector<std::uint8_t>& pixeles, std::string& error);

// Rasteriza y escribe el PNG en `destino` (crea la carpeta).
bool guardarMiniatura(const MallaObj& malla, const std::filesystem::path& destino,
                      const OpcionesMiniatura& opciones, std::string& error);

}  // namespace funshi::mallas

#endif  // FUNSHI_MALLAS_THUMBNAIL_MALLA_H
