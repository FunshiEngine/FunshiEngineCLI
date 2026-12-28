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
#include "Nucleo/NucleoCLI.h"
#include "VersionCLI.h"

#include <unordered_set>

#include "Comandos/ComandosAgente.h"
#include "Comandos/ComandosAndroid.h"
#include "Comandos/Archivos/ComandosArchivos.h"
#include "Comandos/ComandosAssets.h"
#include "Comandos/ComandosShaders.h"
#include "Comandos/ComandosAssetsVista.h"
#include "Comandos/ComandosPixelArt.h"
#include "Comandos/ComandosBatch.h"
#include "Comandos/ComandosComun.h"
#include "Comandos/ComandosExportar.h"
#include "Comandos/ComandosBorrado.h"
#include "Comandos/ComandosPapelera.h"
#include "Comandos/ComandosConfig.h"
#include "Comandos/ComandosDatos.h"
#include "Comandos/ComandosControlEditor.h"
#include "Comandos/ComandosMotor.h"
#include "Comandos/Mallas/ComandosMallas.h"
#include "Comandos/Escena/ComandosEscenaCamara.h"
#include "Comandos/Escena/ComandosEscenaCatalogo.h"
#include "Comandos/ComandosDiagnosticos.h"
#include "Comandos/Escena/ComandosEscena.h"
#include "Comandos/Escena/ComandosEscenaCanvas.h"
#include "Comandos/Escena/ComandosEscenasProyecto.h"
#include "Comandos/Escena/ComandosPrefabs.h"
#include "Comandos/Escena/ComandosEscenaInspeccion.h"
#include "Comandos/ComandosProyecto.h"
#include "Comandos/ComandosRendimiento.h"
#include "Comandos/ComandosScripts.h"
#include "Comandos/ComandosInputActions.h"
#include "Escena/ContextoEscena.h"
#include "Nucleo/CatalogoComandos.h"
#include "Nucleo/AyudaComandos.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"

#include <Configuracion/ProjectPaths.h>
#include <Scenes/VigilanteEscenaExterna.h>

#include <exception>

#ifndef FUNSHI_VERSION
#define FUNSHI_VERSION "0.0.0"
#endif

