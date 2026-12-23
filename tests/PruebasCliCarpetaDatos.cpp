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

    // Sin nada: usa la raiz compartida del ecosistema (<FUNSHI_HOME>/FunshiEngine-DATA)
    // y publica registry/cli.json para autodescubrimiento de MCP/AI.
    nlohmann::json j = env.ejecutar("datos-ecosistema", solicitudJson("project.list"), rc);
    const fs::path esperadoEcosistema = usuario / "FunshiEngine" / "FunshiEngine-DATA";
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "ecosystem" &&
              mismaRuta(resultado(j).value("dataRoot", ""), esperadoEcosistema),
          "carpeta de datos: sin config ni editor usa FUNSHI_HOME/FunshiEngine-DATA");
    const nlohmann::json regCli = leerJson(usuario / "FunshiEngine" / "registry" / "cli.json");
    CHECK(regCli.is_object() && regCli.value("tool", "") == "cli" &&
              regCli.value("schemaVersion", 0) == 1,
          "carpeta de datos: registra registry/cli.json en FUNSHI_HOME");

    // FUNSHI_HOME explicito redirige la raiz compartida.
    const fs::path funshiHomeCustom = base / "funshi-home-custom";
    fijarVariable("FUNSHI_HOME", funshiHomeCustom.string());
    j = env.ejecutar("datos-funshi-home", solicitudJson("project.list"), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "ecosystem" &&
              mismaRuta(resultado(j).value("dataRoot", ""), funshiHomeCustom / "FunshiEngine-DATA"),
          "carpeta de datos: FUNSHI_HOME redirige la raiz compartida");
    fijarVariable("FUNSHI_HOME", "");

    // El editor anoto la suya: la CLI crea el proyecto ahi.
    anotarMotor(usuario, motor);
    j = env.ejecutar("datos-motor", solicitudJson("project.create", {{"name", "DelMotor"}}), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "engine" &&
              mismaRuta(resultado(j).value("dataRoot", ""), motor),
          "carpeta de datos: usa la que anoto el editor");
    CHECK(!resultado(j).contains("warning"), "carpeta de datos: con la del editor no hay aviso");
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
    CHECK(resultado(j).value("warning", "").find(motor.string()) != std::string::npos &&
              resultado(j).value("warning", "").find("FUNSHI_DATA_DIR") != std::string::npos,
          "carpeta de datos: FUNSHI_DATA_DIR vacia avisa que el editor tiene proyectos: " + j.dump());
    j = env.ejecutar("datos-entorno-sin-proyecto",
                     solicitudJson("project.config.get", {{"project", "DelMotor"}}), rc);
    CHECK(codigoError(j) == "invalid_project" &&
              j["error"].value("message", "").find(motor.string()) != std::string::npos &&
              j["error"].value("message", "").find("origen: env") != std::string::npos,
          "carpeta de datos: invalid_project dice la carpeta usada y donde esta el proyecto: " + j.dump());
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
    CHECK(resultado(j).value("warning", "").find("projectsDataDir") != std::string::npos &&
              resultado(j).value("warning", "").find(motor.string()) != std::string::npos,
          "carpeta de datos: projectsDataDir vacia avisa que el editor tiene proyectos: " + j.dump());
    j = env.ejecutar("datos-config-rutas", solicitudJson("data.paths"), rc);
    CHECK(rc == 0 && resultado(j).value("warning", "").find("projectsDataDir") != std::string::npos,
          "data.paths: incluye el aviso de carpeta sin proyectos");

    // Una ruta de otro sistema no se guarda.
#ifdef _WIN32
    const std::string ajena = "/home/usuario/FunshiEngine-DATA";
#else
    const std::string ajena = "C:\\Users\\usuario\\FunshiEngine-DATA";
