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

nlohmann::json resultadoDe(const nlohmann::json& j) {
    return j.is_object() ? j.value("result", nlohmann::json::object()) : nlohmann::json::object();
}

bool mismaRutaDatos(const std::string& a, const fs::path& b) {
    std::error_code ec;
    return !a.empty() && fs::equivalent(fs::path(a), b, ec);
}

// Escenario: la CLI con su carpeta (por config) y el editor con otra,
// anotada en la carpeta por usuario de prueba.
struct EscenarioDatos {
    fs::path base, trabajo, usuario, cli, motor;
};

EscenarioDatos prepararEscenario(const fs::path& tmp) {
    EscenarioDatos e;
    e.base = tmp / "comandos-datos";
    e.trabajo = e.base / "trabajo";
    e.usuario = tmp / "carpeta-datos" / "usuario";  // la que fijo CliTests
    e.cli = e.base / "cli" / "FunshiEngine-DATA";
    e.motor = e.base / "motor" / "FunshiEngine-DATA";
    fs::create_directories(e.trabajo);
    fs::create_directories(e.cli / "Proyects");
    fs::create_directories(e.motor / "Proyects");
    fs::create_directories(e.usuario / "FunshiEngineGL");
    std::ofstream fh(e.usuario / "FunshiEngineGL" / "ubicacion-motor.json");
    fh << nlohmann::json{{"version", 1}, {"raizDatos", e.motor.string()}, {"ejecutable", "editor"}}
              .dump();
    return e;
}

}  // namespace

