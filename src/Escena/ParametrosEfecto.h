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
#ifndef FUNSHI_ESCENA_PARAMETROS_EFECTO_H
#define FUNSHI_ESCENA_PARAMETROS_EFECTO_H

#include <funshi/escena/Componentes.h>
#include <nlohmann/json.hpp>

#include <functional>
#include <string>
#include <vector>

namespace funshi {

// Parametros del shader de un EfectoPantalla en JSON:
//   {"name": "uTinte", "type": "color", "value": [1, 0, 0, 1]}
//   {"name": "uRuido", "type": "texture", "path": "Texturas/ruido.png"}
// Tipos: float, vec2, vec3, vec4, color (4 valores) y texture.

// Lee la lista; resolverRuta convierte la ruta de cada textura (la CLI la deja
// absoluta en el proyecto, como el resto de los assets de componentes).
// false con el motivo en error.
bool leerParametrosEfecto(const nlohmann::json& lista,
                          const std::function<std::string(const std::string&)>& resolverRuta,
                          std::vector<escena::ParametroEfecto>& salida, std::string& error);

// La lista en el mismo formato (rutas relativas a la raiz de assets).
nlohmann::json parametrosEfectoAJson(const std::vector<escena::ParametroEfecto>& parametros);

}  // namespace funshi

#endif  // FUNSHI_ESCENA_PARAMETROS_EFECTO_H
