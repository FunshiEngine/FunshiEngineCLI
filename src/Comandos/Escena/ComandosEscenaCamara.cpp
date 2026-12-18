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
#include "Comandos/Escena/ComandosEscenaCamara.h"

#include <Configuracion/ConfigPersistence.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/GameObject.h>
#include <Scenes/Indice/IndiceEscenas.h>

#include "Comandos/ComandosComun.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace {

std::string idEscenaActivaCLI(const std::string& proyecto) {
    const EscenaResuelta esc = resolverEscenaProyecto(proyecto, AmbitoEscenaCLI::actual());
    return esc.encontrada ? esc.id : std::string(IndiceEscenas::kIdPrincipal);
}

int leerCamaraActivaEscena(const ConfigPersistence::Proyecto& cfg, const std::string& escenaId) {
    const std::string abierta =
        cfg.escenaAbierta.empty() ? std::string(IndiceEscenas::kIdPrincipal) : cfg.escenaAbierta;
    if (escenaId == abierta) return cfg.camaraActivaId;
    const auto it = cfg.escenas.find(escenaId);
    return it != cfg.escenas.end() ? it->second.camaraActivaId : -1;
}

}  // namespace

bool validarCamaraActiva(const std::string& proyecto, int id, std::string& nombre,
                         std::string& codigo, std::string& error) {
    nombre.clear();
    if (id == -1) return true;
    ContextoEscena contexto(proyecto);
    GameObject* objeto = id > 0 ? findObjectById(&contexto.registro(), id) : nullptr;
    if (!objeto) {
        codigo = "object_not_found";
        error = "No existe el objeto " + std::to_string(id) + " en la escena de " + proyecto;
        return false;
    }
    nombre = objeto->inputName;
    if (!objeto->getComponent<CameraComponent>()) {
        codigo = "component_not_found";
        error = "El objeto " + std::to_string(id) + " (" + nombre + ") no tiene CameraComponent";
        return false;
    }
    return true;
}

bool camaraParaRender(SceneRegistry& registro, const std::string& proyecto,
                      const nlohmann::json& argumentos, int& id, std::string& codigo,
                      std::string& error) {
    id = -1;
    if (!argumentos.contains("camera")) return true;
    const nlohmann::json& camara = argumentos["camera"];
    if (camara.is_string() && (camara == "editor" || camara == "active")) {
        const ConfigPersistence::Proyecto cfg = ConfigPersistence::cargarProyecto(proyecto);
        id = leerCamaraActivaEscena(cfg, idEscenaActivaCLI(proyecto));
        GameObject* objeto = id > 0 ? findObjectById(&registro, id) : nullptr;
        if (!objeto || !objeto->getComponent<CameraComponent>()) id = -1;
        return true;
    }
    if (!camara.is_number_integer()) {
        codigo = "invalid_request";
        error = "camera tiene que ser el id de un objeto con camara, \"editor\" o \"active\"";
        return false;
    }
    id = camara.get<int>();
    GameObject* objeto = id > 0 ? findObjectById(&registro, id) : nullptr;
    if (!objeto) {
        codigo = "object_not_found";
        error = "No existe el objeto " + std::to_string(id);
        return false;
    }
    if (!objeto->getComponent<CameraComponent>()) {
        codigo = "component_not_found";
        error = "El objeto " + std::to_string(id) + " no tiene CameraComponent";
        return false;
    }
    return true;
}

ResultadoComando escenaCamaraActivar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {{"id", true, nlohmann::json::value_t::number_integer}};
    if (!validarArgumentos(argumentos, requisitos, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    const int id = argumentos["id"].get<int>();
    std::string nombre, codigo;
    if (!validarCamaraActiva(proyecto, id, nombre, codigo, error)) {
        registrarErrorOperacional(codigo, error);
        return ResultadoComando::fallo(codigo, error, codigosSalida::kRecursoNoEncontrado);
    }
    ConfigPersistence::Proyecto config = ConfigPersistence::cargarProyecto(proyecto);
    const std::string escenaId = idEscenaActivaCLI(proyecto);
    const std::string abierta = config.escenaAbierta.empty()
                                    ? std::string(IndiceEscenas::kIdPrincipal)
                                    : config.escenaAbierta;
    const int anterior = leerCamaraActivaEscena(config, escenaId);
    if (escenaId == abierta) {
        config.camaraActivaId = id;
    } else {
        config.escenas[escenaId].camaraActivaId = id;
    }
    ConfigPersistence::guardarProyecto(config, proyecto);
    registrarEvento("Camara activa", proyecto + " (" + escenaId + "): " + std::to_string(id));
    return ResultadoComando::exito({{"project", proyecto},
                                    {"sceneId", escenaId},
                                    {"camaraActivaId", id},
                                    {"name", nombre},
                                    {"previous", anterior}});
}

}  // namespace funshi
