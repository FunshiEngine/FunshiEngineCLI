/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Comandos de Pixel Art y Terrenos respaldados por FunshiEngineAssets.
#ifndef FUNSHI_COMANDOS_PIXEL_ART_H
#define FUNSHI_COMANDOS_PIXEL_ART_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// asset.pixel.render: renderiza o edita un lienzo de pixel art indexado por paleta en src/.
ResultadoComando assetPixelRender(const nlohmann::json& argumentos);

// asset.pixel.quantize: downscale pixel-perfect (8x Nearest / CellMode / Box) + cuantizacion
// a paleta + limpieza de fondo (ideal para salidas de Pixel Art XL o fotos).
ResultadoComando assetPixelQuantize(const nlohmann::json& argumentos);

// asset.pixel.palette: extrae paleta dominante Median-Cut de una imagen en src/ o devuelve presets.
ResultadoComando assetPixelPalette(const nlohmann::json& argumentos);

// asset.pixel.tileset: genera 16 variantes autotile + spritesheet 4x4 + JSON Tiled en src/.
ResultadoComando assetPixelTileset(const nlohmann::json& argumentos);

// asset.pixel.generate: delega generacion de pixel art por IA al worker headless de
// FunshiEngineAI (`--asset-worker`, descubierto via FUNSHI_HOME/registry/ai.json).
ResultadoComando assetPixelGenerate(const nlohmann::json& argumentos);

// asset.terrain.generate: genera un terreno procedural .ftern (+ previews opcionales) en src/.
ResultadoComando assetTerrainGenerate(const nlohmann::json& argumentos);

// asset.terrain.info: describe un archivo .ftern de src/.
ResultadoComando assetTerrainInfo(const nlohmann::json& argumentos);

// asset.terrain.resize: redimensiona un terreno .ftern en src/.
ResultadoComando assetTerrainResize(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_PIXEL_ART_H
