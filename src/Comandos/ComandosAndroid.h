/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#ifndef FUNSHI_COMANDOS_ANDROID_H
#define FUNSHI_COMANDOS_ANDROID_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// android.devices: lista dispositivos y emuladores Android detectados por adb.
ResultadoComando androidDispositivos(const nlohmann::json& argumentos);

// android.deploy: instala un APK en un dispositivo Android vía adb y
// opcionalmente lanza la MainActivity.
ResultadoComando androidDesplegar(const nlohmann::json& argumentos);

// android.logcat: consulta líneas recientes de logcat (con filtro por tags o
// texto) y opcionalmente limpia el buffer.
ResultadoComando androidLogcat(const nlohmann::json& argumentos);

// android.screenshot: captura la pantalla actual del dispositivo Android a PNG.
ResultadoComando androidCaptura(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ANDROID_H
