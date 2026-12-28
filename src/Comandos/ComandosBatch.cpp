/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosBatch.h"

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Nucleo/CatalogoComandos.h"
#include "Nucleo/NucleoCLI.h"
#include "Nucleo/Registro.h"
#include "Nucleo/Solicitud.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>

namespace funshi {

namespace {

ResultadoComando falloUso(const std::string& codigo, const std::string& mensaje) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
}

// Evita que un batch dentro de otro batch se anide sin límite.
thread_local int nivelBatch = 0;

// Comandos que, con session:true, trabajan sobre la escena compartida: editan
// o consultan solo la escena cargada y la guardan siempre que la cambian. Los
// demás se ejecutan como fuera de la sesión, después de guardar lo pendiente.
// Quedan afuera, entre otros: scene.simulate y los render (cambian la escena
// en memoria sin guardarla), los borrados (escriben la papelera), undo/redo,
// scripts y prefab.create.
bool esComandoDeSesion(const std::string& nombre) {
    ComandoCLI cmd;
    try {
        cmd = comandoDesdeTexto(nombre);
    } catch (...) {
        return false;
    }
    switch (cmd) {
        case ComandoCLI::EscenaListar:
        case ComandoCLI::EscenaObjetos:
        case ComandoCLI::EscenaObjetoObtener:
        case ComandoCLI::EscenaObjetoPosicionGlobal:
        case ComandoCLI::EscenaObjetoSetTransform:
        case ComandoCLI::EscenaObjetoSetComponente:
        case ComandoCLI::EscenaJerarquia:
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
        case ComandoCLI::EscenaObjetoSetField:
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
        case ComandoCLI::EscenaUiAuditar:
        case ComandoCLI::EscenaFisicaAuditar:
        case ComandoCLI::EscenaSolapamientoAuditar:
        case ComandoCLI::EscenaNivelAuditar:
        case ComandoCLI::EscenaColliderAutofit:
        case ComandoCLI::EscenaBounds:
        case ComandoCLI::EscenaBounds3D:
        case ComandoCLI::EscenaViewport:
        case ComandoCLI::EscenaCanvasArbol:
        case ComandoCLI::EscenaCanvasElementoAgregar:
        case ComandoCLI::EscenaCanvasElementoConfigurar:
        case ComandoCLI::EscenaCamaraActivar:
        case ComandoCLI::PrefabInstanciar:
            return true;
        default:
            return false;
    }
}

// Historial de deshacer de cada proyecto tocado desde el último guardado de la
// sesión: si la sesión descarta cambios, el historial vuelve a ese punto para
// no dejar operaciones que la escena en disco no tiene.
class CopiaHistoriales {
public:
    void anotar(const std::string& proyecto) {
        if (proyecto.empty() || copias_.count(proyecto)) return;
        const std::string ruta = rutaHistorialUndo(proyecto);
        std::ifstream f(ruta, std::ios::binary);
        if (!f.is_open()) {
            copias_[proyecto] = std::nullopt;
            return;
        }
        std::ostringstream ss;
        ss << f.rdbuf();
        copias_[proyecto] = ss.str();
    }
    void olvidar() { copias_.clear(); }
    void restaurar() {
        for (const auto& [proyecto, contenido] : copias_) {
            const std::string ruta = rutaHistorialUndo(proyecto);
            std::error_code ec;
            if (!contenido) {
                std::filesystem::remove(ruta, ec);
                continue;
            }
            std::ofstream f(ruta, std::ios::binary | std::ios::trunc);
            f << *contenido;
        }
        copias_.clear();
    }

private:
    std::map<std::string, std::optional<std::string>> copias_;
};

}  // namespace

