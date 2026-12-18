/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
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
#ifndef FUNSHI_COMANDOS_ESCENAS_PROYECTO_H
#define FUNSHI_COMANDOS_ESCENAS_PROYECTO_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// scenes.list: lista las escenas registradas en Memory/Escenas.json.
ResultadoComando escenasProyectoListar(const nlohmann::json& argumentos);

// scenes.create: crea una escena nueva en Memory/Escenas.json y su estructura inicial.
ResultadoComando escenasProyectoCrear(const nlohmann::json& argumentos);

// scenes.delete: elimina una escena de Memory/Escenas.json y sus archivos locales.
ResultadoComando escenasProyectoEliminar(const nlohmann::json& argumentos);

// scenes.rename: renombra una escena en Memory/Escenas.json.
ResultadoComando escenasProyectoRenombrar(const nlohmann::json& argumentos);

// scenes.set_initial: marca la escena inicial en Memory/Escenas.json.
ResultadoComando escenasProyectoFijarInicial(const nlohmann::json& argumentos);

// scenes.validate: audita integridad de todas las escenas del proyecto.
ResultadoComando escenasProyectoValidar(const nlohmann::json& argumentos);

// scenes.duplicate: duplica una escena existente y todos sus archivos locales.
ResultadoComando escenasProyectoDuplicar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENAS_PROYECTO_H
