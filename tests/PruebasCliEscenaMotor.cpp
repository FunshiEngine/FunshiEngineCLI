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
// Comandos de escena que pasan por el catalogo del motor: setcomponent de
// cualquier componente (camara incluida), component.schema, camara activa,
// render con camara elegida, lanzamiento del editor y diagnostics.tail.
#include "PruebasCli.h"

#include <chrono>
#include <fstream>
#include <thread>

namespace pruebas_cli {

namespace {

nlohmann::json res(const nlohmann::json& j) {
    return j.is_object() ? j.value("result", nlohmann::json::object()) : nlohmann::json::object();
}

nlohmann::json componenteDe(const nlohmann::json& respuesta, const std::string& tipo) {
    for (const auto& c : res(respuesta)["object"].value("components", nlohmann::json::array()))
        if (c.value("typeName", "") == tipo) return c;
    return nlohmann::json();
}

nlohmann::json ajustarCamara(const EntornoAislado& env, const std::string& proyecto, int id,
                             const std::string& tipo, const std::string& campo,
                             const nlohmann::json& valor, int& rc) {
    return env.ejecutar("em-set-" + campo,
                        solicitudJson("scene.object.setcomponent", {{"project", proyecto},
                                                                    {"id", id},
                                                                    {"componentType", tipo},
                                                                    {"field", campo},
                                                                    {"value", valor}}),
                        rc);
}

// diagnostics.tail con un editor anotado en una carpeta de prueba. La
// anotacion se deja como estaba (otros grupos la usan).
void probarDiagnosticosTail(const EntornoAislado& env, const std::string& P) {
    int rc = 0;
    const fs::path anotacion = env.tmp / "carpeta-datos" / "usuario" / "FunshiEngineGL" / "ubicacion-motor.json";
    std::string previa;
    const bool habia = fs::exists(anotacion);
    if (habia) {
        std::ifstream fh(anotacion);
        previa.assign(std::istreambuf_iterator<char>(fh), std::istreambuf_iterator<char>());
    }
    const fs::path raiz = env.tmp / "editor-tail" / "FunshiEngine-DATA";
    fs::create_directories(raiz / "logs");
    fs::create_directories(anotacion.parent_path());
    std::ofstream(anotacion) << nlohmann::json{{"version", 1}, {"raizDatos", raiz.string()}, {"ejecutable", ""}}.dump();
    std::ofstream(raiz / "logs" / "FunshiEngineGL_20260101_000000.log") << "viejo\n";
    {
        std::ofstream fh(raiz / "logs" / "FunshiEngineGL_20260102_000000.log");
        for (int i = 1; i <= 120; ++i) fh << "linea " << i << "\r\n";
    }
    fs::last_write_time(raiz / "logs" / "FunshiEngineGL_20260101_000000.log",
                        fs::file_time_type::clock::now() - std::chrono::hours(24));
    std::ofstream(raiz / "logs" / "FunshiEngineGL_diagnosticos.jsonl") << "{\"a\":1}\n{\"a\":2}\n";

    nlohmann::json j = env.ejecutar("em-tail", solicitudJson("diagnostics.tail", {{"lines", 3}}), rc);
    const auto lineas = res(j).value("lines", nlohmann::json::array());
    CHECK(rc == 0 && lineas.size() == 3 && lineas[0] == "linea 118" && lineas[2] == "linea 120" &&
              res(j).value("truncated", false),
          "diagnostics.tail: ultimas lineas del log mas reciente del editor");
    j = env.ejecutar("em-tail-todo", solicitudJson("diagnostics.tail", {{"lines", 500}}), rc);
    CHECK(rc == 0 && res(j)["lines"].size() == 120 && res(j)["lines"][0] == "linea 1" &&
              !res(j).value("truncated", true),
          "diagnostics.tail: un log mas corto que lines sale entero");
    j = env.ejecutar("em-tail-diag", solicitudJson("diagnostics.tail", {{"source", "diagnostics"}}), rc);
    CHECK(rc == 0 && res(j)["lines"].size() == 2 && res(j)["lines"][1] == "{\"a\":2}",
          "diagnostics.tail: diagnosticos globales del editor");
    j = env.ejecutar("em-tail-proj", solicitudJson("diagnostics.tail", {{"source", "project"}, {"project", P}}), rc);
    CHECK(rc == 0 && res(j).value("project", "") == P, "diagnostics.tail: diagnosticos del proyecto");
    j = env.ejecutar("em-tail-x", solicitudJson("diagnostics.tail", {{"source", "otro"}}), rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "diagnostics.tail: fuente desconocida");
    j = env.ejecutar("em-tail-0", solicitudJson("diagnostics.tail", {{"lines", 0}}), rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "diagnostics.tail: lines fuera de rango");

    if (habia)
        std::ofstream(anotacion, std::ios::trunc) << previa;
    else
        fs::remove(anotacion);
}

}  // namespace

void probarEscenaMotor(const EntornoAislado& env) {
    int rc = 0;
    const std::string P = "EscenaMotor";
    env.ejecutar("em-proj", solicitudJson("project.create", {{"name", P}, {"dimension", 2}}), rc);
    nlohmann::json j = env.ejecutar(
        "em-cam", solicitudJson("scene.object.create", {{"project", P}, {"name", "Camara2"}}), rc);
    const int cam = res(j).value("id", -1);
    env.ejecutar("em-addcam", solicitudJson("scene.object.addcomponent", {{"project", P},
                                                                         {"id", cam},
                                                                         {"componentType", "CameraComponent"}}),
                 rc);
    j = env.ejecutar("em-plano", solicitudJson("scene.object.create", {{"project", P}, {"name", "Plano"}}), rc);
    const int plano = res(j).value("id", -1);

    // setcomponent por el catalogo del motor.
    j = ajustarCamara(env, P, cam, "CameraComponent", "projection", "orthographic", rc);
    CHECK(rc == 0 && res(j).value("value", "") == "Ortografica",
          "setcomponent: projection acepta el alias en ingles");
    j = ajustarCamara(env, P, cam, "Camera", "orthoSize", 12, rc);
    CHECK(rc == 0 && res(j).value("value", "") == "12" &&
              res(j).value("componentType", "") == "CameraComponent",
          "setcomponent: orthoSize con el tipo abreviado Camera");
    j = ajustarCamara(env, P, cam, "CameraComponent", "pintar", true, rc);
    CHECK(rc == 0 && res(j).value("value", "") == "true", "setcomponent: pintar de la camara");
    j = ajustarCamara(env, P, cam, "CameraComponent", "nearPlane", 0.5, rc);
    CHECK(rc == 0 && res(j).value("value", "") == "0.5", "setcomponent: nearPlane");
    j = ajustarCamara(env, P, cam, "CameraComponent", "fov", 500, rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "setcomponent: fov fuera de rango");
    j = ajustarCamara(env, P, cam, "CameraComponent", "nada", 1, rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "setcomponent: campo inexistente");
    j = ajustarCamara(env, P, plano, "CameraComponent", "fov", 60, rc);
    CHECK(rc != 0 && codigoError(j) == "component_not_found",
          "setcomponent: el objeto no tiene el componente");
    j = ajustarCamara(env, P, cam, "Inventado", "x", 1, rc);
    CHECK(rc == 2 && codigoError(j) == "unsupported", "setcomponent: componente desconocido");

    // scene.object.get muestra lo que quedo guardado.
    j = env.ejecutar("em-get", solicitudJson("scene.object.get", {{"project", P}, {"id", cam}}), rc);
    const nlohmann::json camara = componenteDe(j, "CameraComponent");
    CHECK(!camara.is_null() && camara.value("projection", "") == "orthographic" &&
              camara.value("orthoSize", 0.0) == 12.0 && camara.value("pintar", false),
          "scene.object.get: projection, orthoSize y pintar de la camara");
    CHECK(camara.contains("properties") && camara["properties"].value("nearPlane", "") == "0.5" &&
              camara["properties"].value("fov", "") == "45",
          "scene.object.get: properties con los valores del catalogo");

    // component.schema
    j = env.ejecutar("em-schema", solicitudJson("component.schema", {{"type", "camera"}}), rc);
    nlohmann::json fov, proyeccion, pintar;
    for (const auto& c : res(j).value("components", nlohmann::json::array()))
        for (const auto& f : c.value("fields", nlohmann::json::array())) {
            if (f.value("name", "") == "fov") fov = f;
            if (f.value("name", "") == "projection") proyeccion = f;
            if (f.value("name", "") == "pintar") pintar = f;
        }
    CHECK(rc == 0 && fov.value("min", 0.0) == 1.0 && fov.value("max", 0.0) == 179.0 &&
              fov.value("default", "") == "45",
          "component.schema: fov con rango y defecto");
    CHECK(proyeccion.value("allowed", nlohmann::json::array()).size() == 2 &&
              pintar.value("type", "") == "bool",
          "component.schema: valores admitidos de projection y pintar booleano");
    j = env.ejecutar("em-schema-todo", solicitudJson("component.schema"), rc);
    CHECK(rc == 0 && res(j).value("components", nlohmann::json::array()).size() > 5,
          "component.schema: sin type lista todos los componentes");
    j = env.ejecutar("em-schema-no", solicitudJson("component.schema", {{"type", "Inventado"}}), rc);
    CHECK(rc == 2 && codigoError(j) == "unsupported", "component.schema: tipo desconocido");

    // scene.camera.setActive y project.config.set
    j = env.ejecutar("em-activa", solicitudJson("scene.camera.setActive", {{"project", P}, {"id", cam}}), rc);
    j = env.ejecutar("em-cfg", solicitudJson("project.config.get", {{"project", P}}), rc);
    CHECK(rc == 0 && res(j).value("camaraActivaId", 0) == cam, "scene.camera.setActive: queda en la configuracion");
    j = env.ejecutar("em-activa-no", solicitudJson("scene.camera.setActive", {{"project", P}, {"id", plano}}), rc);
    CHECK(rc != 0 && codigoError(j) == "component_not_found", "scene.camera.setActive: objeto sin camara");
    j = env.ejecutar("em-activa-999", solicitudJson("scene.camera.setActive", {{"project", P}, {"id", 999}}), rc);
    CHECK(rc != 0 && codigoError(j) == "object_not_found", "scene.camera.setActive: objeto inexistente");
    j = env.ejecutar("em-cfgset", solicitudJson("project.config.set", {{"project", P},
                                                                     {"editor.camaraActivaId", -1},
                                                                     {"gizmoGlobal", true}}),
                     rc);
    CHECK(rc == 0 && res(j).value("camaraActivaId", 0) == -1 && res(j).value("gizmoGlobal", false),
          "project.config.set: camaraActivaId con prefijo editor. y gizmoGlobal");
    j = env.ejecutar("em-cfgset-dim", solicitudJson("project.config.set", {{"project", P}, {"dimension", 3}}), rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "project.config.set: la dimension no cambia");
    j = env.ejecutar("em-cfgset-x", solicitudJson("project.config.set", {{"project", P}, {"otra", 1}}), rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "project.config.set: clave desconocida");

    // scene.render camera= y orthoSize=
    auto render = [&](const std::string& nombre, nlohmann::json args) {
        args["project"] = P;
        args["mode"] = "2d";
        args["width"] = 320;
        args["height"] = 180;
        return env.ejecutar(nombre, solicitudJson("scene.render", args), rc);
    };
    j = render("em-render-cam", {{"camera", cam}});
    CHECK(rc == 0 && res(j)["viewport"].value("cameraId", 0) == cam &&
              res(j)["viewport"].value("orthoSize", 0.0) == 12.0,
          "scene.render: camera=<id> usa esa camara y su orthoSize");
    j = render("em-render-orto", {{"camera", cam}, {"orthoSize", 3}});
    CHECK(rc == 0 && res(j)["viewport"].value("orthoSize", 0.0) == 3.0,
          "scene.render: orthoSize reemplaza el de la camara");
    env.ejecutar("em-activa-2", solicitudJson("scene.camera.setActive", {{"project", P}, {"id", cam}}), rc);
    j = render("em-render-editor", {{"camera", "editor"}});
    CHECK(rc == 0 && res(j)["viewport"].value("cameraId", 0) == cam,
          "scene.render: camera=editor usa la camara activa del proyecto");
    j = render("em-render-plano", {{"camera", plano}});
    CHECK(rc != 0 && codigoError(j) == "component_not_found", "scene.render: camera sin CameraComponent");
    j = render("em-render-cero", {{"orthoSize", 0}});
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "scene.render: orthoSize 0 se rechaza");
    j = env.ejecutar("em-get-2", solicitudJson("scene.object.get", {{"project", P}, {"id", cam}}), rc);
    CHECK(componenteDe(j, "CameraComponent").value("orthoSize", 0.0) == 12.0,
          "scene.render: orthoSize no cambia la escena guardada");

