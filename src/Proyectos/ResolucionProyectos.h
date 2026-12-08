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
#ifndef FUNSHI_PROYECTOS_RESOLUCION_H
#define FUNSHI_PROYECTOS_RESOLUCION_H

#include <Configuracion/ProjectManager.h>

#include <string>

namespace funshi {

// Resuelve una ruta a un proyecto y valida que viva bajo la ubicación fija.
// `error` recibe el motivo técnico si la resolución falla.
bool resolverProyecto(const std::string& ruta,
                      ProjectManager::Proyecto& proyecto,
                      std::string& error);

// Resuelve un proyecto por su nombre dentro de la ubicación fija.
bool resolverProyectoPorNombre(const std::string& nombre,
                               ProjectManager::Proyecto& proyecto,
                               std::string& error);

// Acepta un nombre o una ruta al directorio del proyecto. Si resuelve, deja
// `nombre` con el nombre canónico (el que usan ProjectPaths y los comandos).
bool resolverProyectoPorNombreODirectorio(std::string& nombre,
                                          ProjectManager::Proyecto& proyecto,
                                          std::string& error);

}  // namespace funshi

#endif  // FUNSHI_PROYECTOS_RESOLUCION_H
