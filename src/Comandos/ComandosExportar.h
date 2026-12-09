/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#ifndef FUNSHI_COMANDOS_EXPORTAR_H
#define FUNSHI_COMANDOS_EXPORTAR_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// project.export: exporta el proyecto como juego ejecutable con el mismo
// GameExporter que usa el editor (genera el build, compila el runtime y el
// juego y copia assets y dependencias a <datos>/Exportaciones/<nombre>/).
// Bloquea hasta terminar: lleva minutos. Argumentos opcionales: platform
// ("linux" | "windows"), executable (nombre del binario), name (carpeta).
ResultadoComando proyectoExportar(const nlohmann::json& argumentos);

// toolchain.status: consulta el estado de toolchains de exportacion, scripting
// y Pruebas y Entorno (Android SDK/NDK/Gradle, Escritorio, Java/Kotlin/Rust,
// Android Emulator y scrcpy) junto a dispositivos adb detectados.
ResultadoComando toolchainEstado(const nlohmann::json& argumentos);

// toolchain.install: instala o actualiza un toolchain gestionado bajo
// <datos>/Toolchains/ (android | java | kotlin | rust | emulator | scrcpy).
ResultadoComando toolchainInstalar(const nlohmann::json& argumentos);

// export.inspect: audita un directorio de exportacion o un APK Android
// (manifiesto de assets, JuegoExportado.json, InputActions y assets faltantes).
ResultadoComando exportarInspeccionar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_EXPORTAR_H
