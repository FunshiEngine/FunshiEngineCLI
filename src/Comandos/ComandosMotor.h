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
#ifndef FUNSHI_COMANDOS_MOTOR_H
#define FUNSHI_COMANDOS_MOTOR_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// engine.launch project=<nombre> executable=<opcional> dryRun=false: abre el
// editor en ese proyecto (--proyecto) con la carpeta de datos de la CLI, en un
// proceso aparte que sigue abierto aunque la CLI termine. Sin executable usa
// el que anoto el editor al arrancar (data.paths lo muestra).
ResultadoComando motorLanzar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_MOTOR_H
