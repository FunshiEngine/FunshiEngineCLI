/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/Escena/ComandosPrefabs.h"

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SerializacionEscena.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <Assets/AssetPath.h>
#include <Configuracion/ProjectPaths.h>
#include <Objetos/GameObject.h>
#include <Objetos/Prefab.h>
#include <Objetos/Componentes/Escena/Transform.h>
#include <Scenes/Registro/SceneRegistry.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace funshi {

namespace fs = std::filesystem;

namespace {

std::string minusculasLocal(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

GameObject* buscarObjetoPorNombreLocal(SceneRegistry* registro, const std::string& nombre) {
    std::function<GameObject*(GameObject*)> buscar = [&](GameObject* o) -> GameObject* {
        for (Entity* hijo : o->getChildEntities()) {
            auto* go = dynamic_cast<GameObject*>(hijo);
            if (!go) continue;
            if (nombre == go->inputName) return go;
            if (GameObject* r = buscar(go)) return r;
        }
        return nullptr;
    };
    GameObject* raiz = registro ? registro->getRoot() : nullptr;
    return raiz ? buscar(raiz) : nullptr;
}

bool rutaDentroDeSrc(const fs::path& srcDir, const fs::path& destino) {
    std::error_code ec;
    const fs::path base = fs::weakly_canonical(srcDir, ec);
    const fs::path cand = fs::weakly_canonical(destino, ec);
    if (ec) return false;
    const std::string sb = AssetPath::normalize(base.string());
    const std::string sc = AssetPath::normalize(cand.string());
    return sc == sb || (sc.size() > sb.size() && sc.compare(0, sb.size(), sb) == 0 && sc[sb.size()] == '/');
}

bool resolverDestinoPrefab(const std::string& nombreProyecto, const nlohmann::json& args,
                           std::string& nombreOut, std::string& relOut, fs::path& absOut,
                           std::string& error) {
    const fs::path srcDir(ProjectPaths::directorioSrc(nombreProyecto));
    std::string rel;
    if (args.contains("path") && args["path"].is_string() && !args["path"].get<std::string>().empty()) {
        rel = AssetPath::normalize(args["path"].get<std::string>());
        if (minusculasLocal(fs::path(rel).extension().string()) != ".prefab") {
            rel += ".prefab";
        }
        nombreOut = fs::path(rel).stem().string();
    } else if (args.contains("name") && args["name"].is_string() && !args["name"].get<std::string>().empty()) {
        nombreOut = args["name"].get<std::string>();
        if (minusculasLocal(fs::path(nombreOut).extension().string()) == ".prefab") {
            nombreOut = fs::path(nombreOut).stem().string();
        }
        rel = "Prefabs/" + nombreOut + ".prefab";
    } else {
        error = "Indica el prefab con 'name' o 'path'";
        return false;
    }

    absOut = srcDir / rel;
    if (!rutaDentroDeSrc(srcDir, absOut)) {
        error = "La ruta del prefab escapa del directorio src del proyecto: " + rel;
        return false;
    }
    relOut = AssetPath::normalize(rel);
    return true;
}

GameObject* construirArbolDesdeSpec(ContextoEscena& contexto, const nlohmann::json& spec,
                                    int parentId, const std::string& nombreProyecto,
                                    std::string& error) {
    if (!spec.is_object()) {
        error = "El campo 'spec' debe ser un objeto JSON";
        return nullptr;
    }
    nlohmann::json def = spec;
    def.erase("children");
    if (!def.contains("name") || !def["name"].is_string() || def["name"].get<std::string>().empty()) {
        def["name"] = "PrefabObj";
    }
    if (parentId > 0) def["parentId"] = parentId;

    ResultadoComando r = crearObjetoEnEscena(contexto, def, nombreProyecto);
    if (!r.respuesta.correcta) {
        error = r.respuesta.mensajeError;
        return nullptr;
    }
    const int idNuevo = r.respuesta.resultado.value("id", 0);
    GameObject* obj = findObjectById(&contexto.registro(), idNuevo);
    if (!obj) {
        error = "No se pudo localizar el objeto temporal creado para el prefab";
        return nullptr;
    }

    if (spec.contains("tag") && spec["tag"].is_string()) {
        obj->setTag(spec["tag"].get<std::string>());
    }
    if (spec.contains("active") && spec["active"].is_boolean()) {
        obj->setState(spec["active"].get<bool>());
    }

    if (spec.contains("children") && spec["children"].is_array()) {
        for (const auto& hijo : spec["children"]) {
            std::string errHijo;
            if (!construirArbolDesdeSpec(contexto, hijo, idNuevo, nombreProyecto, errHijo)) {
                error = "Error en hijo del prefab: " + errHijo;
                return nullptr;
            }
        }
    }
    return obj;
}

int contarNodos(GameObject* raiz) {
    if (!raiz) return 0;
    int total = 1;
    for (Entity* h : raiz->getChildEntities()) {
        if (auto* go = dynamic_cast<GameObject*>(h)) total += contarNodos(go);
    }
    return total;
}

void aplicarTransformJson(GameObject* obj, const nlohmann::json& spec) {
    if (!obj) return;
    if (spec.contains("name") && spec["name"].is_string() && !spec["name"].get<std::string>().empty()) {
        std::snprintf(obj->inputName, sizeof(obj->inputName), "%s", spec["name"].get<std::string>().c_str());
    }
    if (spec.contains("tag") && spec["tag"].is_string()) {
        obj->setTag(spec["tag"].get<std::string>());
    }
    if (spec.contains("active") && spec["active"].is_boolean()) {
        obj->setState(spec["active"].get<bool>());
    }
    Transform* tr = obj->getComponent<Transform>();
    if (!tr) return;
    if (spec.contains("position") && spec["position"].is_array() && spec["position"].size() == 3) {
        tr->setTranslatef(spec["position"][0].get<float>(),
                          spec["position"][1].get<float>(),
                          spec["position"][2].get<float>());
    }
    if (spec.contains("rotation") && spec["rotation"].is_array() && spec["rotation"].size() == 4) {
        tr->setRotatef(spec["rotation"][0].get<float>(),
                       spec["rotation"][1].get<float>(),
                       spec["rotation"][2].get<float>(),
                       spec["rotation"][3].get<float>());
    }
    if (spec.contains("scale") && spec["scale"].is_array() && spec["scale"].size() == 3) {
        tr->setScalef(spec["scale"][0].get<float>(),
                      spec["scale"][1].get<float>(),
                      spec["scale"][2].get<float>());
    }
}

ResultadoComando crearUnPrefabEnContexto(ContextoEscena& contexto,
                                         const std::string& nombreProyecto,
                                         const nlohmann::json& args,
                                         bool overwriteDefecto) {
    std::string nombre, rel, error;
    fs::path abs;
    if (!resolverDestinoPrefab(nombreProyecto, args, nombre, rel, abs, error)) {
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const bool overwrite = args.value("overwrite", overwriteDefecto);
    std::error_code ec;
    if (fs::exists(abs, ec) && !overwrite) {
        return ResultadoComando::fallo("already_exists",
                                       "Ya existe el prefab " + rel + " (usa overwrite=true)",
                                       codigosSalida::kErrorUso);
    }
    if (!abs.parent_path().empty()) {
        fs::create_directories(abs.parent_path(), ec);
        if (ec) {
            return ResultadoComando::fallo("create_failed",
                                           "No se pudo crear el directorio del prefab: " + ec.message(),
                                           codigosSalida::kFalloEscritura);
        }
    }

    GameObject* raiz = nullptr;
    bool esTemporal = false;
    if (args.contains("spec") && args["spec"].is_object()) {
        raiz = construirArbolDesdeSpec(contexto, args["spec"], 0, nombreProyecto, error);
        if (!raiz) {
            return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
        }
        esTemporal = true;
    } else if (args.contains("objectId") && args["objectId"].is_number_integer()) {
        raiz = findObjectById(&contexto.registro(), args["objectId"].get<int>());
        if (!raiz) {
            return ResultadoComando::fallo("object_not_found",
                                           "Objeto no encontrado: id=" + std::to_string(args["objectId"].get<int>()),
                                           codigosSalida::kRecursoNoEncontrado);
        }
    } else if (args.contains("objectName") && args["objectName"].is_string()) {
        raiz = buscarObjetoPorNombreLocal(&contexto.registro(), args["objectName"].get<std::string>());
        if (!raiz) {
            return ResultadoComando::fallo("object_not_found",
                                           "Objeto no encontrado: " + args["objectName"].get<std::string>(),
                                           codigosSalida::kRecursoNoEncontrado);
        }
    } else {
        return ResultadoComando::fallo("invalid_request",
                                       "Debes indicar 'objectId', 'objectName' o 'spec' para crear el prefab",
                                       codigosSalida::kErrorUso);
    }

    const int nodos = contarNodos(raiz);
    auto prefab = Prefab::desdeArchivo(abs.string());
    const bool ok = prefab && prefab->guardarDesdeObjeto(raiz, &contexto.editor());
    if (esTemporal) {
        contexto.editor().deleteGameObject(raiz);
    }
    if (!ok) {
        return ResultadoComando::fallo("create_failed",
                                       "No se pudo escribir el archivo .prefab: " + rel,
                                       codigosSalida::kFalloEscritura);
    }

    const std::uintmax_t tam = fs::file_size(abs, ec);
    const bool valido = Prefab::validarArchivo(abs.string());
    registrarEvento("Prefab creado: " + rel, nombreProyecto);

    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"name", nombre},
        {"path", rel},
        {"objects", nodos},
        {"sizeBytes", ec ? 0 : tam},
        {"valid", valido},
        {"created", true},
    });
}

}  // namespace

