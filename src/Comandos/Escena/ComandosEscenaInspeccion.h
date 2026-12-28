/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.

    SPDX-License-Identifier: Apache-2.0
*/
// Comandos de medición espacial, renderizado 2D headless y simulación de escena.
#ifndef FUNSHI_COMANDOS_ESCENA_INSPECCION_H
#define FUNSHI_COMANDOS_ESCENA_INSPECCION_H

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>

#include "Nucleo/Respuesta.h"

class SceneRegistry;

namespace funshi {

// Límites y resolución del viewport efectivo de la cámara activa.
struct ViewportEscena {
    int dimension = 2;
    int widthPx = 1280;
    int heightPx = 720;
    float orthoSize = 5.0f;
    float centerX = 0.0f;
    float centerY = 0.0f;
    float minX = -8.8889f;
    float maxX = 8.8889f;
    float minY = -5.0f;
    float maxY = 5.0f;
    float pixelsPerUnitX = 72.0f;
    float pixelsPerUnitY = 72.0f;
    int cameraId = -1;
    std::string cameraName;
};

// camaraId > 0 elige la camara (si no, la activa del proyecto); orthoSize > 0
// reemplaza el de la camara.
ViewportEscena calcularViewportEscena(SceneRegistry& registro, const std::string& proyecto,
                                      int widthPx, int heightPx, int camaraId = -1,
                                      float orthoSize = 0.0f);

nlohmann::json viewportAJson(const ViewportEscena& vp);

// Calcula los límites efectivos y alertas de los sprites de la escena.
// Con estricto=false, los sprites que usan un sub-rectangulo uvRect (hoja de
// sprites) evaluan la distorsion contra la porcion visible en vez de toda la hoja.
nlohmann::json medirBoundsEscena(SceneRegistry& registro, const ViewportEscena& vp,
                                 int filtroId, bool incluirInactivos, bool soloAlertas,
                                 bool estricto = false);

// Renderiza los SpriteRenderer activos de la escena a un PNG RGBA por software.
bool renderizarEscena2DPng(SceneRegistry& registro, const ViewportEscena& vp,
                           const std::filesystem::path& destino, const float fondoRgba[4],
                           int& spritesDibujados, std::string& error,
                           bool dibujarHud = false);

// scene.viewport: límites visibles de la cámara activa en mundo y píxeles.
ResultadoComando escenaViewport(const nlohmann::json& argumentos);

// scene.bounds: AABB global, tamaño efectivo, densidad texel/píxel y alertas.
ResultadoComando escenaBounds(const nlohmann::json& argumentos);

// scene.bounds3d: AABB global 3D real de mallas (Model) y colliders (Cube/Esfere)
// con detección de desajustes entre malla visual y collider.
ResultadoComando escenaBounds3D(const nlohmann::json& argumentos);

// scene.physics.audit: audita colliders sin RigidBody, desajustes de tamaño
// entre CubeCollider y Model, y MallaCollider convexos en geometría estática.
ResultadoComando escenaFisicaAuditar(const nlohmann::json& argumentos);

// scene.overlap.audit: detecta mallas 3D (Model) solapadas o coplanares con
// riesgo de Z-fighting e informa si renderPriority resuelve la prioridad.
ResultadoComando escenaSolapamientoAuditar(const nlohmann::json& argumentos);

// scene.level.audit: auditoria espacial integral del nivel (personajes o puntos
// dentro de un collider, puertas tapadas, geometria solapada y objetos en el aire).
ResultadoComando escenaNivelAuditar(const nlohmann::json& argumentos);

// scene.collider.autofit: ajusta CubeCollider (halfExtents y offset locales sin
// escala) al AABB exacto del Model de uno o varios objetos.
ResultadoComando escenaColliderAutofit(const nlohmann::json& argumentos);

// scene.render: renderiza la escena 2D o 3D a PNG headless (sin ventana gráfica).
ResultadoComando escenaRender(const nlohmann::json& argumentos);

// scene.render3d: renderiza la escena 3D a PNG headless (camara activa o libre).
ResultadoComando escenaRender3D(const nlohmann::json& argumentos);

// scene.simulate: compila scripts, corre onStart + N frames de onUpdate y reporta.
ResultadoComando escenaSimular(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_INSPECCION_H
