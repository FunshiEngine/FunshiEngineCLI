/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Pruebas de los comandos editor.*: sin editor -> editor_not_running; contra un
// editor falso (servidor UDP en 127.0.0.1 publicado en el registro) se
// comprueban el token, el armado de cada pedido, el resultado, los errores
// que devuelve el editor y el timeout.
#include "PruebasCli.h"

#include <Red/SocketUdp.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace pruebas_cli {

namespace {

long pidActual() {
#ifdef _WIN32
    return static_cast<long>(_getpid());
#else
    return static_cast<long>(getpid());
#endif
}

// Editor falso: contesta ok con el comando y los args recibidos, salvo
// "pause" (error not_simulating) y "reset" (no contesta, para el timeout).
// Ignora los pedidos sin el token correcto, como el editor real.
struct EditorFalso {
    FunshiRed::SocketUdp socket;
    std::atomic<bool> fin{false};
    std::mutex mutex;
    std::vector<nlohmann::json> recibidos;
    std::thread hilo;

    bool abrir() {
        FunshiRed::DireccionUdp loopback;
        return FunshiRed::DireccionUdp::desdeTexto("127.0.0.1", 1, loopback) &&
               socket.abrirServidor(0, loopback.ipRed);
    }

    void correr(const std::string& token) {
        hilo = std::thread([this, token]() {
            std::vector<char> buffer(64 * 1024);
            while (!fin.load()) {
                FunshiRed::DireccionUdp origen;
                const int n = socket.recibir(origen, buffer.data(), static_cast<int>(buffer.size()));
                if (n <= 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
                const nlohmann::json pedido = nlohmann::json::parse(
                    std::string(buffer.data(), static_cast<std::size_t>(n)), nullptr, false);
                if (pedido.is_discarded()) continue;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    recibidos.push_back(pedido);
                }
                if (pedido.value("token", std::string()) != token) continue;
                const std::string cmd = pedido.value("cmd", std::string());
                if (cmd == "reset") continue;
                nlohmann::json respuesta = {{"version", 1}, {"id", pedido.value("id", std::string())}};
                if (cmd == "pause") {
                    respuesta["ok"] = false;
                    respuesta["error"] = {{"code", "not_simulating"}, {"message", "la simulacion no esta corriendo"}};
                } else {
                    respuesta["ok"] = true;
                    respuesta["result"] = {{"state", "playing"}, {"echo", cmd}, {"args", pedido["args"]}};
                }
                const std::string texto = respuesta.dump();
                socket.enviar(origen, texto.data(), static_cast<int>(texto.size()));
            }
        });
    }

    nlohmann::json ultimo() {
        std::lock_guard<std::mutex> lock(mutex);
        return recibidos.empty() ? nlohmann::json() : recibidos.back();
    }

    void detener() {
        fin.store(true);
        if (hilo.joinable()) hilo.join();
        socket.cerrar();
    }
};

}  // namespace