    // engine.launch
    j = env.ejecutar("em-launch-no", solicitudJson("engine.launch", {{"project", P},
                                                                   {"executable", (env.tmp / "no-existe").string()}}),
                     rc);
    CHECK(rc != 0 && codigoError(j) == "engine_not_found", "engine.launch: ejecutable inexistente");
    j = env.ejecutar("em-launch-proj", solicitudJson("engine.launch", {{"project", "NoExiste"}}), rc);
    CHECK(rc != 0 && codigoError(j) == "invalid_project", "engine.launch: proyecto inexistente");
    const fs::path falso = env.tmp / "editor-falso" / "editor.sh";
    const fs::path marca = env.tmp / "editor-falso" / "lanzado.txt";
    fs::create_directories(falso.parent_path());
    {
        std::ofstream fh(falso);
        fh << "#!/bin/sh\necho \"$1 $2|$FUNSHI_DATA_DIR|$(pwd)\" > \"" << marca.string() << ".tmp\"\n"
           << "mv \"" << marca.string() << ".tmp\" \"" << marca.string() << "\"\n";
    }
    fs::permissions(falso, fs::perms::owner_all, fs::perm_options::add);
    j = env.ejecutar("em-launch-dry", solicitudJson("engine.launch", {{"project", P},
                                                                    {"executable", falso.string()},
                                                                    {"dryRun", true}}),
                     rc);
    CHECK(rc == 0 && !res(j).value("launched", true) && res(j)["arguments"][1] == P &&
              !res(j).value("dataRoot", "").empty(),
          "engine.launch: dryRun muestra ejecutable, --proyecto y carpeta de datos");
#ifndef _WIN32
    j = env.ejecutar("em-launch", solicitudJson("engine.launch", {{"project", P}, {"executable", falso.string()}}),
                     rc);
    for (int i = 0; i < 50 && !fs::exists(marca); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::string linea;
    if (std::ifstream fh{marca}) std::getline(fh, linea);
    CHECK(rc == 0 && res(j).value("launched", false) && res(j).value("pid", 0LL) > 0 &&
              linea.rfind("--proyecto " + P + "|" + res(j).value("dataRoot", "") + "|", 0) == 0,
          "engine.launch: el proceso arranca con --proyecto y FUNSHI_DATA_DIR de la CLI");
#endif

    probarDiagnosticosTail(env, P);
}

}  // namespace pruebas_cli
