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
#ifndef FUNSHI_COMANDOS_INPUT_ACTIONS_H
#define FUNSHI_COMANDOS_INPUT_ACTIONS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// input.actions.list: lista las acciones de entrada del proyecto.
ResultadoComando inputAccionesListar(const nlohmann::json& argumentos);

// input.action.set: crea o actualiza una accion (Digital/Eje1D/Eje2D) y sus bindings opcionales.
ResultadoComando inputAccionSet(const nlohmann::json& argumentos);

// input.action.remove: elimina una accion por nombre.
ResultadoComando inputAccionEliminar(const nlohmann::json& argumentos);

// input.binding.add: agrega un binding a una accion.
ResultadoComando inputBindingAgregar(const nlohmann::json& argumentos);

// input.binding.remove: quita un binding por indice o por (device, code).
ResultadoComando inputBindingEliminar(const nlohmann::json& argumentos);

// input.preset.apply: aplica un preset predefinido (fps | platformer2d | topdown).
ResultadoComando inputPresetAplicar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_INPUT_ACTIONS_H
