/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Ver y crear assets sin salir de la CLI.
#ifndef FUNSHI_COMANDOS_ASSETS_VISTA_H
#define FUNSHI_COMANDOS_ASSETS_VISTA_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// asset.info: describe un archivo de src/ en texto (imagen: tamaño, colores y
// una vista en caracteres; WAV: duración, volumen y envolvente; tileset: sus
// medidas; script: lenguaje y líneas) y dice qué objetos de la escena lo usan.
ResultadoComando assetInfo(const nlohmann::json& argumentos);

// asset.create: genera un asset simple en src/: una imagen PNG (rect, circle,
// triangle, frame, pacman, ring o patrón procedural) o un sonido WAV.
// Devuelve la ruta y la misma descripción que asset.info.
ResultadoComando assetCrear(const nlohmann::json& argumentos);

// asset.material.create: genera un paquete PBR procedural (<base>_diffuse.png,
// <base>_normal.png, <base>_specular.png) en src/.
ResultadoComando assetMaterialCrear(const nlohmann::json& argumentos);

// asset.skybox.create: genera 6 caras PNG coherentes (_px/_nx/_py/_ny/_pz/_nz)
// para un cubemap Skybox (presets: desert, dusk, day, night).
ResultadoComando assetSkyboxCrear(const nlohmann::json& argumentos);

// asset.mesh.create: genera una malla 3D .obj paramétrica (box, ramp, cylinder,
// capsule, sphere, arch o composición multi-parte `parts`).
ResultadoComando assetMallaCrear(const nlohmann::json& argumentos);

// asset.music.create: sintetiza una pista musical WAV multi-instrumento
// (kick, snare, hihat, bass, guitar, synth_lead, pad, brass, piano, bell).
ResultadoComando assetMusicaCrear(const nlohmann::json& argumentos);

// assets.create: genera múltiples assets (imagen, sonido, material PBR, malla,
// skybox o música) en un solo request.
ResultadoComando assetsCrearLote(const nlohmann::json& argumentos);

// asset.audio.info: inspecciona un archivo WAV en src/ devolviendo formato,
// canales, sampleRate, bitsPerSample, duracion, pico (lineal/dBFS), RMS y clipping.
ResultadoComando assetAudioInfo(const nlohmann::json& argumentos);

// asset.audio.audit: audita en lote todos los audios en src/ (.wav/.ogg/.mp3/.flac)
// reportando duracion, sampleRate, pico dBFS, RMS, clipping, silencio y corrupcion.
ResultadoComando assetAudioAudit(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ASSETS_VISTA_H
