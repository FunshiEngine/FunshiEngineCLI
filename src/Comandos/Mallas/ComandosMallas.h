/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Comandos de mallas 3D headless: inspeccionar, optimizar, exportar, generar
// miniaturas y detectar assets huérfanos. No abren OpenGL: leen y escriben OBJ
// como archivo de texto y rasterizan en CPU.
#ifndef FUNSHI_COMANDOS_MALLAS_H
#define FUNSHI_COMANDOS_MALLAS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// asset.mesh.info: métricas de un .obj (vértices, triángulos, componentes,
// bordes abiertos, no-manifold, bbox, volumen) y advertencias.
ResultadoComando assetMeshInfo(const nlohmann::json& argumentos);

// asset.mesh.animations: inspecciona huesos, clips esqueléticos, duraciones y
// detección de root-motion de un modelo .glb/.gltf/.fbx/.dae.
ResultadoComando assetMeshAnimations(const nlohmann::json& argumentos);

// asset.mesh.optimize: suelda vértices, quita vértices sueltos y cubos de
// basura, unifica el winding y regenera normales suavizadas. Acepta path,
// paths[] o all=true; devuelve un informe antes/después por archivo.
ResultadoComando assetMeshOptimize(const nlohmann::json& argumentos);

// asset.mesh.export: escribe una copia normalizada del OBJ (escala, centrado,
// soldadura y normales opcionales) en otra ruta de src/.
ResultadoComando assetMeshExport(const nlohmann::json& argumentos);

// asset.thumbnail: rasteriza un .obj a PNG (32..2048 px).
ResultadoComando assetThumbnail(const nlohmann::json& argumentos);

// asset.orphans: lista assets de src/ que ningún objeto, prefab ni asset
// referencia.
ResultadoComando assetOrphans(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_MALLAS_H
