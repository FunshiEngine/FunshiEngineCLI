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
#ifndef FUNSHI_COMANDOS_ESCENAS_H
#define FUNSHI_COMANDOS_ESCENAS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// Escenas del proyecto (índice <Memory>/Escenas.json, el mismo del panel
// Escenas del editor). args.scene elige una por id o nombre.

// scene.list: escenas del proyecto en orden, con cuál es la inicial y si ya
// tienen algo guardado.
ResultadoComando escenaListar(const nlohmann::json& argumentos);

// scene.create: agrega una escena (args.name) con lo mismo que siembra el
// editor en una escena nueva (grilla y cámara) y la guarda.
ResultadoComando escenaCrear(const nlohmann::json& argumentos);

// scene.rename: cambia el nombre (args.name) de la escena args.scene.
ResultadoComando escenaRenombrar(const nlohmann::json& argumentos);

// scene.delete: saca la escena args.scene del índice y borra sus archivos.
// La última escena del proyecto no se borra.
ResultadoComando escenaBorrar(const nlohmann::json& argumentos);

// scene.setinitial: la escena args.scene pasa a ser con la que arranca el juego.
ResultadoComando escenaMarcarInicial(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENAS_H