ResultadoComando prefabCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;

    ContextoEscena contexto(proyecto);
    return crearUnPrefabEnContexto(contexto, proyecto, argumentos, true);
}

ResultadoComando prefabsCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;

    const nlohmann::json* lista = nullptr;
    if (argumentos.contains("prefabs") && argumentos["prefabs"].is_array()) {
        lista = &argumentos["prefabs"];
    } else if (argumentos.contains("items") && argumentos["items"].is_array()) {
        lista = &argumentos["items"];
    }
    if (!lista || lista->empty()) {
        const std::string msg = "Se requiere un arreglo no vacío 'prefabs' (o 'items')";
        registrarErrorUso("invalid_request", msg);
        return ResultadoComando::fallo("invalid_request", msg, codigosSalida::kErrorUso);
    }

    const bool overwriteDefecto = argumentos.value("overwrite", true);
    const bool detenerEnError = argumentos.value("stopOnError", false);

    ContextoEscena contexto(proyecto);
    nlohmann::json resultados = nlohmann::json::array();
    int creados = 0;
    int fallidos = 0;

    for (std::size_t idx = 0; idx < lista->size(); ++idx) {
        const auto& item = (*lista)[idx];
        if (!item.is_object()) {
            ++fallidos;
            resultados.push_back({{"index", idx}, {"ok", false}, {"error", "Cada prefab debe ser un objeto JSON"}});
            if (detenerEnError) break;
            continue;
        }
        ResultadoComando r = crearUnPrefabEnContexto(contexto, proyecto, item, overwriteDefecto);
        if (r.respuesta.correcta) {
            ++creados;
            resultados.push_back({{"index", idx}, {"ok", true}, {"result", r.respuesta.resultado}});
        } else {
            ++fallidos;
            resultados.push_back({{"index", idx}, {"ok", false},
                                  {"code", r.respuesta.codigoError},
                                  {"error", r.respuesta.mensajeError}});
            if (detenerEnError) break;
        }
    }

    if (fallidos > 0 && creados == 0) {
        return ResultadoComando::fallo("batch_failed",
                                       "No se pudo crear ningún prefab del lote",
                                       codigosSalida::kFalloEscritura);
    }
    return ResultadoComando::exito({
        {"project", proyecto},
        {"total", lista->size()},
        {"created", creados},
        {"failed", fallidos},
        {"results", std::move(resultados)},
    });
}