void probarControlEditor(const EntornoAislado& env) {
    int rc = 0;
    const fs::path home = env.tmp / "home-control-editor";
    fs::create_directories(home / "registry");
    fijarVariable("FUNSHI_HOME", home.string());
    const fs::path registro = home / "registry" / "engine-control.json";

    auto jSin = env.ejecutar("editor_sin_registro", solicitudJson("editor.status", nlohmann::json::object()), rc);
    CHECK(rc != 0 && codigoError(jSin) == "editor_not_running",
          "editor.status sin editor abierto -> editor_not_running");

    EditorFalso editor;
    CHECK(editor.abrir(), "editor falso abre un puerto local");
    const std::string token = "token-de-prueba";
    {
        std::ofstream salida(registro);
        salida << nlohmann::json({{"tool", "engine-control"},
                                  {"protocol", 1},
                                  {"host", "127.0.0.1"},
                                  {"port", editor.socket.puertoLocal()},
                                  {"token", token},
                                  {"pid", pidActual()}})
                      .dump();
    }
    editor.correr(token);

    auto jEstado = env.ejecutar("editor_status", solicitudJson("editor.status", nlohmann::json::object()), rc);
    CHECK(rc == 0 && esRespuestaOk(jEstado) && jEstado["result"]["state"] == "playing" &&
              jEstado["result"]["command"] == "editor.status",
          "editor.status contesta con el estado del editor");
    const nlohmann::json pedidoEstado = editor.ultimo();
    CHECK(pedidoEstado.value("token", std::string()) == token && pedidoEstado["cmd"] == "status" &&
              pedidoEstado["version"] == 1,
          "el pedido lleva el token del registro, la version y el comando");

    auto jTeclas = env.ejecutar("editor_keys",
                                solicitudJson("editor.keys", {{"hold", "W, A"}, {"tap", {"SPACE"}}}), rc);
    const nlohmann::json pedidoTeclas = editor.ultimo();
    CHECK(rc == 0 && esRespuestaOk(jTeclas) && pedidoTeclas["cmd"] == "keys" &&
              pedidoTeclas["args"]["hold"] == nlohmann::json({"W", "A"}) &&
              pedidoTeclas["args"]["tap"] == nlohmann::json({"SPACE"}),
          "editor.keys acepta \"W, A\" y listas");

    auto jPaso = env.ejecutar("editor_step", solicitudJson("editor.step", {{"frames", "3"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jPaso) && editor.ultimo()["args"]["frames"] == 3,
          "editor.step manda frames como entero");

    auto jCaptura = env.ejecutar("editor_screenshot",
                                 solicitudJson("editor.screenshot", {{"output", "capturas/ventana"}}), rc);
    const std::string ruta = editor.ultimo()["args"].value("path", std::string());
    CHECK(rc == 0 && esRespuestaOk(jCaptura) && fs::path(ruta).is_absolute() &&
              fs::path(ruta).filename() == "ventana.png" && fs::path(ruta).parent_path().filename() == "capturas",
          "editor.screenshot manda una ruta absoluta terminada en .png");

    auto jMouse = env.ejecutar("editor_mouse", solicitudJson("editor.mouse", {{"dx", 15}, {"button", "right"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jMouse) && editor.ultimo()["args"]["dx"] == 15.0 &&
              editor.ultimo()["args"]["button"] == "right",
          "editor.mouse manda el delta y el boton");

    auto jMouseAbs = env.ejecutar("editor_mouse_abs",
                                  solicitudJson("editor.mouse", {{"x", 400}, {"y", 250}, {"button", "left"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jMouseAbs) && editor.ultimo()["args"]["x"] == 400.0 &&
              editor.ultimo()["args"]["y"] == 250.0,
          "editor.mouse manda x/y absolutos");

    auto jMouseWidget = env.ejecutar("editor_mouse_widget",
                                     solicitudJson("editor.mouse", {{"widget", "BtnJugar"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jMouseWidget) &&
              editor.ultimo()["args"]["widget"] == "BtnJugar",
          "editor.mouse manda widget por nombre");

    auto jMouseSoloX = env.ejecutar("editor_mouse_solo_x",
                                    solicitudJson("editor.mouse", {{"x", 100}}), rc);
    CHECK(rc != 0 && codigoError(jMouseSoloX) == "invalid_request",
          "editor.mouse con x sin y -> invalid_request");

    auto jTapDoble = env.ejecutar("editor_keys_tap_doble",
                                  solicitudJson("editor.keys", {{"tap", {"E", "E"}}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jTapDoble) &&
              editor.ultimo()["args"]["tap"] == nlohmann::json({"E", "E"}),
          "editor.keys preserva taps repetidos en la lista");

    auto jConsola = env.ejecutar("editor_console",
                                 solicitudJson("editor.console", {{"since", "session"}, {"limit", "5"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(jConsola) && editor.ultimo()["args"]["since"] == "session" &&
              editor.ultimo()["args"]["limit"] == 5,
          "editor.console manda since y limit");

    auto jStats = env.ejecutar("editor_stats", solicitudJson("editor.stats", nlohmann::json::object()), rc);
    CHECK(rc == 0 && esRespuestaOk(jStats) && editor.ultimo()["cmd"] == "stats" &&
              jStats["result"]["command"] == "editor.stats",
          "editor.stats pide stats al editor");

    auto jPausa = env.ejecutar("editor_pause", solicitudJson("editor.pause", nlohmann::json::object()), rc);
    CHECK(rc != 0 && codigoError(jPausa) == "not_simulating",
          "un error del editor llega con su codigo");

    auto jTimeout = env.ejecutar("editor_reset", solicitudJson("editor.reset", {{"timeoutMs", 300}}), rc);
    CHECK(rc != 0 && codigoError(jTimeout) == "editor_timeout", "sin respuesta -> editor_timeout");

    auto jSinTeclas = env.ejecutar("editor_keys_vacio", solicitudJson("editor.keys", nlohmann::json::object()), rc);
    CHECK(rc != 0 && codigoError(jSinTeclas) == "invalid_request", "editor.keys sin teclas -> invalid_request");
    auto jPasoMalo = env.ejecutar("editor_step_cero", solicitudJson("editor.step", {{"frames", 0}}), rc);
    CHECK(rc != 0 && codigoError(jPasoMalo) == "invalid_request", "editor.step frames=0 -> invalid_request");
    auto jSinSalida = env.ejecutar("editor_screenshot_sin", solicitudJson("editor.screenshot", nlohmann::json::object()), rc);
    CHECK(rc != 0 && codigoError(jSinSalida) == "invalid_request", "editor.screenshot sin output -> invalid_request");

    // Token viejo: el editor no contesta y la CLI corta por timeout.
    {
        std::ofstream salida(registro);
        salida << nlohmann::json({{"protocol", 1},
                                  {"port", editor.socket.puertoLocal()},
                                  {"token", "otro"},
                                  {"pid", pidActual()}})
                      .dump();
    }
    auto jToken = env.ejecutar("editor_token_malo", solicitudJson("editor.status", {{"timeoutMs", 300}}), rc);
    CHECK(rc != 0 && codigoError(jToken) == "editor_timeout", "con un token que no es el del editor no hay respuesta");

    {
        std::ofstream salida(registro);
        salida << nlohmann::json({{"protocol", 2}, {"port", editor.socket.puertoLocal()}, {"token", token}}).dump();
    }
    auto jVersion = env.ejecutar("editor_version", solicitudJson("editor.status", nlohmann::json::object()), rc);
    CHECK(rc != 0 && codigoError(jVersion) == "editor_protocol_mismatch",
          "una version de protocolo desconocida se informa");

    editor.detener();
    std::error_code ec;
    fs::remove_all(home, ec);
    fijarVariable("FUNSHI_HOME", "");
}

}  // namespace pruebas_cli
