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
#ifndef FUNSHI_COMANDOS_SCRIPTS_H
#define FUNSHI_COMANDOS_SCRIPTS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// script.list: lista los scripts (.cpp/.java/.rs/.kt) del proyecto de forma recursiva.
ResultadoComando scriptListar(const nlohmann::json& argumentos);

// script.compile: compila y carga cada script del proyecto de forma recursiva.
ResultadoComando scriptCompilar(const nlohmann::json& argumentos);

// script.cache.clear: purga la cache de binarios compilados de scripts (/tmp/funshi_scripts).
ResultadoComando scriptCacheLimpiar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_SCRIPTS_H