ResultadoComando ejecutarBatch(const nlohmann::json& argumentos) {
    if (!argumentos.contains("requests") || !argumentos["requests"].is_array()) {
        return falloUso("invalid_request", "args.requests (array) es requerido");
    }
    const nlohmann::json& solicitudes = argumentos["requests"];
    if (solicitudes.empty()) {
        return falloUso("invalid_request", "args.requests no puede estar vacío");
    }
    if (argumentos.contains("stopOnError") && !argumentos["stopOnError"].is_boolean()) {
        return falloUso("invalid_request", "stopOnError debe ser booleano");
    }
    if (argumentos.contains("session") && !argumentos["session"].is_boolean()) {
        return falloUso("invalid_request", "session debe ser booleano");
    }
    const bool detenerAlFallar = argumentos.value("stopOnError", false);
    const std::string proyectoCompartido =
        argumentos.contains("project") && argumentos["project"].is_string()
            ? argumentos["project"].get<std::string>()
            : std::string();
    const std::string escenaCompartida =
        argumentos.contains("scene") && argumentos["scene"].is_string()
            ? argumentos["scene"].get<std::string>()
            : AmbitoEscenaCLI::actual();

    if (nivelBatch >= 8) {
        return falloUso("invalid_request",
                        "batch está anidado más de 8 veces: simplifica la solicitud");
    }

    nlohmann::json resultados = nlohmann::json::array();
    std::size_t exitos = 0;
    std::size_t fallos = 0;
    bool detenido = false;

    AmbitoBatchEscena ambitoBatch;
    // session:true: la escena se carga una vez y se guarda una vez (ver
    // SesionEscenas). Un batch dentro de una sesión usa la de afuera.
    std::optional<SesionEscenas> sesion;
    if (argumentos.value("session", false)) sesion.emplace();
    const bool enSesion = SesionEscenas::activa();
    CopiaHistoriales historiales;
    std::size_t escenasGuardadas = 0;
    std::size_t escenasDescartadas = 0;
    std::string errorGuardado;
    bool descartado = false;
    ++nivelBatch;
    for (std::size_t i = 0; i < solicitudes.size(); ++i) {
        const nlohmann::json& item = solicitudes[i];
        Solicitud solicitud;
        if (!item.is_object() || !item.contains("command") || !item["command"].is_string()) {
            ++fallos;
            resultados.push_back({
                {"index", i},
                {"ok", false},
                {"command", nullptr},
                {"error", {{"code", "invalid_request"},
                           {"message", "Cada pedido debe ser un objeto con command de tipo string"}}},
            });
            if (detenerAlFallar) {
                detenido = true;
                break;
            }
            continue;
        }
        solicitud.comando = item["command"].get<std::string>();
        solicitud.argumentos = item.value("args", nlohmann::json::object());
        if (!solicitud.argumentos.is_object()) {
            ++fallos;
            resultados.push_back({
                {"index", i},
                {"ok", false},
                {"command", solicitud.comando},
                {"error", {{"code", "invalid_request"},
                           {"message", "args debe ser un objeto JSON"}}},
            });
            if (detenerAlFallar) {
                detenido = true;
                break;
            }
            continue;
        }
        if (!proyectoCompartido.empty() && !solicitud.argumentos.contains("project")) {
            solicitud.argumentos["project"] = proyectoCompartido;
        }
        if (solicitud.argumentos.contains("project") &&
            solicitud.argumentos["project"].is_string()) {
            solicitud.rutaProyecto = solicitud.argumentos["project"].get<std::string>();
        } else {
            solicitud.rutaProyecto = proyectoCompartido;
        }
        if (!escenaCompartida.empty() && !solicitud.argumentos.contains("scene")) {
            solicitud.argumentos["scene"] = escenaCompartida;
        }
        if (solicitud.argumentos.contains("scene") &&
            solicitud.argumentos["scene"].is_string()) {
            solicitud.escena = solicitud.argumentos["scene"].get<std::string>();
        } else {
            solicitud.escena = escenaCompartida;
        }
        if (item.contains("id")) solicitud.id = item["id"];

        const bool esBatch = solicitud.comando == "batch";
        const bool deSesion = enSesion && (esBatch || esComandoDeSesion(solicitud.comando));
        if (enSesion && !deSesion) {
            // El comando lee o escribe la escena por su cuenta: primero se
            // guarda lo pendiente y se vacía la caché.
            const SesionEscenas::Guardado g = SesionEscenas::guardarYVaciar();
            escenasGuardadas += g.guardadas;
            if (!g.error.empty()) {
                errorGuardado = g.error;
                ++fallos;
                resultados.push_back({
                    {"index", i},
                    {"ok", false},
                    {"command", solicitud.comando},
                    {"error", {{"code", "save_failed"}, {"message", g.error}}},
                });
                escenasDescartadas += SesionEscenas::descartar();
                historiales.restaurar();
                descartado = true;
                detenido = true;
                break;
            }
            historiales.olvidar();
        }
        if (deSesion && !esBatch) historiales.anotar(solicitud.rutaProyecto);

        ResultadoComando resultado = [&] {
            SesionEscenas::Suspension suspension(enSesion && !deSesion);
            return ejecutarSolicitud(solicitud);
        }();
        if (resultado.respuesta.id == std::nullopt && solicitud.id.has_value()) {
            resultado.respuesta.id = solicitud.id;
        }
        nlohmann::json salida = resultado.respuesta.aJson();
        salida["index"] = i;
        salida["command"] = solicitud.comando;
        salida["exitCode"] = resultado.codigoSalida;
        resultados.push_back(std::move(salida));
        bool fallo = !resultado.respuesta.correcta;
        if (esBatch && !fallo && resultado.respuesta.resultado.value("failed", 0) > 0) fallo = true;
        if (!fallo) {
            ++exitos;
        } else {
            ++fallos;
            if (enSesion) {
                // El comando pudo dejar la escena a medio cambiar: se descarta
                // todo lo no guardado de la sesión y el lote se detiene.
                escenasDescartadas += SesionEscenas::descartar();
                historiales.restaurar();
                descartado = true;
                detenido = true;
                break;
            }
            if (detenerAlFallar) {
                detenido = true;
                break;
            }
        }
    }
    --nivelBatch;

    // Un pedido mal formado no toca la escena: lo hecho antes se guarda igual.
    if (sesion && sesion->duenia() && !descartado) {
        const SesionEscenas::Guardado g = SesionEscenas::guardarYVaciar();
        escenasGuardadas += g.guardadas;
        if (!g.error.empty()) {
            errorGuardado = g.error;
            ++fallos;
        }
    }

    ResultadoComando resultado = ResultadoComando::exito({
        {"count", resultados.size()},
        {"succeeded", exitos},
        {"failed", fallos},
        {"stopped", detenido},
        {"results", std::move(resultados)},
    });
    if (proyectoCompartido.empty() == false) {
        resultado.respuesta.resultado["project"] = proyectoCompartido;
    }
    if (enSesion) {
        nlohmann::json infoSesion = {{"savedScenes", escenasGuardadas},
                                     {"discardedScenes", escenasDescartadas}};
        if (!errorGuardado.empty()) infoSesion["saveError"] = errorGuardado;
        resultado.respuesta.resultado["session"] = std::move(infoSesion);
    }
    // El lote se ejecutó completo; el código de salida sí refleja si algo falló.
    if (fallos > 0) resultado.codigoSalida = codigosSalida::kFalloGeneral;
    return resultado;
}

}  // namespace funshi
