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
// Camara activa del proyecto (editor.camaraActivaId de su configuracion).
#ifndef FUNSHI_COMANDOS_ESCENA_CAMARA_H
#define FUNSHI_COMANDOS_ESCENA_CAMARA_H

#include <nlohmann/json.hpp>

#include <string>

#include "Nucleo/Respuesta.h"

class SceneRegistry;

namespace funshi {

// args.camera de scene.render: el id de un objeto con CameraComponent, o
// "editor" / "active" (la camara activa del proyecto, desde la que mira el
// editor). `id` queda en -1 si no vino o el proyecto no tiene camara activa.
// false con codigo y motivo si el id no es una camara de la escena.
bool camaraParaRender(SceneRegistry& registro, const std::string& proyecto,
                      const nlohmann::json& argumentos, int& id, std::string& codigo,
                      std::string& error);

// true si `id` es -1 (ninguna: se usa la primera camara activa de la escena)
// o un objeto de la escena con CameraComponent; si no, false con el codigo
// (object_not_found o component_not_found) y el motivo. `nombre` recibe el
// nombre del objeto.
bool validarCamaraActiva(const std::string& proyecto, int id, std::string& nombre,
                         std::string& codigo, std::string& error);

// scene.camera.setActive id=<objeto con camara|-1>: la camara que usan el
// editor al abrir el proyecto, el juego exportado y scene.render.
ResultadoComando escenaCamaraActivar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_CAMARA_H
