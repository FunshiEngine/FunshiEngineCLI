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
#include "Comandos/ComandosDatos.h"

#include <Configuracion/ProjectPaths.h>
#include <Configuracion/UbicacionMotor.h>

#include <filesystem>
#include <system_error>

#include "Proyectos/CarpetaDatos.h"

namespace funshi {

namespace fs = std::filesystem;

namespace {

bool mismaCarpeta(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return false;
    std::error_code ec;
    const bool iguales = fs::equivalent(fs::path(a), fs::path(b), ec);
    return !ec && iguales;
}

}  // namespace

ResultadoComando datosRutas(const nlohmann::json&) {
    const std::string cli = ProjectPaths::directorioBase();
    UbicacionMotor::Datos motor;
    const bool hayMotor = UbicacionMotor::leer(UbicacionMotor::archivoPorDefecto(), motor);
    nlohmann::json resultado = {
        {"cli", {{"root", cli}, {"origin", nombreOrigen(carpetaDatosActual().origen)}}},
        {"engine",
         {{"found", hayMotor},
          {"root", hayMotor ? motor.raizDatos : std::string()},
          {"executable", hayMotor ? motor.ejecutable : std::string()},
          {"recordFile", UbicacionMotor::archivoPorDefecto()}}},
        {"same", hayMotor && mismaCarpeta(cli, motor.raizDatos)},
    };
    if (!carpetaDatosActual().aviso.empty()) resultado["warning"] = carpetaDatosActual().aviso;
    return ResultadoComando::exito(std::move(resultado));
}

}  // namespace funshi