ResultadoComando prefabInstanciar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;

    std::string nombre, rel, error;
    fs::path abs;
    if (!resolverDestinoPrefab(proyecto, argumentos, nombre, rel, abs, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    std::error_code ec;
    if (!fs::exists(abs, ec)) {
        registrarErrorOperacional("prefab_not_found", "No existe el prefab: " + rel);
        return ResultadoComando::fallo("prefab_not_found", "No existe el prefab: " + rel,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (!Prefab::validarArchivo(abs.string())) {
        registrarErrorOperacional("invalid_prefab", "Archivo .prefab corrupto o inválido: " + rel);
        return ResultadoComando::fallo("invalid_prefab", "Archivo .prefab corrupto o inválido: " + rel,
                                       codigosSalida::kErrorUso);
    }

    ContextoEscena contexto(proyecto);
    auto prefab = Prefab::desdeArchivo(abs.string());

    std::vector<nlohmann::json> specsInstancias;
    if (argumentos.contains("instances") && argumentos["instances"].is_array() && !argumentos["instances"].empty()) {
        for (const auto& inst : argumentos["instances"]) {
            specsInstancias.push_back(inst.is_object() ? inst : nlohmann::json::object());
        }
    } else {
        const int count = std::clamp(argumentos.value("count", 1), 1, 200);
        nlohmann::json base = nlohmann::json::object();
        for (const char* k : {"name", "tag", "active", "position", "rotation", "scale", "parentId"}) {
            if (argumentos.contains(k)) base[k] = argumentos[k];
        }
        for (int i = 0; i < count; ++i) specsInstancias.push_back(base);
    }

    nlohmann::json ids = nlohmann::json::array();
    nlohmann::json detalles = nlohmann::json::array();
    int instanciados = 0;

    for (std::size_t idx = 0; idx < specsInstancias.size(); ++idx) {
        const auto& sp = specsInstancias[idx];
        GameObject* padre = nullptr;
        const int parentId = sp.value("parentId", argumentos.value("parentId", 0));
        if (parentId > 0) {
            padre = findObjectById(&contexto.registro(), parentId);
            if (!padre) {
                detalles.push_back({{"index", idx}, {"ok", false},
                                    {"error", "Padre no encontrado: id=" + std::to_string(parentId)}});
                continue;
            }
        }
        GameObject* raiz = prefab->instanciar(&contexto.editor(), padre);
        if (!raiz) {
            detalles.push_back({{"index", idx}, {"ok", false}, {"error", "No se pudo instanciar el prefab"}});
            continue;
        }
        aplicarTransformJson(raiz, sp);
        ++instanciados;
        ids.push_back(raiz->getId());
        detalles.push_back({
            {"index", idx},
            {"ok", true},
            {"id", raiz->getId()},
            {"name", std::string(raiz->inputName)},
            {"objects", contarNodos(raiz)},
        });
    }

    if (instanciados > 0) {
        guardarEscena(contexto, proyecto);
    } else {
        return ResultadoComando::fallo("instantiate_failed",
                                       "No se pudo instanciar ninguna copia del prefab " + rel,
                                       codigosSalida::kFalloEscritura);
    }

    registrarEvento("Prefab instanciado (" + std::to_string(instanciados) + "x): " + rel, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"prefab", nombre},
        {"path", rel},
        {"instantiated", instanciados},
        {"ids", std::move(ids)},
        {"instances", std::move(detalles)},
    });
}

ResultadoComando prefabListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) return resProy;

    const fs::path srcDir(ProjectPaths::directorioSrc(proyecto));
    nlohmann::json lista = nlohmann::json::array();
    std::error_code ec;
    if (fs::exists(srcDir, ec)) {
        for (const auto& entry : fs::recursive_directory_iterator(srcDir, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            if (minusculasLocal(entry.path().extension().string()) != ".prefab") continue;
            const fs::path rel = fs::relative(entry.path(), srcDir, ec);
            const std::uintmax_t tam = fs::file_size(entry.path(), ec);
            lista.push_back({
                {"name", entry.path().stem().string()},
                {"path", AssetPath::normalize(rel.string())},
                {"sizeBytes", ec ? 0 : tam},
                {"valid", Prefab::validarArchivo(entry.path().string())},
            });
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"count", lista.size()},
        {"prefabs", std::move(lista)},
    });
}

}  // namespace funshi
