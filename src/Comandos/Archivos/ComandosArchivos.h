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
#ifndef FUNSHI_COMANDOS_ARCHIVOS_H
#define FUNSHI_COMANDOS_ARCHIVOS_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// project.src.create: crea un archivo o directorio dentro de src/<proyecto>.
ResultadoComando proyectoSrcCrear(const nlohmann::json& argumentos);

// project.src.list: lista archivos y directorios dentro de src/<proyecto>.
ResultadoComando proyectoSrcListar(const nlohmann::json& argumentos);

// project.src.read: lee un archivo de texto dentro de src/<proyecto>.
ResultadoComando proyectoSrcLeer(const nlohmann::json& argumentos);

// project.src.write: escribe/sobrescribe un archivo de texto dentro de src/<proyecto>.
ResultadoComando proyectoSrcEscribir(const nlohmann::json& argumentos);

// project.src.patch: aplica uno o varios reemplazos exactos (target -> replacement)
// de forma atomica sobre un archivo de texto en src/<proyecto>, con compilacion opcional.
ResultadoComando proyectoSrcParchear(const nlohmann::json& argumentos);

// project.src.write_batch / scripts.create: crea o sobrescribe múltiples archivos o
// scripts en src/<proyecto> en una sola llamada, con compilación opcional.
ResultadoComando proyectoSrcEscribirLote(const nlohmann::json& argumentos);

// project.src.delete: borra un archivo o directorio dentro de src/<proyecto>.
ResultadoComando proyectoSrcBorrar(const nlohmann::json& argumentos);

// project.src.rename: renombra/mueve un archivo o directorio dentro de src/<proyecto>.
ResultadoComando proyectoSrcRenombrar(const nlohmann::json& argumentos);

// project.dir.import: importa recursivamente una carpeta origen a src/<proyecto>.
ResultadoComando proyectoDirImportar(const nlohmann::json& argumentos);

// project.fs.create: crea un directorio dentro del vfs <proyecto>/fs.
ResultadoComando proyectoFsCrear(const nlohmann::json& argumentos);

// file.create: crea un archivo dentro del vfs <proyecto>/fs.
ResultadoComando archivoCrear(const nlohmann::json& argumentos);

// project.save.get / set / clear: lee, escribe o limpia datos de guardado del
// proyecto (en disco local o en un dispositivo Android via adb run-as).
ResultadoComando proyectoSaveLeer(const nlohmann::json& argumentos);
ResultadoComando proyectoSaveEscribir(const nlohmann::json& argumentos);
ResultadoComando proyectoSaveLimpiar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ARCHIVOS_H
