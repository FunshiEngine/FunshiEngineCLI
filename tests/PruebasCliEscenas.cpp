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
// Varias escenas por proyecto: scene.list/create/rename/delete/setinitial y
// args.scene (o --scene) en los comandos de escena.
#include "PruebasCli.h"

#include <functional>

namespace pruebas_cli {

namespace {

nlohmann::json res(const nlohmann::json& j) {
    return j.is_object() ? j.value("result", nlohmann::json::object()) : nlohmann::json::object();
}

int cantidadObjetos(const nlohmann::json& respuesta) {
    int n = 0;
    std::function<void(const nlohmann::json&)> contar = [&](const nlohmann::json& nodo) {
        ++n;
        for (const auto& h : nodo.value("children", nlohmann::json::array())) contar(h);
    };
    for (const auto& nodo : res(respuesta).value("root", nlohmann::json::array())) contar(nodo);
    return n;
}

}  // namespace

void probarVariasEscenas(const EntornoAislado& env) {
    int rc = 0;
    const std::string P = "VariasEscenas";
    env.ejecutar("ve-proj", solicitudJson("project.create", {{"name", P}, {"dimension", 3}}), rc);

    // Sin índice: una sola escena, la principal, y es la inicial.
    nlohmann::json j = env.ejecutar("ve-list0", solicitudJson("scene.list", {{"project", P}}), rc);
    CHECK(rc == 0 && res(j).value("count", 0) == 1, "scene.list: un proyecto nuevo tiene una escena");
    CHECK(res(j).value("initial", "") == "principal", "scene.list: la principal es la inicial");

    // Crear una escena: queda guardada en disco, sin objetos.
    j = env.ejecutar("ve-create", solicitudJson("scene.create", {{"project", P}, {"name", "Nivel 2"}}), rc);
    const nlohmann::json nueva = res(j)["scene"];
    CHECK(rc == 0 && nueva.value("name", "") == "Nivel 2" && nueva.value("exists", false),
          "scene.create: la escena nueva existe en disco");
    CHECK(nueva.value("objects", -1) == 0, "scene.create: la escena nueva no tiene objetos");
    const std::string idNueva = nueva.value("id", "");
    j = env.ejecutar("ve-create-rep", solicitudJson("scene.create", {{"project", P}, {"name", "nivel 2"}}), rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "scene.create: nombre repetido");

    // args.scene elige la escena; sin ella se usa la inicial (la principal).
    j = env.ejecutar("ve-obj", solicitudJson("scene.object.create",
                                             {{"project", P}, {"scene", "Nivel 2"}, {"name", "Enemigo"}}),
                     rc);
    CHECK(rc == 0, "scene.object.create en la escena Nivel 2");
    const int enNueva = cantidadObjetos(env.ejecutar(
        "ve-h-nueva", solicitudJson("scene.hierarchy", {{"project", P}, {"scene", idNueva}}), rc));
    const int enPrincipal = cantidadObjetos(
        env.ejecutar("ve-h-principal", solicitudJson("scene.hierarchy", {{"project", P}}), rc));
    j = env.ejecutar("ve-find", solicitudJson("scene.object.findbyname",
                                              {{"project", P}, {"scene", "nivel 2"}, {"name", "Enemigo"}}),
                     rc);
    CHECK(rc == 0 && res(j).value("count", 0) == 1,
          "scene.object.findbyname encuentra el objeto en Nivel 2 (nombre sin mayúsculas)");
    j = env.ejecutar("ve-find-p", solicitudJson("scene.object.findbyname", {{"project", P}, {"name", "Enemigo"}}),
                     rc);
    CHECK(rc == 0 && res(j).value("count", -1) == 0, "el objeto no está en la escena principal");
    CHECK(enNueva > 0 && enPrincipal == 0, "cada escena guarda sus propios objetos");

    // --scene hace lo mismo que args.scene.
    j = env.ejecutarCon("ve-flag", {"--project", P, "--scene", "Nivel 2"},
                        solicitudJson("scene.object.findbyname", {{"name", "Enemigo"}}), rc);
    CHECK(rc == 0 && res(j).value("count", 0) == 1, "--scene elige la escena");

    j = env.ejecutar("ve-noexiste", solicitudJson("scene.hierarchy", {{"project", P}, {"scene", "Nivel 9"}}), rc);
    CHECK(rc == 4 && codigoError(j) == "scene_not_found", "una escena que no existe se rechaza");

    // Renombrar y elegir la inicial.
    j = env.ejecutar("ve-rename", solicitudJson("scene.rename", {{"project", P}, {"scene", idNueva}, {"name", "Bosque"}}),
                     rc);
    CHECK(rc == 0 && res(j)["scene"].value("name", "") == "Bosque", "scene.rename");
    j = env.ejecutar("ve-initial", solicitudJson("scene.setinitial", {{"project", P}, {"scene", "Bosque"}}), rc);
    CHECK(rc == 0 && res(j)["scene"].value("initial", false), "scene.setinitial");
    j = env.ejecutar("ve-find-ini", solicitudJson("scene.object.findbyname", {{"project", P}, {"name", "Enemigo"}}),
                     rc);
    CHECK(rc == 0 && res(j).value("count", 0) == 1, "sin args.scene se usa la nueva escena inicial");

    // Propiedades de la escena: componente de la raíz (id 0).
    j = env.ejecutar("ve-props", solicitudJson("scene.object.setcomponent", {{"project", P},
                                                                           {"scene", "Bosque"},
                                                                           {"id", 0},
                                                                           {"componentType", "PropiedadesEscena"},
                                                                           {"field", "fogEnabled"},
                                                                           {"value", true}}),
                     rc);
    CHECK(rc == 0 && res(j).value("value", "") == "true", "propiedades de la escena en la raíz");

    // Borrar: no la última; al borrar la inicial pasa a serlo otra.
    j = env.ejecutar("ve-delete", solicitudJson("scene.delete", {{"project", P}, {"scene", "Bosque"}}), rc);
    CHECK(rc == 0 && res(j).value("initial", "") == "principal", "scene.delete devuelve la nueva inicial");
    j = env.ejecutar("ve-list1", solicitudJson("scene.list", {{"project", P}}), rc);
    CHECK(rc == 0 && res(j).value("count", 0) == 1, "scene.delete saca la escena del índice");
    j = env.ejecutar("ve-delete-ult", solicitudJson("scene.delete", {{"project", P}, {"scene", "principal"}}), rc);
    CHECK(rc == 2 && codigoError(j) == "invalid_request", "la última escena no se borra");
}

}  // namespace pruebas_cli
