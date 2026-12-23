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
#ifndef FUNSHI_COMANDOS_RENDIMIENTO_H
#define FUNSHI_COMANDOS_RENDIMIENTO_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// Interruptores de rendimiento del juego (<Proyecto>/Memory/Rendimiento.json),
// con ConfigRendimiento del motor: las mismas claves, perfiles y rangos que la
// ventana Rendimiento del editor.

// project.performance.get: la configuracion efectiva (con valores por defecto).
ResultadoComando proyectoRendimientoLeer(const nlohmann::json& argumentos);

// project.performance.set: aplica un perfil y/o valores "grupo.clave" y guarda.
ResultadoComando proyectoRendimientoEscribir(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_RENDIMIENTO_H
