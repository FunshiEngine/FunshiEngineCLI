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
        std::ofstream fh(raiz / "logs" / "FunshiEngineGL_20260102_000000.log", std::ios::binary);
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

    // Payload completo de componentes en scene.object.create/addcomponent.
    j = env.ejecutar("em-payload", solicitudJson("scene.object.create", {
        {"project", P}, {"name", "Payload"},
        {"components",
         {{{"componentType", "SpriteRenderer"},
           {"uvRect", {0.25, 0.0, 0.5, 1.0}},
           {"size", {2.0, 1.0}},
           {"flipX", true}},
          {{"componentType", "CameraComponent"},
           {"projection", "orthographic"},
           {"orthoSize", 8.0},
           {"pintar", true},
           {"speed", 7.0}},
          {{"componentType", "Grid"},
           {"visible", false},
           {"size", 12.0},
           {"spacing", 2.0}},
          {{"componentType", "CubeCollider"}, {"halfExtents", {1.0, 2.0, 3.0}}},
          {{"componentType", "InterfaceComponent"},
           {"value", "UI/hud.html"},
           {"anchor", "top_right"},
           {"offset", {8, 12}},
           {"autoSize", false},
           {"size", {320, 120}},
           {"z", 3}}}}}),
        rc);
    const int payload = res(j).value("id", -1);
    CHECK(rc == 0 && payload > 0, "scene.object.create: payload completo de componentes");

    j = env.ejecutar("em-payload-get", solicitudJson("scene.object.get", {{"project", P}, {"id", payload}}), rc);
    const nlohmann::json spritePayload = componenteDe(j, "SpriteRenderer");
    const nlohmann::json camaraPayload = componenteDe(j, "CameraComponent");
    const nlohmann::json grillaPayload = componenteDe(j, "Grid");
    const nlohmann::json interfazPayload = componenteDe(j, "InterfaceComponent");
    const nlohmann::json cuboPayload = componenteDe(j, "CubeCollider");
    CHECK(spritePayload["properties"].value("uvRect", "") == "0.25 0 0.5 1",
          "addcomponent: SpriteRenderer.uvRect llega al motor");
    CHECK(camaraPayload.value("projection", "") == "orthographic" &&
              camaraPayload.value("orthoSize", 0.0) == 8.0 &&
              camaraPayload.value("pintar", false),
          "addcomponent: CameraComponent.projection/orthoSize/pintar llegan al motor");
    CHECK(grillaPayload["properties"].value("visible", "") == "false" &&
              grillaPayload["properties"].value("size", "") == "12",
          "addcomponent: Grid.visible/size llegan al motor");
    CHECK(cuboPayload.value("halfExtents", nlohmann::json::array()) ==
              nlohmann::json::array({1.0, 2.0, 3.0}),
          "addcomponent: CubeCollider.halfExtents llega al motor");
    CHECK(interfazPayload.value("html", "").find("hud.html") != std::string::npos &&
              interfazPayload["properties"].value("anchor", "") == "ArribaDerecha" &&
              interfazPayload["properties"].value("autoSize", "") == "false" &&
              interfazPayload["properties"].value("size", "") == "320 120",
          "addcomponent: InterfaceComponent con html, ancla, tamaño y z");

    j = env.ejecutar("em-payload-lista", solicitudJson("scene.object.components", {{"project", P}, {"id", payload}}), rc);
    bool hayUnknown = false;
    bool hayInterfaz = false;
    bool hayCamara = false;
    for (const auto& c : res(j).value("components", nlohmann::json::array())) {
        const std::string tipo = c.value("type", "");
        if (tipo == "Unknown") hayUnknown = true;
        if (tipo == "InterfaceComponent") hayInterfaz = true;
        if (tipo == "CameraComponent") hayCamara = true;
    }
    CHECK(rc == 0 && !hayUnknown && hayInterfaz && hayCamara,
          "scene.object.components: nombres del catalogo, sin Unknown");

    // Quitar con el alias viejo sigue funcionando tras el cambio de nombres.
    j = env.ejecutar("em-payload-rm-cam", solicitudJson("scene.object.removecomponent", {
        {"project", P}, {"id", payload}, {"componentType", "Camera"}}), rc);
    CHECK(rc == 0 && res(j).value("removed", false),
          "scene.object.removecomponent: alias Camera sigue quitando CameraComponent");

    // Animador2D pausado: el sprite muestra ya el fotograma de arranque y
    // scene.simulate evalua los componentes con estado (no solo scripts).
    j = env.ejecutar("em-anim", solicitudJson("scene.object.create", {
        {"project", P}, {"name", "AnimPausa"},
        {"components",
         {{{"componentType", "SpriteRenderer"}, {"size", {2.0, 2.0}}},
          {{"componentType", "Animador2D"},
           {"columns", 2},
           {"rows", 2},
           {"fps", 10.0},
           {"firstFrame", 2},
           {"playing", false}}}}}), rc);
    const int animId = res(j).value("id", -1);
    CHECK(rc == 0 && animId > 0, "scene.object.create: objeto con Animador2D pausado");

    j = env.ejecutar("em-anim-get", solicitudJson("scene.object.get", {{"project", P}, {"id", animId}}), rc);
    CHECK(componenteDe(j, "SpriteRenderer")["properties"].value("uvRect", "") == "0 0.5 0.5 1",
          "Animador2D pausado: el sprite ya muestra el primer fotograma del rango");

    j = env.ejecutar("em-anim-play", solicitudJson("scene.object.setcomponent", {
        {"project", P}, {"id", animId}, {"componentType", "Animador2D"},
        {"field", "playing"}, {"value", true}}), rc);
    CHECK(rc == 0, "scene.object.setcomponent: reanuda el Animador2D");
    j = env.ejecutar("em-anim-sim", solicitudJson("scene.simulate", {
        {"project", P}, {"frames", 1}, {"dt", 0.1}}), rc);
    const nlohmann::json animadores = res(j).value("animators", nlohmann::json::array());
    CHECK(rc == 0 && res(j).value("framesRun", 0) == 1,
          "scene.simulate: corre frames aunque no haya scripts");
    CHECK(animadores.size() == 1 && animadores[0].value("id", -1) == animId &&
              animadores[0].value("frame", -1) == 3 &&
              animadores[0].value("playing", false),
          "scene.simulate: evalua el Animador2D y reporta el fotograma 3");

    probarDiagnosticosTail(env, P);

    // EfectoPantalla: addcomponent con shader y parametros, setcomponent por el
    // catalogo del motor y scene.object.get con properties y params.
    env.ejecutar("em-fx-frag", solicitudJson("project.src.write", {{"project", P},
                                                                {"path", "Efectos/tinte.frag"},
                                                                {"content", "uniform vec4 uTinte;"}}),
                 rc);
    j = env.ejecutar("em-fx-obj", solicitudJson("scene.object.create", {{"project", P}, {"name", "Fx"}}), rc);
    const int fx = res(j).value("id", -1);
    j = env.ejecutar("em-fx-add",
                     solicitudJson("scene.object.addcomponent",
                                   {{"project", P}, {"id", fx}, {"componentType", "EfectoPantalla"},
                                    {"value", "Efectos/tinte.frag"},
                                    {"params", {{{"name", "uTinte"}, {"type", "color"}, {"value", {1, 0, 0, 1}}},
                                                {{"name", "uFuerza"}, {"value", 0.5}}}}}),
                     rc);
    CHECK(rc == 0 && res(j).value("added", false), "EfectoPantalla: addcomponent con shader y params");
    j = env.ejecutar("em-fx-modo",
                     solicitudJson("scene.object.setcomponent", {{"project", P}, {"id", fx},
                                                                 {"componentType", "EfectoPantalla"},
                                                                 {"field", "mode"}, {"value", "Zona"}}),
                     rc);
    CHECK(rc == 0 && res(j).value("value", "") == "Zona", "EfectoPantalla: setcomponent mode=Zona");
    j = env.ejecutar("em-fx-get", solicitudJson("scene.object.get", {{"project", P}, {"id", fx}}), rc);
    bool fxOk = false;
    for (const auto& c : res(j)["object"].value("components", nlohmann::json::array())) {
        if (c.value("typeName", "") != "EfectoPantalla") continue;
        const auto& params = c.value("params", nlohmann::json::array());
        fxOk = c["properties"].value("shader", "") == "Efectos/tinte.frag" &&
               c["properties"].value("mode", "") == "Zona" && params.size() == 2 &&
               params[0].value("type", "") == "color" && params[0]["value"].size() == 4 &&
               params[1].value("type", "") == "float";
    }
    CHECK(fxOk, "EfectoPantalla: scene.object.get muestra shader, mode y params: " + j.dump());
    j = env.ejecutar("em-fx-mal",
                     solicitudJson("scene.object.addcomponent",
                                   {{"project", P}, {"id", fx}, {"componentType", "EfectoPantalla"},
                                    {"params", {{{"name", "x"}, {"type", "vec3"}, {"value", {1, 2}}}}}}),
                     rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "EfectoPantalla: params mal formados -> invalid_request");
    j = env.ejecutar("em-fx-comps", solicitudJson("scene.object.components", {{"project", P}, {"id", fx}}), rc);
    bool listado = false;
    for (const auto& c : res(j).value("components", nlohmann::json::array()))
        if (c.value("type", "") == "EfectoPantalla") listado = true;
    CHECK(listado, "EfectoPantalla: scene.object.components lo nombra");
}

}  // namespace pruebas_cli
