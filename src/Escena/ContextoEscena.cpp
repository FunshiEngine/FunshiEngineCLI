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
#include "Escena/ContextoEscena.h"

#include <Configuracion/EditorConfig.h>
#include <Configuracion/ProjectPaths.h>
#include <Scenes/Indice/IndiceEscenas.h>
#include <Scenes/Serializacion/ManifiestoAssets.h>

#include <filesystem>
#include <map>
#include <system_error>

namespace funshi {

namespace {

thread_local std::string g_escenaActualCLI;

// Estado de la sesion de escenas compartidas (ver SesionEscenas).
thread_local bool g_sesionActiva = false;
thread_local bool g_sesionSuspendida = false;

}  // namespace

AmbitoEscenaCLI::AmbitoEscenaCLI(const std::string& escena)
    : anterior_(g_escenaActualCLI) {
    g_escenaActualCLI = escena;
}

AmbitoEscenaCLI::~AmbitoEscenaCLI() {
    g_escenaActualCLI = anterior_;
}

const std::string& AmbitoEscenaCLI::actual() noexcept {
    return g_escenaActualCLI;
}

EscenaResuelta resolverEscenaProyecto(const std::string& nombreProyecto,
                                      const std::string& escenaNombreOId) {
    EscenaResuelta out;
    IndiceEscenas::Indice indice;
    std::string errIndice;
    if (!IndiceEscenas::leer(ProjectPaths::rutaIndiceEscenas(nombreProyecto), indice, errIndice)) {
        indice = IndiceEscenas::porDefecto();
    }

    if (escenaNombreOId.empty()) {
        // Sin --scene: mantener compatibilidad historica con Binarios/Scene
        // (la entrada "principal" si existe, o el prefijo por defecto).
        const IndiceEscenas::Entrada* principal =
            IndiceEscenas::buscarPorId(indice, IndiceEscenas::kIdPrincipal);
        if (principal) {
            out.encontrada = true;
            out.id = principal->id;
            out.nombre = principal->nombre;
            out.prefijoRelativo = principal->prefijo;
            out.prefijoAbsoluto = ProjectPaths::rutaEscena(nombreProyecto, principal->prefijo);
            return out;
        }
        out.encontrada = true;
        out.id = IndiceEscenas::kIdPrincipal;
        out.nombre = IndiceEscenas::kNombrePrincipal;
        out.prefijoRelativo = IndiceEscenas::kPrefijoPrincipal;
        out.prefijoAbsoluto = ProjectPaths::rutaScenePrefijo(nombreProyecto);
        return out;
    }

    const IndiceEscenas::Entrada* entrada =
        IndiceEscenas::buscarPorId(indice, escenaNombreOId);
    if (!entrada) {
        entrada = IndiceEscenas::buscarPorNombre(indice, escenaNombreOId);
    }
    if (!entrada) {
        out.encontrada = false;
        out.error = "No existe la escena '" + escenaNombreOId +
                    "' en Memory/Escenas.json del proyecto '" + nombreProyecto + "'";
        return out;
    }

    out.encontrada = true;
    out.id = entrada->id;
    out.nombre = entrada->nombre;
    out.prefijoRelativo = entrada->prefijo;
    out.prefijoAbsoluto = ProjectPaths::rutaEscena(nombreProyecto, entrada->prefijo);
    return out;
}

ContextoEscena::RaizAssets::RaizAssets(const std::string& srcProyecto)
    : anterior_(EditorConfig::raizAssetsFijada()) {
    EditorConfig::fijarRaizAssets(srcProyecto);
}

ContextoEscena::RaizAssets::~RaizAssets() {
    if (anterior_.empty()) EditorConfig::limpiarRaizAssets();
    else EditorConfig::fijarRaizAssets(anterior_);
}

ContextoEscena::Estado::Estado()
    : assets(std::make_unique<AssimpMeshLoader>()),
      editor(&registry, &physics, &events, &assets),
      serializer(&registry, &editor, &assets) {
    editor.setAssetManager(&assets);
}

namespace {

// Clave: proyecto + prefijo absoluto de la escena.
template <class E>
std::map<std::string, std::shared_ptr<E>>& cacheSesion() {
    thread_local std::map<std::string, std::shared_ptr<E>> cache;
    return cache;
}

}  // namespace

ContextoEscena::ContextoEscena(const std::string& nombreProyecto,
                               const std::string& escenaNombreOId)
    : raiz_(ProjectPaths::directorioSrc(nombreProyecto)) {
    const std::string objetivo =
        escenaNombreOId.empty() ? AmbitoEscenaCLI::actual() : escenaNombreOId;
    const EscenaResuelta res = resolverEscenaProyecto(nombreProyecto, objetivo);

    const bool compartir = res.encontrada && g_sesionActiva && !g_sesionSuspendida;
    const std::string clave = nombreProyecto + '\n' + res.prefijoAbsoluto;
    if (compartir) {
        auto& cache = cacheSesion<Estado>();
        auto it = cache.find(clave);
        if (it != cache.end()) {
            estado_ = it->second;
            return;
        }
    }

    estado_ = std::make_shared<Estado>();
    Estado& e = *estado_;
    e.proyecto = nombreProyecto;
    e.escenaValida = res.encontrada;
    e.errorEscena = res.error;
    if (!res.encontrada) {
        e.prefijoEscena = ProjectPaths::rutaScenePrefijo(nombreProyecto);
        return;
    }
    e.prefijoEscena = res.prefijoAbsoluto;
    e.idEscena = res.id;
    e.nombreEscena = res.nombre;
    const std::string pathTxt = e.prefijoEscena + "BBDDObjetos.txt";
    const std::string semiPath = e.prefijoEscena + "/";
    e.serializer.load(pathTxt, semiPath);
    e.editor.registerSceneRigidBodies();

    if (compartir) {
        e.compartido = true;
        cacheSesion<Estado>()[clave] = estado_;
    }
}

SceneRegistry& ContextoEscena::registro() {
    return estado_->registry;
}

EditorController& ContextoEscena::editor() {
    return estado_->editor;
}

// Convencion del motor: el serializador recibe el prefijo del archivo de
// indice, escribe los binarios de objetos en la subcarpeta Scene y sincroniza
// el manifiesto SceneAssets.json para que el editor no pise los cambios al
// reabrir el proyecto.
void ContextoEscena::guardarEstado(Estado& estado, const std::string& nombreProyecto) {
    const std::string prefijo = estado.prefijoEscena.empty()
                                    ? ProjectPaths::rutaScenePrefijo(nombreProyecto)
                                    : estado.prefijoEscena;
    std::error_code ec;
    std::filesystem::create_directories(prefijo, ec);
    estado.serializer.save(prefijo);
    ManifiestoAssets::guardar(prefijo + "SceneAssets.json", estado.registry.getGameObjects());
    estado.pendiente = false;
}

void ContextoEscena::guardar(const std::string& nombreProyecto) {
    if (estado_->compartido && g_sesionActiva) {
        estado_->pendiente = true;
        return;
    }
    guardarEstado(*estado_, nombreProyecto);
}

// ---------------------------------------------------------------------------
// SesionEscenas
// ---------------------------------------------------------------------------

SesionEscenas::SesionEscenas() {
    if (g_sesionActiva) return;
    g_sesionActiva = true;
    g_sesionSuspendida = false;
    duenia_ = true;
}

SesionEscenas::~SesionEscenas() {
    if (!duenia_) return;
    descartar();
    g_sesionActiva = false;
    g_sesionSuspendida = false;
}

bool SesionEscenas::activa() noexcept {
    return g_sesionActiva;
}

SesionEscenas::Guardado SesionEscenas::guardarPendientes() {
    Guardado out;
    for (auto& [clave, estado] : cacheSesion<ContextoEscena::Estado>()) {
        if (!estado || !estado->pendiente) continue;
        try {
            ContextoEscena::RaizAssets raiz(ProjectPaths::directorioSrc(estado->proyecto));
            ContextoEscena::guardarEstado(*estado, estado->proyecto);
            ++out.guardadas;
        } catch (const std::exception& ex) {
            out.error = "No se pudo guardar la escena " + estado->prefijoEscena + ": " + ex.what();
            return out;
        }
    }
    return out;
}

SesionEscenas::Guardado SesionEscenas::guardarYVaciar() {
    Guardado out = guardarPendientes();
    if (out.error.empty()) cacheSesion<ContextoEscena::Estado>().clear();
    return out;
}

std::size_t SesionEscenas::descartar() {
    auto& cache = cacheSesion<ContextoEscena::Estado>();
    std::size_t pendientes = 0;
    for (auto& [clave, estado] : cache) {
        if (!estado) continue;
        if (estado->pendiente) ++pendientes;
        // Un contexto que siga vivo con este estado ya no se comparte.
        estado->compartido = false;
        estado->pendiente = false;
    }
    cache.clear();
    return pendientes;
}

SesionEscenas::Suspension::Suspension(bool suspender) : anterior_(g_sesionSuspendida) {
    if (suspender) g_sesionSuspendida = true;
}

SesionEscenas::Suspension::~Suspension() {
    g_sesionSuspendida = anterior_;
}

}  // namespace funshi
