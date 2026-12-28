/*
    FunshiEngineCLI - CLI de automación del motor FunshiEngineGL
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
#ifndef FUNSHI_COMANDOS_PROYECTO_H
#define FUNSHI_COMANDOS_PROYECTO_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// Manejadores de los comandos de proyecto. Cada uno recibe los argumentos ya
// extraídos de la solicitud y devuelve la respuesta con su código de salida.

// project.create: crea un proyecto nuevo y persiste su dimensión.
ResultadoComando proyectoCrear(const nlohmann::json& argumentos);

// project.list: lista todos los proyectos de la ubicación fija.
ResultadoComando proyectoListar(const nlohmann::json& argumentos);

// project.config.get: lee la configuración persistida de un proyecto.
ResultadoComando proyectoConfigLeer(const nlohmann::json& argumentos);

// project.config.set: cambia la configuracion del editor del proyecto
// (camaraActivaId, ventanaCamarasAbierta, gizmoGlobal, gizmoOperacion,
// estadoVentanas). Rechaza claves desconocidas y la dimension.
ResultadoComando proyectoConfigEscribir(const nlohmann::json& argumentos);

// project.sync (alias: project.copy_build): copia assets, escenas, binarios y
// configuracion de juego desde un proyecto origen a uno destino, preservando
// la camara del editor, imgui.ini, layout de ventanas e historial de deshacer.
ResultadoComando proyectoSincronizar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_PROYECTO_H
