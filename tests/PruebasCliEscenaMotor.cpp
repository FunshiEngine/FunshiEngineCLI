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
}

}  // namespace pruebas_cli