#endif
    j = env.ejecutar("datos-ajena", solicitudJson("cli.config.set", {{"projectsDataDir", ajena}}), rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_request",
          "cli.config.set: rechaza una ruta de otro sistema operativo");

    // --data-dir manda sobre la configuracion guardada.
    const fs::path bandera = base / "bandera";
    fs::create_directories(bandera);
    j = env.ejecutarCon("datos-bandera", {"--data-dir", bandera.string()},
                        solicitudJson("project.list"), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "flag" &&
              mismaRuta(resultado(j).value("dataRoot", ""), bandera),
          "carpeta de datos: --data-dir manda sobre la configuracion");
    const fs::path entornoBandera = base / "entorno-bandera";
    fijarVariable("FUNSHI_DATA_DIR", entornoBandera.string());
    j = env.ejecutarCon("datos-bandera-env", {"--data-dir", bandera.string()},
                        solicitudJson("project.list"), rc);
    CHECK(rc == 0 && resultado(j).value("dataRootOrigin", "") == "flag" &&
              mismaRuta(resultado(j).value("dataRoot", ""), bandera),
          "carpeta de datos: --data-dir manda sobre FUNSHI_DATA_DIR");
    fijarVariable("FUNSHI_DATA_DIR", "");
    j = env.ejecutarCon("datos-bandera-crear", {"--data-dir", bandera.string()},
                        solicitudJson("project.create", {{"name", "ConBandera"}}), rc);
    const fs::path rutaBandera = resultado(j).value("path", std::string());
    CHECK(rc == 0 && fs::is_directory(bandera / "Proyects" / "ConBandera"),
          "carpeta de datos: --data-dir crea el proyecto en su raiz");

    // --project acepta el nombre y la ruta de la carpeta del proyecto.
    j = env.ejecutarCon("datos-proyecto-ruta", {"--data-dir", bandera.string(),
                                                "--project", rutaBandera.string()},
                        solicitudJson("project.config.get"), rc);
    CHECK(rc == 0 && resultado(j).value("name", "") == "ConBandera",
          "--project RUTA resuelve el proyecto al nombre canonico");
    j = env.ejecutarCon("datos-proyecto-nombre", {"--data-dir", bandera.string(),
                                                  "--project", "ConBandera"},
                        solicitudJson("project.config.get"), rc);
    CHECK(rc == 0 && resultado(j).value("name", "") == "ConBandera",
          "--project NOMBRE resuelve el proyecto");
    // args.project tiene prioridad sobre el flag.
    j = env.ejecutarCon("datos-proyecto-args", {"--data-dir", bandera.string(),
                                                "--project", "NoExiste"},
                        solicitudJson("project.config.get", {{"project", "ConBandera"}}), rc);
    CHECK(rc == 0 && resultado(j).value("name", "") == "ConBandera",
          "--project se ignora si la solicitud trae args.project");

#ifdef FUNSHI_CLI_TIENE_REGISTRO_PROYECTOS
    // Proyecto en una ubicacion externa fuera de Proyects/: se crea con
    // args.location, aparece en project.list y se resuelve por ruta y nombre.
    const fs::path ubicacionExterna = base / "juegos-externos";
    fs::create_directories(ubicacionExterna);
    j = env.ejecutarCon("datos-externo-crear", {"--data-dir", bandera.string()},
                        solicitudJson("project.create",
                                      {{"name", "ExternoCli"},
                                       {"dimension", 2},
                                       {"location", ubicacionExterna.string()}}),
                        rc);
    const fs::path rutaExterna = resultado(j).value("path", std::string());
    CHECK(rc == 0 && esRespuestaOk(j) &&
              mismaRuta(rutaExterna, ubicacionExterna / "ExternoCli") &&
              fs::is_directory(ubicacionExterna / "ExternoCli" / "srcExternoCli"),
          "project.create con location crea y registra el proyecto en la ubicacion externa");
    j = env.ejecutarCon("datos-externo-ruta",
                        {"--data-dir", bandera.string(), "--project", rutaExterna.string()},
                        solicitudJson("project.config.get"), rc);
    CHECK(rc == 0 && resultado(j).value("name", "") == "ExternoCli" &&
              resultado(j).value("dimension", 0) == 2,
          "--project RUTA externa resuelve proyectos registrados en proyectos.json");
#endif

    // Modo --serve-jsonl: multiples solicitudes JSONL en una sola sesion (MCP bridge).
    const fs::path entradaJsonl = tmp / "serve_jsonl.in";
    const fs::path salidaJsonl = tmp / "serve_jsonl.out";
    {
        std::ofstream in(entradaJsonl, std::ios::binary | std::ios::trunc);
        in << "{\"id\":1,\"command\":\"version\"}\n"
           << "\n"
           << "{\"id\":2,\"command\":\"project.list\"}\n"
           << "{json roto\n";
    }
    std::string cmdJsonl = "\"" + bin.string() + "\" --data-dir \"" + bandera.string() +
                           "\" --serve-jsonl < \"" + entradaJsonl.string() + "\" > \"" +
                           salidaJsonl.string() + "\" 2>&1";
#ifdef _WIN32
    // cmd.exe /c quita la primera y la ultima comilla cuando la orden empieza
    // con comillas y tiene mas de dos: la ruta del binario quedaba rota ("The
    // filename, directory name, or volume label syntax is incorrect"). Un par
    // de comillas extra alrededor de toda la orden lo evita.
    cmdJsonl = "\"" + cmdJsonl + "\"";
#endif
    const int rcJsonl = codigoSalidaSistema(std::system(cmdJsonl.c_str()));
    std::vector<nlohmann::json> lineasResp;
    {
        std::ifstream out(salidaJsonl, std::ios::binary);
        std::string linea;
        while (std::getline(out, linea)) {
            if (!linea.empty() && linea.back() == '\r') linea.pop_back();
            if (!linea.empty()) lineasResp.push_back(nlohmann::json::parse(linea, nullptr, false));
        }
    }
    CHECK(rcJsonl == 0 && lineasResp.size() == 3 &&
              esRespuestaOk(lineasResp[0]) && lineasResp[0].value("id", 0) == 1 &&
              esRespuestaOk(lineasResp[1]) && lineasResp[1].value("id", 0) == 2 &&
              !esRespuestaOk(lineasResp[2]) && codigoError(lineasResp[2]) == "invalid_json",
          "--serve-jsonl procesa varias solicitudes por linea sin abortar ante errores");
}

}  // namespace pruebas_cli