namespace funshi {

namespace {

// Versión de la CLI para el comando version y la ayuda.
ResultadoComando respuestaVersion() {
    return ResultadoComando::exito({{"version", FUNSHI_VERSION}});
}

// Lista de comandos en JSON, para el comando help.
ResultadoComando respuestaAyudaComandos() {
    nlohmann::json listaComandos = nlohmann::json::array();
    for (ComandoCLI comando : todosLosComandos()) {
        listaComandos.push_back(textoDesdeComando(comando));
    }
    return ResultadoComando::exito({
        {"commands", std::move(listaComandos)},
        {"request", "JSON por stdin (--request) o archivo (--request-file)"}
    });
}

// Esquema legible por máquina de los argumentos de cada comando. Reusa la
// misma tabla que la ayuda de la TUI y el conocimiento del agente.
nlohmann::json argumentoEsquemaAJson(const ArgumentoAyuda& argumento) {
    return {
        {"name", argumento.nombre},
        {"type", argumento.tipo},
        {"required", argumento.requerido},
        {"description", argumento.descripcion},
    };
}

nlohmann::json comandoEsquemaAJson(const AyudaComando& ayuda) {
    nlohmann::json argumentos = nlohmann::json::array();
    for (const ArgumentoAyuda& argumento : ayuda.argumentos) {
        argumentos.push_back(argumentoEsquemaAJson(argumento));
    }
    return {
        {"command", ayuda.comando},
        {"description", ayuda.descripcion},
        {"usesProject", ayuda.usaProyecto},
        {"args", std::move(argumentos)},
        {"example", ayuda.ejemplo},
    };
}

ResultadoComando respuestaEsquemaComandos(const nlohmann::json& argumentos) {
    const char* claveFiltro = nullptr;
    if (argumentos.contains("command")) claveFiltro = "command";
    else if (argumentos.contains("name")) claveFiltro = "name";
    if (claveFiltro && !argumentos[claveFiltro].is_string()) {
        return ResultadoComando::fallo("invalid_request",
                                       std::string(claveFiltro) +
                                           " debe ser un texto con el comando a consultar",
                                       codigosSalida::kErrorUso);
    }
    if (claveFiltro) {
        const std::string comando = argumentos[claveFiltro].get<std::string>();
        const AyudaComando* ayuda = buscarAyudaComando(comando);
        if (!ayuda) {
            return ResultadoComando::fallo("unknown_command",
                                           "No existe el comando " + comando,
                                           codigosSalida::kErrorUso);
        }
        nlohmann::json item = comandoEsquemaAJson(*ayuda);
        item["commands"] = nlohmann::json::array({comando});
        return ResultadoComando::exito(std::move(item));
    }
    nlohmann::json comandos = nlohmann::json::array();
    for (const AyudaComando& ayuda : ayudaComandos()) {
        comandos.push_back(comandoEsquemaAJson(ayuda));
    }
    return ResultadoComando::exito({
        {"count", comandos.size()},
        {"commands", std::move(comandos)},
    });
}

// Comandos que modifican la escena en disco y deben respetar si el editor
// tiene cambios locales sin guardar (Memory/.editor_dirty).
bool esComandoMutadorEscena(ComandoCLI cmd) noexcept {
    switch (cmd) {
        case ComandoCLI::EscenaGuardar:
        case ComandoCLI::EscenaAutoSave:
        case ComandoCLI::EscenaUndo:
        case ComandoCLI::EscenaRedo:
        case ComandoCLI::EscenaObjetoCrear:
        case ComandoCLI::EscenaObjetosCrear:
        case ComandoCLI::EscenaObjetoBorrar:
        case ComandoCLI::EscenaObjetosBorrar:
        case ComandoCLI::EscenaObjetoClonar:
        case ComandoCLI::EscenaObjetoCopiarAEscena:
        case ComandoCLI::EscenaObjetoSetTransform:
        case ComandoCLI::EscenaObjetoSetComponente:
        case ComandoCLI::EscenaObjetoSetPadre:
        case ComandoCLI::EscenaObjetoDesvincularPadre:
        case ComandoCLI::EscenaObjetoAddComponente:
        case ComandoCLI::EscenaObjetoAgregarComponentes:
        case ComandoCLI::EscenaObjetoQuitarComponente:
        case ComandoCLI::EscenaObjetoQuitarComponentes:
        case ComandoCLI::EscenaObjetoSetTag:
        case ComandoCLI::EscenaObjetoSetActivo:
        case ComandoCLI::EscenaObjetoSetField:
        case ComandoCLI::EscenaMaterialAplicar:
        case ComandoCLI::EscenaTilemapCapaAgregar:
        case ComandoCLI::EscenaTilemapCapaQuitar:
        case ComandoCLI::EscenaTilemapCapaEditar:
        case ComandoCLI::EscenaTilemapPintar:
        case ComandoCLI::EscenaUiWidgetSet:
        case ComandoCLI::EscenaUiWidgetQuitar:
        case ComandoCLI::EscenaUiGrupoSet:
        case ComandoCLI::EscenaCanvasElementoAgregar:
        case ComandoCLI::EscenaCanvasElementoConfigurar:
        case ComandoCLI::EscenasProyectoCrear:
        case ComandoCLI::EscenasProyectoEliminar:
        case ComandoCLI::EscenasProyectoRenombrar:
        case ComandoCLI::EscenasProyectoFijarInicial:
        case ComandoCLI::EscenasProyectoDuplicar:
        case ComandoCLI::PrefabInstanciar:
            return true;
        default:
            return false;
    }
}

bool esComandoConContextoEscena(ComandoCLI cmd) noexcept {
    switch (cmd) {
        case ComandoCLI::EscenaListar:
        case ComandoCLI::EscenaObjetos:
        case ComandoCLI::EscenaObjetoObtener:
        case ComandoCLI::EscenaObjetoPosicionGlobal:
        case ComandoCLI::EscenaObjetoSetTransform:
        case ComandoCLI::EscenaObjetoSetComponente:
        case ComandoCLI::EscenaJerarquia:
        case ComandoCLI::EscenaGuardar:
        case ComandoCLI::EscenaObjetoSetPadre:
        case ComandoCLI::EscenaObjetoAddComponente:
        case ComandoCLI::EscenaObjetoCrear:
        case ComandoCLI::EscenaObjetosCrear:
        case ComandoCLI::EscenaObjetoAgregarComponentes:
        case ComandoCLI::EscenaObjetoQuitarComponentes:
        case ComandoCLI::EscenaObjetoClonar:
        case ComandoCLI::EscenaObjetoCopiarAEscena:
        case ComandoCLI::EscenaObjetoQuitarComponente:
        case ComandoCLI::EscenaObjetoDesvincularPadre:
        case ComandoCLI::EscenaObjetoSetTag:
        case ComandoCLI::EscenaObjetoSetActivo:
        case ComandoCLI::EscenaObjetoComponentes:
        case ComandoCLI::EscenaObjetoBuscarPorTag:
        case ComandoCLI::EscenaObjetoBuscarPorNombre:
        case ComandoCLI::EscenaObjetoGetGlobalTransform:
        case ComandoCLI::EscenaViewport:
        case ComandoCLI::EscenaBounds:
        case ComandoCLI::EscenaBounds3D:
        case ComandoCLI::EscenaFisicaAuditar:
        case ComandoCLI::EscenaSolapamientoAuditar:
        case ComandoCLI::EscenaNivelAuditar:
        case ComandoCLI::EscenaColliderAutofit:
        case ComandoCLI::EscenaRender:
        case ComandoCLI::EscenaRender3D:
        case ComandoCLI::EscenaSimular:
        case ComandoCLI::EscenaMaterialAplicar:
        case ComandoCLI::EscenaTilemapInfo:
        case ComandoCLI::EscenaTilemapCapaAgregar:
        case ComandoCLI::EscenaTilemapCapaQuitar:
        case ComandoCLI::EscenaTilemapCapaEditar:
        case ComandoCLI::EscenaTilemapPintar:
        case ComandoCLI::EscenaTilemapLeerTile:
        case ComandoCLI::EscenaUiListar:
        case ComandoCLI::EscenaUiWidgetSet:
        case ComandoCLI::EscenaUiWidgetQuitar:
        case ComandoCLI::EscenaUiGrupoSet:
        case ComandoCLI::EscenaUiLayout:
        case ComandoCLI::EscenaUiCapaAgregar:
        case ComandoCLI::EscenaUiCapaEditar:
        case ComandoCLI::EscenaUiCapaQuitar:
        case ComandoCLI::EscenaCanvasArbol:
        case ComandoCLI::EscenaCanvasElementoAgregar:
        case ComandoCLI::EscenaCanvasElementoConfigurar:
        case ComandoCLI::EscenaUiAuditar:
        case ComandoCLI::EscenaObjetoBorrar:
        case ComandoCLI::EscenaObjetosBorrar:
        case ComandoCLI::EscenaScriptCompilar:
        case ComandoCLI::EscenaScriptRecargar:
        case ComandoCLI::EscenaUndo:
        case ComandoCLI::EscenaRedo:
        case ComandoCLI::EscenaAutoSave:
        case ComandoCLI::EscenaObjetoSetField:
        case ComandoCLI::EscenaCamaraActivar:
        case ComandoCLI::PrefabCrear:
        case ComandoCLI::PrefabsCrear:
        case ComandoCLI::PrefabInstanciar:
            return true;
        default:
            return false;
    }
}

}  // namespace

namespace {

thread_local int g_profundidadBatch = 0;
thread_local std::unordered_set<std::string> g_proyectosValidadosBatch;

}  // namespace

AmbitoBatchEscena::AmbitoBatchEscena() {
    if (g_profundidadBatch == 0) {
        g_proyectosValidadosBatch.clear();
    }
    ++g_profundidadBatch;
}

AmbitoBatchEscena::~AmbitoBatchEscena() {
    if (g_profundidadBatch > 0) --g_profundidadBatch;
    if (g_profundidadBatch == 0) {
        g_proyectosValidadosBatch.clear();
    }
}

ResultadoComando ejecutarSolicitud(const Solicitud& solicitud) {
    // Los errores de uso se devuelven solo como respuesta; los operacionales
    // también se registran en el historial compartido.
    // El proyecto elegido por --project (o por una UI) se inyecta como
    // args.project cuando la solicitud no trae uno propio.
    nlohmann::json argumentos = solicitud.argumentos;
    if (argumentos.is_object() && !solicitud.rutaProyecto.empty() &&
        !argumentos.contains("project")) {
        argumentos["project"] = solicitud.rutaProyecto;
    }
    if (argumentos.is_object() && !solicitud.escena.empty() &&
        !argumentos.contains("scene")) {
        argumentos["scene"] = solicitud.escena;
    }

    try {
        const ComandoCLI cmd = comandoDesdeTexto(solicitud.comando);
        std::string escenaSeleccionada = solicitud.escena;
        if (argumentos.is_object() && argumentos.contains("scene") &&
            argumentos["scene"].is_string()) {
            escenaSeleccionada = argumentos["scene"].get<std::string>();
        }
        if (esComandoConContextoEscena(cmd) && !escenaSeleccionada.empty()) {
            nlohmann::json copiaArgs = argumentos;
            std::string proyecto;
            ResultadoComando resTmp;
            if (resolverProyectoDesdeArgs(copiaArgs, proyecto, resTmp)) {
                const EscenaResuelta resEsc = resolverEscenaProyecto(proyecto, escenaSeleccionada);
                if (!resEsc.encontrada) {
                    registrarErrorOperacional("scene_not_found", resEsc.error);
                    return ResultadoComando::fallo("scene_not_found", resEsc.error,
                                                   codigosSalida::kRecursoNoEncontrado);
                }
            }
        }
        AmbitoEscenaCLI ambitoEscena(escenaSeleccionada);
        if (esComandoMutadorEscena(cmd) && !argumentos.value("force", false)) {
            nlohmann::json copiaArgs = argumentos;
            std::string proyecto;
            ResultadoComando resTmp;
            if (resolverProyectoDesdeArgs(copiaArgs, proyecto, resTmp)) {
                const bool yaValidadoEnBatch =
                    (g_profundidadBatch > 0) &&
                    (g_proyectosValidadosBatch.count(proyecto) > 0);
                if (!yaValidadoEnBatch) {
                    int pidEditor = 0;
                    const std::string dirMem = ProjectPaths::directorioMemory(proyecto);
                    if (VigilanteEscenaExterna::hayCambiosSinGuardarEnDisco(dirMem, &pidEditor)) {
                        const std::string msg =
                            "El editor (PID " + std::to_string(pidEditor) +
                            ") tiene cambios sin guardar en la escena de '" + proyecto +
                            "'. Guardá primero en el editor (Ctrl+S) y volvé a intentar.";
                        registrarErrorOperacional("editor_unsaved_changes", msg);
                        return ResultadoComando::fallo("editor_unsaved_changes", msg,
                                                       codigosSalida::kErrorUso);
                    }
                    if (g_profundidadBatch > 0) {
                        g_proyectosValidadosBatch.insert(proyecto);
                    }
                }
            }
        }
        switch (cmd) {
            case ComandoCLI::Ayuda:
                return respuestaAyudaComandos();
            case ComandoCLI::Version:
                return respuestaVersion();
            case ComandoCLI::ProyectoCrear:
                return proyectoCrear(argumentos);
            case ComandoCLI::ProyectoListar:
                return proyectoListar(argumentos);
            case ComandoCLI::ProyectoConfigLeer:
                return proyectoConfigLeer(argumentos);
            case ComandoCLI::ProyectoSrcCrear:
                return proyectoSrcCrear(argumentos);
            case ComandoCLI::ProyectoSrcListar:
                return proyectoSrcListar(argumentos);
            case ComandoCLI::ProyectoSrcLeer:
                return proyectoSrcLeer(argumentos);
            case ComandoCLI::ProyectoSrcEscribir:
                return proyectoSrcEscribir(argumentos);
            case ComandoCLI::ProyectoSrcEscribirLote:
                return proyectoSrcEscribirLote(argumentos);
            case ComandoCLI::ProyectoSrcParchear:
                return proyectoSrcParchear(argumentos);
            case ComandoCLI::ProyectoSrcBorrar:
                return proyectoSrcBorrar(argumentos);
            case ComandoCLI::ProyectoSrcRenombrar:
                return proyectoSrcRenombrar(argumentos);
            case ComandoCLI::ProyectoSaveLeer:
                return proyectoSaveLeer(argumentos);
            case ComandoCLI::ProyectoSaveEscribir:
                return proyectoSaveEscribir(argumentos);
            case ComandoCLI::ProyectoSaveLimpiar:
                return proyectoSaveLimpiar(argumentos);
            case ComandoCLI::ProyectoRendimientoLeer:
                return proyectoRendimientoLeer(argumentos);
            case ComandoCLI::ProyectoRendimientoEscribir:
                return proyectoRendimientoEscribir(argumentos);
            case ComandoCLI::ProyectoDirImportar:
                return proyectoDirImportar(argumentos);
            case ComandoCLI::ProyectoSincronizar:
                return proyectoSincronizar(argumentos);
            case ComandoCLI::ProyectoFsCrear:
                return proyectoFsCrear(argumentos);
            case ComandoCLI::ArchivoCrear:
                return archivoCrear(argumentos);
            case ComandoCLI::EscenaListar:
                return escenaListar(argumentos);
            case ComandoCLI::EscenaObjetos:
                return escenaObjetos(argumentos);
            case ComandoCLI::EscenaObjetoObtener:
                return escenaObjetoObtener(argumentos);
            case ComandoCLI::EscenaObjetoPosicionGlobal:
                return escenaObjetoPosicionGlobal(argumentos);
            case ComandoCLI::EscenaObjetoSetTransform:
                return escenaObjetoSetTransform(argumentos);
            case ComandoCLI::EscenaObjetoSetComponente:
                return escenaObjetoSetComponente(argumentos);
            case ComandoCLI::EscenaJerarquia:
                return escenaJerarquia(argumentos);
            case ComandoCLI::EscenaGuardar:
                return escenaGuardar(argumentos);
            case ComandoCLI::EscenaObjetoSetPadre:
                return escenaObjetoSetPadre(argumentos);
            case ComandoCLI::EscenaObjetoAddComponente:
                return escenaObjetoAddComponente(argumentos);
            case ComandoCLI::EscenaObjetoCrear:
                return escenaObjetoCrear(argumentos);
            case ComandoCLI::EscenaObjetosCrear:
                return escenaObjetosCrear(argumentos);
            case ComandoCLI::EscenaObjetoAgregarComponentes:
                return escenaObjetoAgregarComponentes(argumentos);
            case ComandoCLI::EscenaObjetoQuitarComponentes:
                return escenaObjetoQuitarComponentes(argumentos);
            case ComandoCLI::EscenaObjetoClonar:
                return escenaObjetoClonar(argumentos);
            case ComandoCLI::EscenaObjetoCopiarAEscena:
                return escenaObjetoCopiarAEscena(argumentos);
            case ComandoCLI::EscenaObjetoQuitarComponente:
                return escenaObjetoQuitarComponente(argumentos);
            case ComandoCLI::EscenaObjetoDesvincularPadre:
                return escenaObjetoDesvincularPadre(argumentos);
            case ComandoCLI::EscenaObjetoSetTag:
                return escenaObjetoSetTag(argumentos);
            case ComandoCLI::EscenaObjetoSetActivo:
                return escenaObjetoSetActivo(argumentos);
            case ComandoCLI::EscenaObjetoComponentes:
                return escenaObjetoComponentes(argumentos);
            case ComandoCLI::EscenaObjetoBuscarPorTag:
                return escenaObjetoBuscarPorTag(argumentos);
            case ComandoCLI::EscenaObjetoBuscarPorNombre:
                return escenaObjetoBuscarPorNombre(argumentos);
            case ComandoCLI::EscenaObjetoGetGlobalTransform:
                return escenaObjetoGetGlobalTransform(argumentos);
            case ComandoCLI::EscenaViewport:
                return escenaViewport(argumentos);
            case ComandoCLI::EscenaBounds:
                return escenaBounds(argumentos);
            case ComandoCLI::EscenaBounds3D:
                return escenaBounds3D(argumentos);
            case ComandoCLI::EscenaFisicaAuditar:
                return escenaFisicaAuditar(argumentos);
            case ComandoCLI::EscenaSolapamientoAuditar:
                return escenaSolapamientoAuditar(argumentos);
            case ComandoCLI::EscenaNivelAuditar:
                return escenaNivelAuditar(argumentos);
            case ComandoCLI::EscenaColliderAutofit:
                return escenaColliderAutofit(argumentos);
            case ComandoCLI::EscenaRender:
                return escenaRender(argumentos);
            case ComandoCLI::EscenaRender3D:
                return escenaRender3D(argumentos);
            case ComandoCLI::EscenaSimular:
                return escenaSimular(argumentos);
            case ComandoCLI::EscenaMaterialAplicar:
                return escenaMaterialAplicar(argumentos);
            case ComandoCLI::EscenaTilemapInfo:
                return escenaTilemapInfo(argumentos);
            case ComandoCLI::EscenaTilemapCapaAgregar:
                return escenaTilemapCapaAgregar(argumentos);
            case ComandoCLI::EscenaTilemapCapaQuitar:
                return escenaTilemapCapaQuitar(argumentos);
            case ComandoCLI::EscenaTilemapCapaEditar:
                return escenaTilemapCapaEditar(argumentos);
            case ComandoCLI::EscenaTilemapPintar:
                return escenaTilemapPintar(argumentos);
            case ComandoCLI::EscenaTilemapLeerTile:
                return escenaTilemapLeerTile(argumentos);
            case ComandoCLI::EscenaUiListar:
                return escenaUiListar(argumentos);
            case ComandoCLI::EscenaUiWidgetSet:
                return escenaUiWidgetSet(argumentos);
            case ComandoCLI::EscenaUiWidgetQuitar:
                return escenaUiWidgetQuitar(argumentos);
            case ComandoCLI::EscenaUiGrupoSet:
                return escenaUiGrupoSet(argumentos);
            case ComandoCLI::EscenaUiLayout:
                return escenaUiLayout(argumentos);
            case ComandoCLI::EscenaUiCapaAgregar:
                return escenaUiCapaAgregar(argumentos);
            case ComandoCLI::EscenaUiCapaEditar:
                return escenaUiCapaEditar(argumentos);
            case ComandoCLI::EscenaUiCapaQuitar:
                return escenaUiCapaQuitar(argumentos);
            case ComandoCLI::AssetImportar:
                return assetImportar(argumentos);
            case ComandoCLI::AssetListar:
                return assetListar(argumentos);
            case ComandoCLI::AssetBorrar:
                return assetBorrar(argumentos);
            case ComandoCLI::AssetInfo:
                return assetInfo(argumentos);
            case ComandoCLI::AssetAudioInfo:
                return assetAudioInfo(argumentos);
            case ComandoCLI::AssetCrear:
                return assetCrear(argumentos);
            case ComandoCLI::AssetMaterialCrear:
                return assetMaterialCrear(argumentos);
            case ComandoCLI::AssetSkyboxCrear:
                return assetSkyboxCrear(argumentos);
            case ComandoCLI::AssetMallaCrear:
                return assetMallaCrear(argumentos);
            case ComandoCLI::AssetMeshInfo:
                return assetMeshInfo(argumentos);
            case ComandoCLI::AssetMeshAnimations:
                return assetMeshAnimations(argumentos);
            case ComandoCLI::AssetMeshOptimize:
                return assetMeshOptimize(argumentos);
            case ComandoCLI::AssetMeshExport:
                return assetMeshExport(argumentos);
            case ComandoCLI::AssetThumbnail:
                return assetThumbnail(argumentos);
            case ComandoCLI::AssetOrphans:
                return assetOrphans(argumentos);
            case ComandoCLI::AssetMusicaCrear:
                return assetMusicaCrear(argumentos);
            case ComandoCLI::AssetsCrearLote:
                return assetsCrearLote(argumentos);
            case ComandoCLI::Batch:
                return ejecutarBatch(argumentos);
            case ComandoCLI::PrefabCrear:
                return prefabCrear(argumentos);
            case ComandoCLI::PrefabsCrear:
                return prefabsCrear(argumentos);
            case ComandoCLI::PrefabInstanciar:
                return prefabInstanciar(argumentos);
            case ComandoCLI::PrefabListar:
                return prefabListar(argumentos);
            case ComandoCLI::ProyectoExportar:
                return proyectoExportar(argumentos);
            case ComandoCLI::ScriptBorrar:
                return scriptBorrar(argumentos);
            case ComandoCLI::EscenaObjetoBorrar:
                return escenaObjetoBorrar(argumentos);
            case ComandoCLI::EscenaObjetosBorrar:
                return escenaObjetosBorrar(argumentos);
            case ComandoCLI::PapeleraListar:
                return papeleraListar(argumentos);
            case ComandoCLI::PapeleraRestaurar:
                return papeleraRestaurar(argumentos);
            case ComandoCLI::PapeleraVaciar:
                return papeleraVaciar(argumentos);
            case ComandoCLI::AssetValidar:
                return assetValidar(argumentos);
            case ComandoCLI::AssetListarExtensiones:
                return assetListarExtensiones(argumentos);
            case ComandoCLI::AssetSpriteSlice:
                return assetSpriteSlice(argumentos);
            case ComandoCLI::AssetTilesetValidar:
                return assetTilesetValidar(argumentos);
            case ComandoCLI::AssetShaderValidar:
                return assetShaderValidar(argumentos);
            case ComandoCLI::AssetPixelRender:
                return assetPixelRender(argumentos);
            case ComandoCLI::AssetPixelQuantize:
                return assetPixelQuantize(argumentos);
            case ComandoCLI::AssetPixelPalette:
                return assetPixelPalette(argumentos);
            case ComandoCLI::AssetPixelTileset:
                return assetPixelTileset(argumentos);
            case ComandoCLI::AssetPixelGenerate:
                return assetPixelGenerate(argumentos);
            case ComandoCLI::AssetTerrainGenerate:
                return assetTerrainGenerate(argumentos);
            case ComandoCLI::AssetTerrainInfo:
                return assetTerrainInfo(argumentos);
            case ComandoCLI::AssetTerrainResize:
                return assetTerrainResize(argumentos);
            case ComandoCLI::ScriptListar:
                return scriptListar(argumentos);
            case ComandoCLI::ScriptCompilar:
                return scriptCompilar(argumentos);
            case ComandoCLI::EscenaScriptCompilar:
                return escenaScriptCompilar(argumentos);
            case ComandoCLI::EscenaScriptRecargar:
                return escenaScriptRecargar(argumentos);
            case ComandoCLI::EscenaUndo:
                return escenaUndo(argumentos);
            case ComandoCLI::EscenaRedo:
                return escenaRedo(argumentos);
            case ComandoCLI::EscenaAutoSave:
                return escenaAutoSave(argumentos);
            case ComandoCLI::EscenaObjetoSetField:
                return escenaObjetoSetField(argumentos);
            case ComandoCLI::DiagnosticoListar:
                return diagnosticoListar(argumentos);
            case ComandoCLI::DiagnosticoLimpiar:
                return diagnosticoLimpiar(argumentos);
            case ComandoCLI::DatosRutas:
                return datosRutas(argumentos);
            case ComandoCLI::DatosListar:
                return datosListar(argumentos);
            case ComandoCLI::DatosCopiar:
                return datosCopiar(argumentos);
            case ComandoCLI::ComponenteEsquema:
                return componenteEsquema(argumentos);
            case ComandoCLI::ComandoEsquema:
                return respuestaEsquemaComandos(argumentos);
            case ComandoCLI::ProyectoConfigEscribir:
                return proyectoConfigEscribir(argumentos);
            case ComandoCLI::EscenaCamaraActivar:
                return escenaCamaraActivar(argumentos);
            case ComandoCLI::MotorLanzar:
                return motorLanzar(argumentos);
            case ComandoCLI::EditorEstado:
            case ComandoCLI::EditorPlay:
            case ComandoCLI::EditorDepurar:
            case ComandoCLI::EditorPausar:
            case ComandoCLI::EditorReanudar:
            case ComandoCLI::EditorDetener:
            case ComandoCLI::EditorReiniciar:
            case ComandoCLI::EditorAvanzar:
            case ComandoCLI::EditorTeclas:
            case ComandoCLI::EditorMouse:
            case ComandoCLI::EditorCaptura:
            case ComandoCLI::EditorConsola:
            case ComandoCLI::EditorEstadisticas:
                return controlEditor(textoDesdeComando(cmd), argumentos);
            case ComandoCLI::EscenaEstadisticas:
                return escenaEstadisticas(argumentos);
            case ComandoCLI::DiagnosticoUltimas:
                return diagnosticoUltimas(argumentos);
            case ComandoCLI::CliConfigLeer:
                return cliConfigLeer(argumentos);
            case ComandoCLI::CliConfigEscribir:
                return cliConfigEscribir(argumentos);
            case ComandoCLI::CliModelosListar:
                return cliModelosListar(argumentos);
            case ComandoCLI::AgenteProcesar:
                return agenteProcesar(argumentos);
            case ComandoCLI::InputAccionesListar:
                return inputAccionesListar(argumentos);
            case ComandoCLI::InputAccionSet:
                return inputAccionSet(argumentos);
            case ComandoCLI::InputAccionEliminar:
                return inputAccionEliminar(argumentos);
            case ComandoCLI::InputBindingAgregar:
                return inputBindingAgregar(argumentos);
            case ComandoCLI::InputBindingEliminar:
                return inputBindingEliminar(argumentos);
            case ComandoCLI::InputPresetAplicar:
                return inputPresetAplicar(argumentos);
            case ComandoCLI::ToolchainEstado:
                return toolchainEstado(argumentos);
            case ComandoCLI::ToolchainInstalar:
                return toolchainInstalar(argumentos);
            case ComandoCLI::AndroidDispositivos:
                return androidDispositivos(argumentos);
            case ComandoCLI::AndroidDesplegar:
                return androidDesplegar(argumentos);
            case ComandoCLI::AndroidLogcat:
                return androidLogcat(argumentos);
            case ComandoCLI::AndroidCaptura:
                return androidCaptura(argumentos);
            case ComandoCLI::ExportarInspeccionar:
                return exportarInspeccionar(argumentos);
            case ComandoCLI::EscenasProyectoListar:
                return escenasProyectoListar(argumentos);
            case ComandoCLI::EscenasProyectoCrear:
                return escenasProyectoCrear(argumentos);
            case ComandoCLI::EscenasProyectoEliminar:
                return escenasProyectoEliminar(argumentos);
            case ComandoCLI::EscenasProyectoRenombrar:
                return escenasProyectoRenombrar(argumentos);
            case ComandoCLI::EscenasProyectoFijarInicial:
                return escenasProyectoFijarInicial(argumentos);
            case ComandoCLI::EscenasProyectoValidar:
                return escenasProyectoValidar(argumentos);
            case ComandoCLI::EscenasProyectoDuplicar:
                return escenasProyectoDuplicar(argumentos);
            case ComandoCLI::EscenaCanvasArbol:
                return escenaCanvasArbol(argumentos);
            case ComandoCLI::EscenaCanvasElementoAgregar:
                return escenaCanvasElementoAgregar(argumentos);
            case ComandoCLI::EscenaCanvasElementoConfigurar:
                return escenaCanvasElementoConfigurar(argumentos);
            case ComandoCLI::EscenaUiAuditar:
                return escenaUiAuditar(argumentos);
            case ComandoCLI::AssetAudioAudit:
                return assetAudioAudit(argumentos);
            case ComandoCLI::ScriptCacheLimpiar:
                return scriptCacheLimpiar(argumentos);
            case ComandoCLI::LogsUltimas:
                return logsUltimas(argumentos);
            case ComandoCLI::Desconocido: {
                const std::string mensaje = "Comando no encontrado: " + solicitud.comando;
                registrarErrorUso("unknown_command", mensaje);
                return ResultadoComando::fallo("unknown_command", mensaje,
                                               codigosSalida::kErrorUso);
            }
        }
        // inalcanzable con switch exhaustivo; se deja por robustez.
        return ResultadoComando::fallo("unknown_command", "Comando no reconocido",
                                       codigosSalida::kErrorUso);
    } catch (const nlohmann::json::exception& excepcion) {
        const std::string mensaje =
            "Argumento inválido o inconsistente: " + std::string(excepcion.what());
        registrarErrorUso("invalid_request", mensaje);
        return ResultadoComando::fallo("invalid_request", mensaje,
                                       codigosSalida::kErrorUso);
    } catch (const std::exception& excepcion) {
        const std::string mensaje = std::string("Fallo al ejecutar el comando: ") +
                                    excepcion.what();
        registrarErrorOperacional("internal_error", mensaje);
        return ResultadoComando::fallo("internal_error", mensaje,
                                       codigosSalida::kFalloGeneral);
    }
}

std::string textoAyuda() {
    std::string comandos;
    for (ComandoCLI comando : todosLosComandos()) {
        if (!comandos.empty()) comandos += ", ";
        comandos += textoDesdeComando(comando);
    }

    return std::string("Funshi CLI ") + FUNSHI_VERSION + "\n" +
           "Uso:\n" +
           "  FunshiCLI help | version\n" +
           "  FunshiCLI --tui\n" +
           "  FunshiCLI --chat\n" +
           "  FunshiCLI [--project NOMBRE|RUTA] [--scene NOMBRE|ID] [--data-dir RUTA] <comando> [clave=valor ...]\n" +
           "  FunshiCLI [--project NOMBRE|RUTA] [--scene NOMBRE|ID] [--data-dir RUTA] --request\n" +
           "  FunshiCLI [--project NOMBRE|RUTA] [--scene NOMBRE|ID] [--data-dir RUTA] --request-file ARCHIVO.json\n" +
           "  FunshiCLI [--project NOMBRE|RUTA] [--scene NOMBRE|ID] [--data-dir RUTA] --serve-jsonl\n" +
           "Puedes invocar cualquier comando directamente (ej. FunshiCLI --project Pong scene.list)\n" +
           "o enviar una solicitud JSON por stdin (--request), archivo (--request-file) o sesion\n" +
           "persistente linea a linea (--serve-jsonl, usada por FunshiEngineMCP). --tui abre\n" +
           "la interfaz interactiva de terminal (6 pestañas). --chat abre\n" +
           "directamente la pestaña Chat Silvy. --project elige el proyecto si\n" +
           "args.project falta. --data-dir fuerza la carpeta de datos y tiene\n" +
           "prioridad sobre la configuracion guardada, FUNSHI_DATA_DIR y FUNSHI_HOME.\n" +
           "Comandos: " + comandos + "\n";
}

}  // namespace funshi
