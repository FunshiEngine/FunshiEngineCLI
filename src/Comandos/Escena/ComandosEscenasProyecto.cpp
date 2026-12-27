/*
    FunshiEngineCLI - CLI de automatizacion del motor FunshiEngineGL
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
// Gestion multi-escena de proyectos sobre Memory/Escenas.json y auditoria integral.
#include "Comandos/Escena/ComandosEscenasProyecto.h"

#include <Assets/AssetPath.h>
#include <Configuracion/ConfigPersistence.h>
#include <Configuracion/EditorConfig.h>
#include <Configuracion/ProjectPaths.h>
#include <Objetos/Componentes/Audio/AudioSource.h>
#include <Objetos/Componentes/Audio/Musica.h>
#include <Objetos/Componentes/Escena/CameraComponent.h>
#include <Objetos/Componentes/Interfaz/CanvasUI.h>
#include <Objetos/Componentes/Interfaz/InterfaceComponent.h>
#include <Objetos/Componentes/Juego2D/Tilemap.h>
#include <Objetos/Componentes/Render/Material.h>
#include <Objetos/Componentes/Render/Model.h>
#include <Objetos/Componentes/Render/Skybox.h>
#include <Objetos/Componentes/Render/SpriteRenderer.h>
#include <Objetos/Componentes/Scripting/Script.h>
#include <Objetos/GameObject.h>
#include <Scenes/Indice/IndiceEscenas.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "Comandos/ComandosComun.h"
#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

namespace funshi {

namespace fs = std::filesystem;

namespace {

bool cargarIndiceProyecto(const std::string& nombreProyecto, IndiceEscenas::Indice& out,
                          std::string& error) {
    const std::string ruta = ProjectPaths::rutaIndiceEscenas(nombreProyecto);
    return IndiceEscenas::leer(ruta, out, error);
}

bool guardarIndiceProyecto(const std::string& nombreProyecto, const IndiceEscenas::Indice& indice,
                           std::string& error) {
    const std::string ruta = ProjectPaths::rutaIndiceEscenas(nombreProyecto);
    std::error_code ec;
    fs::create_directories(fs::path(ruta).parent_path(), ec);
    return IndiceEscenas::escribir(ruta, indice, error);
}

const IndiceEscenas::Entrada* buscarEntrada(const IndiceEscenas::Indice& indice,
                                            const nlohmann::json& argumentos) {
    std::string clave;
    if (argumentos.contains("id") && argumentos["id"].is_string()) {
        clave = argumentos["id"].get<std::string>();
    } else if (argumentos.contains("scene") && argumentos["scene"].is_string()) {
        clave = argumentos["scene"].get<std::string>();
    } else if (argumentos.contains("name") && argumentos["name"].is_string()) {
        clave = argumentos["name"].get<std::string>();
    }
    if (clave.empty()) return nullptr;
    if (const auto* porId = IndiceEscenas::buscarPorId(indice, clave)) return porId;
    return IndiceEscenas::buscarPorNombre(indice, clave);
}

nlohmann::json entradaAJson(const std::string& nombreProyecto, const IndiceEscenas::Entrada& e,
                            const std::string& inicialId) {
    const std::string prefAbs = ProjectPaths::rutaEscena(nombreProyecto, e.prefijo);
    std::error_code ec;
    const bool tieneTxt = fs::is_regular_file(prefAbs + "BBDDObjetos.txt", ec);
    const bool tieneRoot = fs::is_regular_file(fs::path(prefAbs) / "ObjectN0.db", ec);
    return {
        {"id", e.id},
        {"name", e.nombre},
        {"prefix", e.prefijo},
        {"isInitial", e.id == inicialId},
        {"exists", tieneTxt && tieneRoot},
        {"hasIndex", tieneTxt},
        {"hasRoot", tieneRoot},
    };
}

bool existeAssetEnDisco(const std::string& nombreProyecto, const std::string& ruta) {
    if (ruta.empty()) return true;
    std::error_code ec;
    const fs::path p(ruta);
    if (p.is_absolute()) return fs::exists(p, ec) && !ec;
    const fs::path enSrc = fs::path(ProjectPaths::directorioSrc(nombreProyecto)) / p;
    if (fs::exists(enSrc, ec) && !ec) return true;
    const fs::path enProyecto = fs::path(ProjectPaths::directorioProyecto(nombreProyecto)) / p;
    return fs::exists(enProyecto, ec) && !ec;
}

bool leerIdsEnIndiceTxt(const fs::path& rutaTxt, std::unordered_set<int>& ids,
                        int& versionFormato) {
    ids.clear();
    versionFormato = 1;
    std::ifstream in(rutaTxt);
    if (!in.is_open()) return false;
    std::string linea;
    while (std::getline(in, linea)) {
        while (!linea.empty() && (linea.back() == '\r' || linea.back() == ' ' || linea.back() == '\t')) {
            linea.pop_back();
        }
        if (linea.empty()) continue;
        if (linea[0] == '#') {
            constexpr const char* kPref = "# FUNSHI_SCENE_VERSION ";
            if (linea.rfind(kPref, 0) == 0) {
                try {
                    versionFormato = std::stoi(linea.substr(std::strlen(kPref)));
                } catch (...) {}
            }
            continue;
        }
        std::istringstream iss(linea);
        std::string token;
        while (iss >> token) {
            if (token == "{" || token == "}" || token == "=>" || token == "<=") continue;
            std::string numTok = token;
            if (numTok.rfind("ObjectN", 0) == 0) {
                numTok = numTok.substr(7);
                if (numTok.size() > 3 &&
                    numTok.compare(numTok.size() - 3, 3, ".db") == 0) {
                    numTok.resize(numTok.size() - 3);
                }
            }
            try {
                std::size_t pos = 0;
                const int id = std::stoi(numTok, &pos);
                if (pos == numTok.size()) ids.insert(id);
            } catch (...) {}
        }
    }
    return true;
}

}  // namespace

ResultadoComando escenasProyectoListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    IndiceEscenas::Indice indice;
    std::string err;
    if (!cargarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("scenes_index_invalid", err);
        return ResultadoComando::fallo("scenes_index_invalid", err, codigosSalida::kFalloGeneral);
    }

    nlohmann::json escenas = nlohmann::json::array();
    for (const auto& e : indice.escenas) {
        escenas.push_back(entradaAJson(nombreProyecto, e, indice.inicial));
    }
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"initial", indice.inicial},
        {"count", static_cast<long long>(escenas.size())},
        {"scenes", std::move(escenas)},
    });
}

ResultadoComando escenasProyectoCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    std::string errValid;
    if (!validarArgumentos(argumentos,
                           {{"name", true, nlohmann::json::value_t::string},
                            {"setInitial", false, nlohmann::json::value_t::boolean}},
                           errValid)) {
        registrarErrorUso("invalid_request", errValid);
        return ResultadoComando::fallo("invalid_request", errValid, codigosSalida::kErrorUso);
    }

    IndiceEscenas::Indice indice;
    std::string err;
    if (!cargarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("scenes_index_invalid", err);
        return ResultadoComando::fallo("scenes_index_invalid", err, codigosSalida::kFalloGeneral);
    }

    const std::string nombre = argumentos["name"].get<std::string>();
    IndiceEscenas::Entrada nueva;
    if (!IndiceEscenas::crear(indice, nombre, nueva, err)) {
        registrarErrorUso("invalid_scene_name", err);
        return ResultadoComando::fallo("invalid_scene_name", err, codigosSalida::kErrorUso);
    }
    if (argumentos.value("setInitial", false)) {
        IndiceEscenas::marcarInicial(indice, nueva.id, err);
    }
    if (!guardarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("write_failed", err);
        return ResultadoComando::fallo("write_failed", err, codigosSalida::kFalloEscritura);
    }

    // Sembrar estructura inicial vacia (ObjectN0.db + SceneBBDDObjetos.txt).
    {
        std::error_code ecDir;
        fs::create_directories(ProjectPaths::rutaEscena(nombreProyecto, nueva.prefijo), ecDir);
    }
    ContextoEscena contexto(nombreProyecto, nueva.id);
    if (GameObject* root = contexto.registro().getRoot()) {
        root->setDirty(true);
    }
    guardarEscena(contexto, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"created", true},
        {"initial", indice.inicial},
        {"scene", entradaAJson(nombreProyecto, nueva, indice.inicial)},
    });
}

ResultadoComando escenasProyectoEliminar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    IndiceEscenas::Indice indice;
    std::string err;
    if (!cargarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("scenes_index_invalid", err);
        return ResultadoComando::fallo("scenes_index_invalid", err, codigosSalida::kFalloGeneral);
    }

    const IndiceEscenas::Entrada* entrada = buscarEntrada(indice, argumentos);
    if (!entrada) {
        const std::string msg = "Se requiere id, name o scene de una escena existente";
        registrarErrorOperacional("scene_not_found", msg);
        return ResultadoComando::fallo("scene_not_found", msg,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    const IndiceEscenas::Entrada borrada = *entrada;
    if (!IndiceEscenas::borrar(indice, borrada.id, err)) {
        registrarErrorUso("cannot_delete_scene", err);
        return ResultadoComando::fallo("cannot_delete_scene", err, codigosSalida::kErrorUso);
    }
    if (!guardarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("write_failed", err);
        return ResultadoComando::fallo("write_failed", err, codigosSalida::kFalloEscritura);
    }

    bool archivosEliminados = false;
    if (argumentos.value("removeFiles", true)) {
        const fs::path prefAbs(ProjectPaths::rutaEscena(nombreProyecto, borrada.prefijo));
        std::error_code ec;
        if (borrada.prefijo != IndiceEscenas::kPrefijoPrincipal) {
            const fs::path carpetaEscena = prefAbs.parent_path();
            if (fs::exists(carpetaEscena, ec) && !ec) {
                fs::remove_all(carpetaEscena, ec);
                archivosEliminados = !ec;
            }
        } else {
            fs::remove(prefAbs.string() + "BBDDObjetos.txt", ec);
            fs::remove(prefAbs.string() + "SceneAssets.json", ec);
            fs::remove_all(prefAbs, ec);
            archivosEliminados = true;
        }
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"deleted", true},
        {"id", borrada.id},
        {"name", borrada.nombre},
        {"filesRemoved", archivosEliminados},
        {"initial", indice.inicial},
    });
}

ResultadoComando escenasProyectoRenombrar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    std::string nuevoNombre;
    if (argumentos.contains("newName") && argumentos["newName"].is_string()) {
        nuevoNombre = argumentos["newName"].get<std::string>();
    } else if (argumentos.contains("to") && argumentos["to"].is_string()) {
        nuevoNombre = argumentos["to"].get<std::string>();
    }
    if (nuevoNombre.empty()) {
        const std::string msg = "newName (string) es requerido";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }

    IndiceEscenas::Indice indice;
    std::string err;
    if (!cargarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("scenes_index_invalid", err);
        return ResultadoComando::fallo("scenes_index_invalid", err, codigosSalida::kFalloGeneral);
    }

    const IndiceEscenas::Entrada* entrada = buscarEntrada(indice, argumentos);
    if (!entrada) {
        const std::string msg = "No se encontro la escena indicada";
        registrarErrorOperacional("scene_not_found", msg);
        return ResultadoComando::fallo("scene_not_found", msg,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    const std::string idObjetivo = entrada->id;
    const std::string nombreAnterior = entrada->nombre;
    if (!IndiceEscenas::renombrar(indice, idObjetivo, nuevoNombre, err)) {
        registrarErrorUso("invalid_scene_name", err);
        return ResultadoComando::fallo("invalid_scene_name", err, codigosSalida::kErrorUso);
    }
    if (!guardarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("write_failed", err);
        return ResultadoComando::fallo("write_failed", err, codigosSalida::kFalloEscritura);
    }

    const IndiceEscenas::Entrada* actualizada = IndiceEscenas::buscarPorId(indice, idObjetivo);
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"renamed", true},
        {"oldName", nombreAnterior},
        {"scene", entradaAJson(nombreProyecto, *actualizada, indice.inicial)},
    });
}

ResultadoComando escenasProyectoFijarInicial(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    IndiceEscenas::Indice indice;
    std::string err;
    if (!cargarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("scenes_index_invalid", err);
        return ResultadoComando::fallo("scenes_index_invalid", err, codigosSalida::kFalloGeneral);
    }

    const IndiceEscenas::Entrada* entrada = buscarEntrada(indice, argumentos);
    if (!entrada) {
        const std::string msg = "No se encontro la escena indicada";
        registrarErrorOperacional("scene_not_found", msg);
        return ResultadoComando::fallo("scene_not_found", msg,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    const std::string idObjetivo = entrada->id;
    if (!IndiceEscenas::marcarInicial(indice, idObjetivo, err)) {
        registrarErrorOperacional("scene_not_found", err);
        return ResultadoComando::fallo("scene_not_found", err,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (!guardarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("write_failed", err);
        return ResultadoComando::fallo("write_failed", err, codigosSalida::kFalloEscritura);
    }

    const IndiceEscenas::Entrada* actualizada = IndiceEscenas::buscarPorId(indice, idObjetivo);
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"initial", indice.inicial},
        {"scene", entradaAJson(nombreProyecto, *actualizada, indice.inicial)},
    });
}

ResultadoComando escenasProyectoValidar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    IndiceEscenas::Indice indice;
    std::string errIndice;
    if (!cargarIndiceProyecto(nombreProyecto, indice, errIndice)) {
        registrarErrorOperacional("scenes_index_invalid", errIndice);
        return ResultadoComando::fallo("scenes_index_invalid", errIndice,
                                       codigosSalida::kFalloGeneral);
    }

    nlohmann::json issues = nlohmann::json::array();
    nlohmann::json resumenEscenas = nlohmann::json::array();
    int errores = 0;
    int avisos = 0;

    auto emitir = [&](const std::string& severidad, const std::string& codigo,
                      const IndiceEscenas::Entrada& escena, const std::string& mensaje,
                      int objectId = -1, const std::string& objectName = "",
                      const std::string& path = "") {
        nlohmann::json item = {
            {"severity", severidad},
            {"code", codigo},
            {"sceneId", escena.id},
            {"sceneName", escena.nombre},
            {"message", mensaje},
        };
        if (objectId >= 0) item["objectId"] = objectId;
        if (!objectName.empty()) item["objectName"] = objectName;
        if (!path.empty()) item["path"] = path;
        issues.push_back(std::move(item));
        if (severidad == "error") ++errores;
        else ++avisos;
    };

    const ConfigPersistence::Proyecto cfg = ConfigPersistence::cargarProyecto(nombreProyecto);
    const std::string escenaAbiertaId =
        cfg.escenaAbierta.empty() ? std::string(IndiceEscenas::kIdPrincipal) : cfg.escenaAbierta;

    for (const auto& escena : indice.escenas) {
        const std::string prefAbs = ProjectPaths::rutaEscena(nombreProyecto, escena.prefijo);
        const fs::path rutaTxt(prefAbs + "BBDDObjetos.txt");
        const fs::path rutaDir(prefAbs);
        const fs::path rutaRoot = rutaDir / "ObjectN0.db";
        const fs::path rutaAssets(prefAbs + "SceneAssets.json");

        std::error_code ec;
        const bool hayTxt = fs::is_regular_file(rutaTxt, ec);
        const bool hayRoot = fs::is_regular_file(rutaRoot, ec);
        if (!hayTxt) {
            emitir("error", "missing_scene_index", escena,
                   "Falta el archivo de indice de objetos", -1, "", rutaTxt.string());
        }
        if (!hayRoot) {
            emitir("error", "missing_root_object", escena,
                   "Falta el objeto raiz ObjectN0.db", 0, "Scene", rutaRoot.string());
        }

        std::unordered_set<int> idsEnTxt;
        int versionEscena = 1;
        if (hayTxt) {
            leerIdsEnIndiceTxt(rutaTxt, idsEnTxt, versionEscena);
        }

        // Detectar archivos ObjectN*.db huerfanos en la carpeta de la escena.
        if (fs::is_directory(rutaDir, ec) && !ec) {
            for (const auto& entry : fs::directory_iterator(rutaDir, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                const std::string fname = entry.path().filename().string();
                if (fname.rfind("ObjectN", 0) != 0 || entry.path().extension() != ".db") continue;
                const std::string numStr = fname.substr(7, fname.size() - 10);
                try {
                    const int idDb = std::stoi(numStr);
                    if (hayTxt && idsEnTxt.find(idDb) == idsEnTxt.end()) {
                        emitir("warning", "orphan_object_db", escena,
                               "Archivo ObjectN*.db no referenciado en BBDDObjetos.txt", idDb,
                               "", entry.path().string());
                    }
                } catch (...) {}
            }
        }

        // Validar manifiesto SceneAssets.json si existe.
        if (fs::is_regular_file(rutaAssets, ec) && !ec) {
            const nlohmann::json manifiesto = ConfigPersistence::leerJson(rutaAssets.string());
            auto revisarLista = [&](const nlohmann::json& arr) {
                if (!arr.is_array()) return;
                for (const auto& it : arr) {
                    std::string ruta;
                    if (it.is_string()) ruta = it.get<std::string>();
                    else if (it.is_object() && it.contains("path") && it["path"].is_string())
                        ruta = it["path"].get<std::string>();
                    else if (it.is_object() && it.contains("ruta") && it["ruta"].is_string())
                        ruta = it["ruta"].get<std::string>();
                    if (!ruta.empty() && !existeAssetEnDisco(nombreProyecto, ruta)) {
                        emitir("error", "missing_manifest_asset", escena,
                               "Asset listado en SceneAssets.json no existe en disco", -1, "",
                               ruta);
                    }
                }
            };
            if (manifiesto.is_object()) {
                if (manifiesto.contains("assets")) revisarLista(manifiesto["assets"]);
                if (manifiesto.contains("rutas")) revisarLista(manifiesto["rutas"]);
            }
        }

        int totalObjetos = 0;
        if (hayTxt && hayRoot) {
            ContextoEscena ctx(nombreProyecto, escena.id);
            SceneRegistry& reg = ctx.registro();

            // Verificar camaraActivaId configurada para esta escena.
            int camId = -1;
            if (escena.id == escenaAbiertaId) {
                camId = cfg.camaraActivaId;
            } else {
                const auto itEst = cfg.escenas.find(escena.id);
                if (itEst != cfg.escenas.end()) camId = itEst->second.camaraActivaId;
            }
            if (camId >= 0) {
                GameObject* camObj = findObjectById(&reg, camId);
                if (!camObj) {
                    emitir("error", "invalid_active_camera", escena,
                           "camaraActivaId apunta a un objeto inexistente", camId);
                } else if (!camObj->getComponent<CameraComponent>()) {
                    emitir("error", "camera_missing_component", escena,
                           "camaraActivaId apunta a un objeto sin CameraComponent", camId,
                           camObj->inputName);
                }
            }

            // Revisar objetos, nombres truncados y rutas de assets en componentes.
            auto* objs = reg.getGameObjects();
            if (objs && !objs->isEmpty()) {
                for (auto* p = objs->first(); p != nullptr;
                     p = (p != objs->last()) ? objs->next(p) : nullptr) {
                    GameObject* obj = p->getElement();
                    if (!obj) continue;
                    ++totalObjetos;
                    const std::string nombreObj(obj->inputName);
                    if (versionEscena <= 1 && nombreObj.size() >= 24) {
                        emitir("warning", "truncated_object_name", escena,
                               "El nombre del objeto alcanza el limite legado de 24 bytes",
                               obj->getId(), nombreObj);
                    }

                    auto revisarRuta = [&](const char* tipoComp, const std::string& ruta) {
                        if (ruta.empty()) return;
                        if (!existeAssetEnDisco(nombreProyecto, ruta)) {
                            emitir("error", "missing_asset", escena,
                                   std::string("Ruta inexistente en ") + tipoComp, obj->getId(),
                                   nombreObj, EditorConfig::relativizarRuta(ruta));
                        }
                    };

                    auto* comps = obj->getComponents();
                    if (!comps || comps->isEmpty()) continue;
                    for (auto* cp = comps->first(); cp != nullptr;
                         cp = (cp != comps->last()) ? comps->next(cp) : nullptr) {
                        Component* c = cp->getElement();
                        if (!c) continue;
                        if (auto* sp = dynamic_cast<SpriteRenderer*>(c)) {
                            revisarRuta("SpriteRenderer", sp->getRutaTextura());
                        } else if (auto* img = dynamic_cast<ImagenUI*>(c)) {
                            revisarRuta("ImagenUI", img->datos().rutaTextura);
                        } else if (auto* sc = dynamic_cast<Script*>(c)) {
                            revisarRuta("Script", sc->getPath());
                        } else if (auto* au = dynamic_cast<AudioSource*>(c)) {
                            revisarRuta("AudioSource", au->getRutaClip());
                        } else if (auto* mu = dynamic_cast<Musica*>(c)) {
                            for (const auto& pista : mu->getRutas()) {
                                revisarRuta("Musica", pista);
                            }
                        } else if (auto* md = dynamic_cast<Model*>(c)) {
                            revisarRuta("Model", md->getPath());
                        } else if (auto* tm = dynamic_cast<Tilemap*>(c)) {
                            revisarRuta("Tilemap", tm->getRutaTileset());
                        } else if (auto* ic = dynamic_cast<InterfaceComponent*>(c)) {
                            revisarRuta("InterfaceComponent", ic->getRutaHtml());
                        } else if (auto* mt = dynamic_cast<Material*>(c)) {
                            revisarRuta("Material.diffuse", mt->getDiffuseMapPath());
                            revisarRuta("Material.specular", mt->getSpecularMapPath());
                            revisarRuta("Material.normal", mt->getNormalMapPath());
                            revisarRuta("Material.emission", mt->getEmissionMapPath());
                        } else if (auto* sky = dynamic_cast<Skybox*>(c)) {
                            revisarRuta("Skybox.px", sky->getCaraMasX());
                            revisarRuta("Skybox.nx", sky->getCaraMenosX());
                            revisarRuta("Skybox.py", sky->getCaraMasY());
                            revisarRuta("Skybox.ny", sky->getCaraMenosY());
                            revisarRuta("Skybox.pz", sky->getCaraMasZ());
                            revisarRuta("Skybox.nz", sky->getCaraMenosZ());
                        }
                    }
                }
            }
        }

        resumenEscenas.push_back({
            {"id", escena.id},
            {"name", escena.nombre},
            {"prefix", escena.prefijo},
            {"formatVersion", versionEscena},
            {"objectCount", totalObjetos},
            {"exists", hayTxt && hayRoot},
        });
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"valid", errores == 0},
        {"errorCount", errores},
        {"warningCount", avisos},
        {"scenesChecked", static_cast<int>(indice.escenas.size())},
        {"scenes", std::move(resumenEscenas)},
        {"issues", std::move(issues)},
    });
}

ResultadoComando escenasProyectoDuplicar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resultado)) return resultado;

    std::string claveOrigen;
    if (argumentos.contains("source") && argumentos["source"].is_string()) {
        claveOrigen = argumentos["source"].get<std::string>();
    } else if (argumentos.contains("from") && argumentos["from"].is_string()) {
        claveOrigen = argumentos["from"].get<std::string>();
    } else if (argumentos.contains("id") && argumentos["id"].is_string()) {
        claveOrigen = argumentos["id"].get<std::string>();
    } else if (argumentos.contains("scene") && argumentos["scene"].is_string()) {
        claveOrigen = argumentos["scene"].get<std::string>();
    } else if (argumentos.contains("name") && argumentos["name"].is_string() &&
               (argumentos.contains("newName") || argumentos.contains("to"))) {
        claveOrigen = argumentos["name"].get<std::string>();
    }

    std::string nuevoNombre;
    if (argumentos.contains("newName") && argumentos["newName"].is_string()) {
        nuevoNombre = argumentos["newName"].get<std::string>();
    } else if (argumentos.contains("to") && argumentos["to"].is_string()) {
        nuevoNombre = argumentos["to"].get<std::string>();
    } else if (argumentos.contains("name") && argumentos["name"].is_string() &&
               !claveOrigen.empty() && claveOrigen != argumentos["name"].get<std::string>()) {
        nuevoNombre = argumentos["name"].get<std::string>();
    }

    if (claveOrigen.empty()) {
        const std::string msg = "source (o id/scene) de la escena origen es requerido";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }
    if (nuevoNombre.empty()) {
        const std::string msg = "newName (string) es requerido";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }
    if (argumentos.contains("setInitial") && !argumentos["setInitial"].is_boolean()) {
        const std::string msg = "setInitial debe ser booleano";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }

    IndiceEscenas::Indice indice;
    std::string err;
    if (!cargarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("scenes_index_invalid", err);
        return ResultadoComando::fallo("scenes_index_invalid", err, codigosSalida::kFalloGeneral);
    }

    const IndiceEscenas::Entrada* origenPtr = IndiceEscenas::buscarPorId(indice, claveOrigen);
    if (!origenPtr) origenPtr = IndiceEscenas::buscarPorNombre(indice, claveOrigen);
    if (!origenPtr) {
        const std::string msg = "No se encontro la escena origen: " + claveOrigen;
        registrarErrorOperacional("scene_not_found", msg);
        return ResultadoComando::fallo("scene_not_found", msg,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    const IndiceEscenas::Entrada origen = *origenPtr;

    IndiceEscenas::Entrada nueva;
    if (!IndiceEscenas::crear(indice, nuevoNombre, nueva, err)) {
        registrarErrorUso("invalid_scene_name", err);
        return ResultadoComando::fallo("invalid_scene_name", err, codigosSalida::kErrorUso);
    }
    if (argumentos.value("setInitial", false)) {
        IndiceEscenas::marcarInicial(indice, nueva.id, err);
    }

    const std::string prefOrigen = ProjectPaths::rutaEscena(nombreProyecto, origen.prefijo);
    const std::string prefDest = ProjectPaths::rutaEscena(nombreProyecto, nueva.prefijo);

    std::error_code ec;
    fs::create_directories(fs::path(prefDest).parent_path(), ec);
    fs::create_directories(fs::path(prefDest), ec);
    if (ec) {
        const std::string msg = "No se pudo crear la carpeta de la escena duplicada: " + ec.message();
        registrarErrorOperacional("write_failed", msg);
        return ResultadoComando::fallo("write_failed", msg, codigosSalida::kFalloEscritura);
    }

    int archivosCopiados = 0;
    const auto copiarArchivoSiExiste = [&](const fs::path& src, const fs::path& dst) -> bool {
        std::error_code ecLocal;
        if (!fs::is_regular_file(src, ecLocal) || ecLocal) return true;
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ecLocal);
        if (ecLocal) {
            err = "No se pudo copiar " + src.string() + ": " + ecLocal.message();
            return false;
        }
        ++archivosCopiados;
        return true;
    };

    if (!copiarArchivoSiExiste(fs::path(prefOrigen + "BBDDObjetos.txt"),
                               fs::path(prefDest + "BBDDObjetos.txt")) ||
        !copiarArchivoSiExiste(fs::path(prefOrigen + "SceneAssets.json"),
                               fs::path(prefDest + "SceneAssets.json"))) {
        registrarErrorOperacional("write_failed", err);
        return ResultadoComando::fallo("write_failed", err, codigosSalida::kFalloEscritura);
    }

    if (fs::is_directory(prefOrigen, ec) && !ec) {
        for (const auto& entry : fs::recursive_directory_iterator(prefOrigen, ec)) {
            if (ec) break;
            const fs::path rel = fs::relative(entry.path(), prefOrigen, ec);
            if (ec) break;
            const fs::path destino = fs::path(prefDest) / rel;
            if (entry.is_directory(ec)) {
                fs::create_directories(destino, ec);
            } else if (entry.is_regular_file(ec)) {
                fs::create_directories(destino.parent_path(), ec);
                fs::copy_file(entry.path(), destino, fs::copy_options::overwrite_existing, ec);
                if (ec) {
                    err = "No se pudo copiar " + entry.path().string() + ": " + ec.message();
                    registrarErrorOperacional("write_failed", err);
                    return ResultadoComando::fallo("write_failed", err,
                                                   codigosSalida::kFalloEscritura);
                }
                ++archivosCopiados;
            }
        }
    }

    if (!guardarIndiceProyecto(nombreProyecto, indice, err)) {
        registrarErrorOperacional("write_failed", err);
        return ResultadoComando::fallo("write_failed", err, codigosSalida::kFalloEscritura);
    }

    // Si la escena origen estaba vacia en disco, sembrar estructura minima.
    if (!fs::is_regular_file(prefDest + "BBDDObjetos.txt", ec) ||
        !fs::is_regular_file(fs::path(prefDest) / "ObjectN0.db", ec)) {
        ContextoEscena contexto(nombreProyecto, nueva.id);
        if (GameObject* root = contexto.registro().getRoot()) {
            root->setDirty(true);
        }
        guardarEscena(contexto, nombreProyecto);
    }

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"duplicated", true},
        {"sourceId", origen.id},
        {"sourceName", origen.nombre},
        {"filesCopied", archivosCopiados},
        {"initial", indice.inicial},
        {"scene", entradaAJson(nombreProyecto, nueva, indice.inicial)},
    });
}

}  // namespace funshi
