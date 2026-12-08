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
#ifndef FUNSHI_PROYECTOS_CARPETADATOS_H
#define FUNSHI_PROYECTOS_CARPETADATOS_H

#include <string>

namespace funshi {

// De donde sale la carpeta de datos (FunshiEngine-DATA) de la CLI.
enum class OrigenCarpetaDatos {
    Bandera,     // --data-dir de la linea de comandos (maxima prioridad)
    Config,      // projectsDataDir de la configuracion de la CLI
    Entorno,     // FUNSHI_DATA_DIR puesto por el usuario antes de arrancar
    Motor,       // la que anoto el editor al arrancar (ubicacion-motor.json)
    Ejecutable,  // junto al ejecutable de la CLI (el valor del motor si no hay nada)
};

struct CarpetaDatos {
    std::string raiz;  // vacia con Ejecutable: la resuelve ProjectPaths
    OrigenCarpetaDatos origen = OrigenCarpetaDatos::Ejecutable;
    std::string aviso;  // por que se descarto una opcion (ruta de otro sistema)
};

// Orden: configuracion > entorno > editor > junto al ejecutable. Una ruta de
// la configuracion que es de otro sistema operativo (/home/... en Windows o
// C:\... en Linux) se descarta con aviso: si no, se crearia una carpeta
// equivocada (C:\home\...). Pura: no toca el entorno.
CarpetaDatos elegirCarpetaDatos(const std::string& config, const std::string& entorno,
                                const std::string& motor);

// true si la ruta es absoluta en otro sistema operativo.
bool esRutaDeOtroSistema(const std::string& ruta);

const char* nombreOrigen(OrigenCarpetaDatos origen);

// Fija la raiz pedida con --data-dir. Tiene prioridad sobre la configuracion,
// FUNSHI_DATA_DIR y la carpeta del editor. Debe llamarse antes de
// aplicarCarpetaDatos.
void fijarCarpetaDatosForzada(const std::string& ruta);

// Decide con la configuracion dada, el FUNSHI_DATA_DIR que tenia el proceso al
// arrancar y la ubicacion anotada por el editor, y deja FUNSHI_DATA_DIR listo
// para ProjectPaths. Devuelve la eleccion (tambien queda en carpetaDatosActual).
CarpetaDatos aplicarCarpetaDatos(const std::string& config);

// La ultima eleccion de aplicarCarpetaDatos en este proceso.
const CarpetaDatos& carpetaDatosActual();

// Carpeta de datos anotada por el editor (vacia si no hay o ya no existe).
std::string carpetaDatosDelMotor();

}  // namespace funshi

#endif  // FUNSHI_PROYECTOS_CARPETADATOS_H