void probarComandosDatos(const fs::path& bin, const fs::path& tmp) {
    const EscenarioDatos e = prepararEscenario(tmp);
    const EntornoAislado env{bin, e.trabajo, tmp};
    fijarVariable("FUNSHI_CONFIG_DIR", (e.trabajo / ".agentes").string());
    int rc = 0;
    nlohmann::json j = env.ejecutar(
        "datos-cfg", solicitudJson("cli.config.set", {{"projectsDataDir", e.cli.string()}}), rc);
    CHECK(rc == 0, "data.*: configura la carpeta de la CLI");

    // data.paths
    j = env.ejecutar("datos-paths", solicitudJson("data.paths"), rc);
    nlohmann::json r = resultadoDe(j);
    CHECK(rc == 0 && mismaRutaDatos(r["cli"].value("root", ""), e.cli) &&
              r["cli"].value("origin", "") == "config",
          "data.paths: carpeta de la CLI y su origen");
    CHECK(r["engine"].value("found", false) && mismaRutaDatos(r["engine"].value("root", ""), e.motor) &&
              r["engine"].value("executable", "") == "editor",
          "data.paths: carpeta y ejecutable del editor");
    CHECK(!r.value("same", true), "data.paths: dice que no coinciden");

    // data.list
    fs::create_directories(e.motor / "Proyects" / "Juego" / "sub");
    {
        std::ofstream(e.motor / "Proyects" / "Juego" / "a.txt") << "hola";
        std::ofstream(e.motor / "Proyects" / "Juego" / "sub" / "b.txt") << "chau";
    }
    auto tiene = [](const nlohmann::json& entradas, const std::string& ruta) {
        for (const auto& x : entradas)
            if (x.value("path", "") == ruta) return x;
        return nlohmann::json();
    };
    j = env.ejecutar("datos-list-1",
                     solicitudJson("data.list", {{"root", "engine"}, {"path", "Proyects"}}), rc);
    r = resultadoDe(j);
    CHECK(rc == 0 && tiene(r["entries"], "Proyects/Juego").value("type", "") == "dir" &&
              tiene(r["entries"], "Proyects/Juego/a.txt").is_null(),
          "data.list: depth 1 muestra solo el primer nivel");
    j = env.ejecutar("datos-list-3",
                     solicitudJson("data.list",
                                   {{"root", "engine"}, {"path", "Proyects"}, {"depth", 3}}),
                     rc);
    r = resultadoDe(j);
    CHECK(rc == 0 && tiene(r["entries"], "Proyects/Juego/a.txt").value("size", 0) == 4 &&
              tiene(r["entries"], "Proyects/Juego/sub/b.txt").value("type", "") == "file",
          "data.list: depth 3 llega a los archivos con su tamano");
    j = env.ejecutar("datos-list-fuera", solicitudJson("data.list", {{"path", "../.."}}), rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request", "data.list: rechaza salir con ..");
    j = env.ejecutar("datos-list-abs",
                     solicitudJson("data.list", {{"path", e.motor.string()}}), rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request", "data.list: rechaza rutas absolutas");
    j = env.ejecutar("datos-list-no", solicitudJson("data.list", {{"path", "NoExiste"}}), rc);
    CHECK(rc != 0 && codigoError(j) == "path_not_found", "data.list: carpeta que no existe");
    j = env.ejecutar("datos-list-root", solicitudJson("data.list", {{"root", "otra"}}), rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request", "data.list: root desconocida");

    // data.copy
    fs::create_directories(e.cli / "Proyects" / "MiJuego" / "sub");
    std::ofstream(e.cli / "Proyects" / "MiJuego" / "a.txt") << "uno";
    std::ofstream(e.cli / "Proyects" / "MiJuego" / "sub" / "b.txt") << "dos";
    auto leer = [](const fs::path& ruta) {
        std::ifstream fh(ruta);
        return std::string((std::istreambuf_iterator<char>(fh)), std::istreambuf_iterator<char>());
    };
    const nlohmann::json copiaProyecto = {
        {"from", "cli"}, {"to", "engine"}, {"path", "Proyects/MiJuego"}};
    j = env.ejecutar("datos-copy", solicitudJson("data.copy", copiaProyecto), rc);
    r = resultadoDe(j);
    CHECK(rc == 0 && r.value("files", 0) == 2 &&
              leer(e.motor / "Proyects" / "MiJuego" / "sub" / "b.txt") == "dos",
          "data.copy: copia un proyecto de la CLI al editor");
    j = env.ejecutar("datos-copy-repite", solicitudJson("data.copy", copiaProyecto), rc);
    CHECK(rc != 0 && codigoError(j) == "destination_exists",
          "data.copy: no pisa sin overwrite");
    std::ofstream(e.cli / "Proyects" / "MiJuego" / "a.txt", std::ios::trunc) << "nuevo";
    nlohmann::json pisando = copiaProyecto;
    pisando["overwrite"] = true;
    j = env.ejecutar("datos-copy-pisa", solicitudJson("data.copy", pisando), rc);
    CHECK(rc == 0 && leer(e.motor / "Proyects" / "MiJuego" / "a.txt") == "nuevo",
          "data.copy: overwrite reemplaza");
    j = env.ejecutar("datos-copy-archivo",
                     solicitudJson("data.copy", {{"from", "engine"},
                                                 {"to", "cli"},
                                                 {"path", "Proyects/Juego/a.txt"},
                                                 {"dest", "notas/a-copia.txt"}}),
                     rc);
    CHECK(rc == 0 && leer(e.cli / "notas" / "a-copia.txt") == "hola",
          "data.copy: copia un archivo con otro nombre");
    j = env.ejecutar("datos-copy-adentro",
                     solicitudJson("data.copy", {{"from", "engine"},
                                                 {"to", "engine"},
                                                 {"path", "Proyects/Juego"},
                                                 {"dest", "Proyects/Juego/sub/copia"}}),
                     rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request",
          "data.copy: no copia una carpeta dentro de si misma");
    j = env.ejecutar("datos-copy-nombre",
                     solicitudJson("data.copy", {{"from", "cli"},
                                                 {"to", "engine"},
                                                 {"path", "Proyects/MiJuego"},
                                                 {"dest", "Proyects/Mods"}}),
                     rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request",
          "data.copy: rechaza un nombre de proyecto reservado");
    j = env.ejecutar("datos-copy-fuera",
                     solicitudJson("data.copy", {{"from", "cli"}, {"to", "engine"}, {"path", "../x"}}),
                     rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request", "data.copy: rechaza salir con ..");
    j = env.ejecutar("datos-copy-raiz",
                     solicitudJson("data.copy", {{"from", "cli"}, {"to", "engine"}, {"path", ""}}),
                     rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request",
          "data.copy: no copia la carpeta de datos entera");
}

}  // namespace pruebas_cli
