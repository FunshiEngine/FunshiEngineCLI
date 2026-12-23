/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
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
#ifndef FUNSHI_COMANDOS_CONTROL_EDITOR_H
#define FUNSHI_COMANDOS_CONTROL_EDITOR_H

// Comandos editor.*: manejan el editor abierto por su canal de control (UDP en
// 127.0.0.1 con token, publicado en <FUNSHI_HOME>/registry/engine-control.json).
//
//   editor.status                      estado: menu|editing|debugging|playing, pausa, proyecto, escena
//   editor.play | editor.debug         arranca Juego o Depuracion (como el boton / F5)
//   editor.pause | editor.resume       pausa y reanuda (F6)
//   editor.stop | editor.reset         detiene (F7) o reinicia la simulacion
//   editor.step frames=N               corre N cuadros y vuelve a pausar
//   editor.keys hold=[W] tap=[SPACE] release=[W] releaseAll=true
//   editor.mouse dx=10 dy=-5 button=left action=press|release|click
//   editor.screenshot output=captura.png   PNG de la ventana tal como se ve
//   editor.console limit=50 module=Script contains="[Prueba]" since=play|session|all
//   editor.stats                       contadores de rendimiento (ultimo cuadro y promedio)
//
// Todos aceptan timeoutMs (por defecto 5000; step y screenshot esperan mas).

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>

#include "Nucleo/Respuesta.h"

namespace funshi {

struct ConexionEditor {
    std::string host = "127.0.0.1";
    std::uint16_t puerto = 0;
    std::string token;
    long pid = 0;
    int protocolo = 1;
};

// Lee el registro del canal de control. false con el motivo en `error`.
bool leerConexionEditor(const std::string& archivo, ConexionEditor& conexion, std::string& error);

// comandoCli: el nombre completo (editor.play, editor.keys...).
ResultadoComando controlEditor(const std::string& comandoCli, const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_CONTROL_EDITOR_H
