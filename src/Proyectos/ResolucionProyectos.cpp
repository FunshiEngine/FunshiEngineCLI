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
#include "Proyectos/ResolucionProyectos.h"

#include "Proyectos/CarpetaDatos.h"

#include <Configuracion/ProjectPaths.h>
#ifdef FUNSHI_CLI_TIENE_REGISTRO_PROYECTOS
#include <Configuracion/Proyecto/RegistroProyectos.h>
#endif

#include <filesystem>

namespace funshi {

namespace fs = std::filesystem;

namespace {

// Estructura minima de un proyecto: sus carpetas Memory y src. El motor ya no
// expone esta comprobacion (la hace sobre la ruta registrada), asi que la CLI
// la resuelve con las mismas rutas que usa para leer y escribir el proyecto.
bool estructuraProyectoValida(const std::string& nombre) {
    std::error_code ec;
    return fs::is_directory(ProjectPaths::directorioMemory(nombre), ec) &&
           fs::is_directory(ProjectPaths::directorioSrc(nombre), ec);
}

}  // namespace

bool resolverProyecto(const std::string& ruta,
                      ProjectManager::Proyecto& proyecto,
                      std::string& error) {
    if (ruta.empty()) {
        error = "La ruta del proyecto esta vacia";
        return false;
    }

    std::error_code ec;
    const fs::path recibida = fs::weakly_canonical(fs::absolute(ruta, ec), ec);
    if (ec || !fs::is_directory(recibida, ec) || ec) {
        error = "El proyecto indicado no existe o no es un directorio";
        return false;
    }

#ifdef FUNSHI_CLI_TIENE_REGISTRO_PROYECTOS
    // 1) Coincidencia directa en el registro persistente proyectos.json
    //    (soporta proyectos en cualquier ubicacion del disco).
    if (auto entrada = RegistroProyectos::buscarPorRuta(recibida.string())) {
        if (!estructuraProyectoValida(entrada->nombre)) {
            error = "El directorio no contiene la estructura de un proyecto Funshi";
            return false;
        }
        const auto encontrado = ProjectManager::buscarProyecto(entrada->nombre);
        if (!encontrado) {
            error = "No se pudo abrir el proyecto";
            return false;
        }
        proyecto = *encontrado;
        return true;
    }
#endif

    // 2) Respaldo por nombre de carpeta (proyectos bajo Proyects/ o registrados
    //    con el mismo nombre de directorio).
    const fs::path nombrePath = recibida.filename();
    const std::string nombre = nombrePath.string();
    if (!ProjectPaths::esNombreValido(nombre) || nombre == "." || nombre == "..") {
        error = "La ruta no identifica un proyecto valido";
        return false;
    }

    const fs::path esperado = fs::weakly_canonical(
        fs::path(ProjectPaths::directorioProyecto(nombre)), ec);
    if (ec) {
        error = "No se pudo resolver la ruta del proyecto";
        return false;
    }
    const bool mismaCarpeta = fs::equivalent(esperado, recibida, ec);
    if (ec || !mismaCarpeta) {
        error = "El directorio no corresponde a un proyecto registrado del motor";
        return false;
    }
    if (!estructuraProyectoValida(nombre)) {
        error = "El directorio no contiene la estructura de un proyecto Funshi";
        return false;
    }

    const auto encontrado = ProjectManager::buscarProyecto(nombre);
    if (!encontrado) {
        error = "No se pudo abrir el proyecto";
        return false;
    }
    proyecto = *encontrado;
    return true;
}

bool resolverProyectoPorNombre(const std::string& nombre,
                               ProjectManager::Proyecto& proyecto,
                               std::string& error) {
    if (!ProjectPaths::esNombreValido(nombre) || nombre == "." || nombre == "..") {
        error = "El nombre del proyecto no es valido";
        return false;
    }
    if (!estructuraProyectoValida(nombre)) {
        error = "El proyecto no existe o no tiene estructura valida";
        return false;
    }
    const auto encontrado = ProjectManager::buscarProyecto(nombre);
    if (!encontrado) {
        error = "No se pudo abrir el proyecto";
        return false;
    }
    proyecto = *encontrado;
    return true;
}

bool resolverProyectoPorNombreODirectorio(std::string& nombre,
                                          ProjectManager::Proyecto& proyecto,
                                          std::string& error) {
    // Primero por nombre (lo habitual). Si no existe, se acepta una ruta al
    // directorio del proyecto. En ambos casos se devuelve el nombre canónico.
    std::string errorRuta;
    if (resolverProyectoPorNombre(nombre, proyecto, error)) {
        nombre = proyecto.nombre;
        return true;
    }
    if (resolverProyecto(nombre, proyecto, errorRuta)) {
        nombre = proyecto.nombre;
        return true;
    }
    // La ruta da el motivo más concreto cuando el valor la parece.
    if (!errorRuta.empty()) error = errorRuta;
    // Qué carpeta de datos se usó y, si está vacía y otra tiene proyectos, el aviso.
    error = conCarpetaDatos(error);
    return false;
}

}  // namespace funshi
