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
#include "PruebasCli.h"

#include <fstream>

namespace pruebas_cli {

namespace {

// Carpeta por usuario de prueba: ahi busca la CLI la ubicacion que anota el
// editor (XDG_DATA_HOME en Linux, APPDATA en Windows).
void anotarMotor(const fs::path& usuario, const fs::path& raiz) {
    fs::create_directories(usuario / "FunshiEngineGL");
    std::ofstream fh(usuario / "FunshiEngineGL" / "ubicacion-motor.json");
    fh << nlohmann::json{{"version", 1}, {"raizDatos", raiz.string()}, {"ejecutable", ""}}.dump();
}

nlohmann::json resultado(const nlohmann::json& j) {
    return j.is_object() ? j.value("result", nlohmann::json::object()) : nlohmann::json::object();
}

bool mismaRuta(const std::string& a, const fs::path& b) {
    std::error_code ec;
    return !a.empty() && fs::equivalent(fs::path(a), b, ec);
}

}  // namespace

void probarCarpetaDatos(const fs::path& bin, const fs::path& tmp) {
    const fs::path base = tmp / "carpeta-datos";
    const fs::path trabajo = base / "trabajo";
    const fs::path usuario = base / "usuario";
    const fs::path motor = base / "motor" / "FunshiEngine-DATA";
    fs::create_directories(trabajo);
    fs::create_directories(motor / "Proyects");
    const EntornoAislado env{bin, trabajo, tmp};
    fijarVariable("FUNSHI_CONFIG_DIR", (trabajo / ".agentes").string());
    int rc = 0;

    // Sin nada: junto al ejecutable, como siempre.
    nlohmann::json j = env.ejecutar("datos-ejecutable", solicitudJson("project.list"), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "executable",
          "carpeta de datos: sin config ni editor queda junto al ejecutable");

    // El editor anoto la suya: la CLI crea el proyecto ahi.
    anotarMotor(usuario, motor);
    j = env.ejecutar("datos-motor", solicitudJson("project.create", {{"name", "DelMotor"}}), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "engine" &&
              mismaRuta(resultado(j).value("dataRoot", ""), motor),
          "carpeta de datos: usa la que anoto el editor");
    CHECK(fs::is_directory(motor / "Proyects" / "DelMotor"),
          "carpeta de datos: el proyecto queda en la carpeta del editor");
    j = env.ejecutar("datos-config-get", solicitudJson("cli.config.get"), rc);
    CHECK(rc == 0 && mismaRuta(resultado(j).value("effectivePaths", nlohmann::json::object()).value("engineDataDir", ""), motor),
          "cli.config.get: informa la carpeta del editor");

    // FUNSHI_DATA_DIR del usuario manda sobre el editor (antes se borraba).
    const fs::path entorno = base / "entorno";
    fijarVariable("FUNSHI_DATA_DIR", entorno.string());
    j = env.ejecutar("datos-entorno", solicitudJson("project.list"), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "env" &&
              mismaRuta(resultado(j).value("dataRoot", ""), entorno),
          "carpeta de datos: FUNSHI_DATA_DIR del usuario se respeta");
    fijarVariable("FUNSHI_DATA_DIR", "");

    // La configuracion manda sobre todo.
    const fs::path config = base / "config";
    fs::create_directories(config);
    j = env.ejecutar("datos-config-set",
                     solicitudJson("cli.config.set", {{"projectsDataDir", config.string()}}), rc);
    CHECK(rc == 0, "cli.config.set: projectsDataDir");
    j = env.ejecutar("datos-config", solicitudJson("project.list"), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "config" &&
              mismaRuta(resultado(j).value("dataRoot", ""), config),
          "carpeta de datos: la configuracion manda");

    // Una ruta de otro sistema no se guarda.
#ifdef _WIN32
    const std::string ajena = "/home/usuario/FunshiEngine-DATA";
#else
    const std::string ajena = "C:\\Users\\usuario\\FunshiEngine-DATA";
#endif
    j = env.ejecutar("datos-ajena", solicitudJson("cli.config.set", {{"projectsDataDir", ajena}}), rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request",
          "cli.config.set: rechaza una ruta de otro sistema operativo");
}

}  // namespace pruebas_cli
