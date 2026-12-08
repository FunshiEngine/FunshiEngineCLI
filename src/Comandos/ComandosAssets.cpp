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
#include "Comandos/ComandosAssets.h"

#include <Assets/AssetPath.h>
#include <Configuracion/ProjectManager.h>
#include <Configuracion/ProjectPaths.h>
#include <funshi_assets/ImagenesAsset.h>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace funshi {

namespace fs = std::filesystem;

ResultadoComando assetImportar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"project", true, nlohmann::json::value_t::string},
        {"source", true, nlohmann::json::value_t::string},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    nombreProyecto = argumentos["project"].get<std::string>();
    const std::string fuente = argumentos["source"].get<std::string>();

    ProjectManager::Proyecto proyecto;
    if (!resolverProyectoPorNombreODirectorio(nombreProyecto, proyecto, error)) {
        registrarErrorOperacional("invalid_project", error);
        return ResultadoComando::fallo("invalid_project", error,
                                       codigosSalida::kProyectoInvalido);
    }

    std::error_code ec;
    const fs::path origen(fuente);
    if (!fs::exists(origen, ec) || ec) {
        registrarErrorOperacional("source_not_found", "El archivo origen no existe: " + fuente);
        return ResultadoComando::fallo("source_not_found", "El archivo origen no existe",
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (!fs::is_regular_file(origen, ec) || ec) {
        registrarErrorOperacional("source_not_file", "El origen no es un archivo regular");
        return ResultadoComando::fallo("source_not_file", "El origen no es un archivo regular",
                                       codigosSalida::kRecursoNoEncontrado);
    }

    // Clasificación por extensión: modelo, textura, audio o tileset JSON.
    const std::string ext = AssetPath::extension(fuente);
    std::string tipo;
    std::string subcarpeta;
    static const char* extModelo[] = {"obj", "fbx", "gltf", "glb", "dae", "blend"};
    static const char* extTextura[] = {"png", "jpg", "jpeg", "tga", "bmp", "hdr"};
    static const char* extAudio[] = {"wav", "ogg", "mp3", "flac"};
    if (std::find(std::begin(extModelo), std::end(extModelo), ext) != std::end(extModelo)) {
        tipo = "model";
        subcarpeta = "Modelos";
    } else if (std::find(std::begin(extTextura), std::end(extTextura), ext) != std::end(extTextura)) {
        tipo = "texture";
        subcarpeta = "Texturas";
    } else if (std::find(std::begin(extAudio), std::end(extAudio), ext) != std::end(extAudio)) {
        tipo = "audio";
        subcarpeta = "Sonidos";
    } else if (ext == "json") {
        // Detectar tileset estilo Tiled por contenido mínimo.
        bool esTileset = false;
        {
            std::ifstream f(origen, std::ios::binary);
            std::string contenido((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            auto j = nlohmann::json::parse(contenido, nullptr, false);
            esTileset = j.is_object() && j.contains("tilewidth") && j.contains("tileheight") && j.contains("image");
        }
        if (!esTileset) {
            const std::string mensaje = "JSON no soportado para asset.import: solo tilesets (tilewidth/tileheight/image). Usa project.src.create para otros JSON.";
            registrarErrorUso("unsupported_extension", mensaje);
            return ResultadoComando::fallo("unsupported_extension", mensaje,
                                           codigosSalida::kErrorUso);
        }
        tipo = "tileset";
        subcarpeta = "Tiles";
    } else {
        const std::string mensaje = "Extension no soportada para importar: " + ext;
        registrarErrorUso("unsupported_extension", mensaje);
        return ResultadoComando::fallo("unsupported_extension", mensaje,
                                       codigosSalida::kErrorUso);
    }

    // El audio vive en src<proyecto>/Sonidos; modelo y textura en la raíz
    // de assets src<proyecto>/<subcarpeta>. Ambas cuelgan de directorioSrc.
    const fs::path dirDestino = fs::path(ProjectPaths::directorioSrc(nombreProyecto)) / subcarpeta;
    fs::create_directories(dirDestino, ec);
    if (ec) {
        registrarErrorOperacional("create_failed", "No se pudo crear el directorio destino: " + ec.message());
        return ResultadoComando::fallo("create_failed", "No se pudo crear el directorio destino",
                                       codigosSalida::kFalloEscritura);
    }
    const fs::path destino = dirDestino / origen.filename();
    fs::copy_file(origen, destino, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        registrarErrorOperacional("copy_failed", "No se pudo copiar el asset: " + ec.message());
        return ResultadoComando::fallo("copy_failed", "No se pudo copiar el asset",
                                       codigosSalida::kFalloEscritura);
    }

    const std::string rutaRelativa =
        AssetPath::normalize(subcarpeta + "/" + origen.filename().string());
    registrarErrorOperacional("asset_imported", "Asset importado: " + rutaRelativa);
    return ResultadoComando::exito({
        {"project", nombreProyecto},
        {"path", rutaRelativa},
        {"type", tipo},
        {"exists", true}
    });
}

// ---------------------------------------------------------------------------
// asset.validar
// ---------------------------------------------------------------------------
ResultadoComando assetValidar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    const std::vector<RequisitoArg> requisitos = {
        {"path", true, nlohmann::json::value_t::string},
    };
    std::string errorValidacion;
    if (!validarArgumentos(argumentos, requisitos, errorValidacion)) {
        registrarErrorUso("invalid_request", errorValidacion);
        return ResultadoComando::fallo("invalid_request", errorValidacion,
                                      codigosSalida::kErrorUso);
    }

    std::string path = argumentos["path"].get<std::string>();
    const std::string ext = AssetPath::extension(path);

    static const char* extModelo[] = {"obj", "fbx", "gltf", "glb", "dae", "blend"};
    static const char* extTextura[] = {"png", "jpg", "jpeg", "tga", "bmp", "hdr"};
    static const char* extAudio[] = {"wav", "ogg", "mp3", "flac"};

    std::string tipo;
    bool soportado = false;
    if (std::find(std::begin(extModelo), std::end(extModelo), ext) != std::end(extModelo)) {
        tipo = "model";
        soportado = true;
    } else if (std::find(std::begin(extTextura), std::end(extTextura), ext) != std::end(extTextura)) {
        tipo = "texture";
        soportado = true;
    } else if (std::find(std::begin(extAudio), std::end(extAudio), ext) != std::end(extAudio)) {
        tipo = "audio";
        soportado = true;
    } else if (ext == "json") {
        tipo = "tileset";
        soportado = true; // validación de contenido ocurre en importación
    }

    return ResultadoComando::exito({
        {"path", path},
        {"extension", ext},
        {"supported", soportado},
        {"type", tipo}
    });
}

// ---------------------------------------------------------------------------
// asset.extensions
// ---------------------------------------------------------------------------
ResultadoComando assetListarExtensiones(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    nlohmann::json modelos = nlohmann::json::array();
    for (const char* ext : {"obj", "fbx", "gltf", "glb", "dae", "blend"})
        modelos.push_back(ext);

    nlohmann::json texturas = nlohmann::json::array();
    for (const char* ext : {"png", "jpg", "jpeg", "tga", "bmp", "hdr"})
        texturas.push_back(ext);

    nlohmann::json audios = nlohmann::json::array();
    for (const char* ext : {"wav", "ogg", "mp3", "flac"})
        audios.push_back(ext);

    nlohmann::json tilesets = nlohmann::json::array();
    tilesets.push_back("json (tileset Tiled: tilewidth/tileheight/image)");

    return ResultadoComando::exito({
        {"model", modelos},
        {"texture", texturas},
        {"audio", audios},
        {"tileset", tilesets}
    });
}

// ---------------------------------------------------------------------------
// asset.sprite.slice (delega en FunshiEngineAssets::cortarSpritesheet)
// ---------------------------------------------------------------------------
ResultadoComando assetSpriteSlice(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resProy)) return resProy;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"path", true, nlohmann::json::value_t::string},
                            {"cols", false, nlohmann::json::value_t::number_integer},
                            {"rows", false, nlohmann::json::value_t::number_integer},
                            {"cellWidth", false, nlohmann::json::value_t::number_integer},
                            {"cellHeight", false, nlohmann::json::value_t::number_integer},
                            {"margin", false, nlohmann::json::value_t::number_integer},
                            {"spacing", false, nlohmann::json::value_t::number_integer},
                            {"skipEmpty", false, nlohmann::json::value_t::boolean},
                            {"writeFiles", false, nlohmann::json::value_t::boolean},
                            {"outputDir", false, nlohmann::json::value_t::string},
                            {"prefix", false, nlohmann::json::value_t::string}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const fs::path raizSrc(ProjectPaths::directorioSrc(nombreProyecto));
    const std::string relPath = AssetPath::normalize(argumentos["path"].get<std::string>());
    const fs::path origen = raizSrc / relPath;
    std::error_code ec;
    if (!fs::exists(origen, ec) || ec) {
        return ResultadoComando::fallo("not_found", "No existe el spritesheet: " + relPath,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    assets::OpcionesCorteSpritesheet opts;
    opts.cols = argumentos.value("cols", 0);
    opts.rows = argumentos.value("rows", 0);
    opts.cellWidth = argumentos.value("cellWidth", 0);
    opts.cellHeight = argumentos.value("cellHeight", 0);
    opts.margin = argumentos.value("margin", 0);
    opts.spacing = argumentos.value("spacing", 0);
    opts.omitirVacios = argumentos.value("skipEmpty", false);
    opts.escribirPngs = argumentos.value("writeFiles", false);
    opts.prefijo = argumentos.value("prefix", std::string("frame"));

    fs::path dirSalida;
    if (argumentos.contains("outputDir") && !argumentos["outputDir"].get<std::string>().empty()) {
        const std::string relOut = AssetPath::normalize(argumentos["outputDir"].get<std::string>());
        dirSalida = raizSrc / relOut;
    } else if (opts.escribirPngs) {
        dirSalida = origen.parent_path() / (origen.stem().string() + "_frames");
    }

    nlohmann::json res = assets::cortarSpritesheet(origen, opts, dirSalida, error);
    if (res.is_null()) {
        registrarErrorUso("slice_failed", error);
        return ResultadoComando::fallo("slice_failed", error, codigosSalida::kErrorUso);
    }
    // Relativizar rutas de salida a src/ cuando se escribieron PNGs.
    if (opts.escribirPngs && res.contains("frames") && res["frames"].is_array()) {
        for (auto& fr : res["frames"]) {
            if (fr.contains("file") && fr["file"].is_string()) {
                const fs::path absF(fr["file"].get<std::string>());
                std::error_code ecRel;
                const fs::path relF = fs::relative(absF, raizSrc, ecRel);
                if (!ecRel) fr["file"] = AssetPath::normalize(relF.string());
            }
        }
    }
    res["project"] = nombreProyecto;
    res["path"] = relPath;
    return ResultadoComando::exito(std::move(res));
}

// ---------------------------------------------------------------------------
// asset.tileset.validate (delega en FunshiEngineAssets::validarTilesetJson)
// ---------------------------------------------------------------------------
ResultadoComando assetTilesetValidar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resProy)) return resProy;

    std::string error;
    if (!validarArgumentos(argumentos, {{"path", true, nlohmann::json::value_t::string}}, error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const fs::path raizSrc(ProjectPaths::directorioSrc(nombreProyecto));
    const std::string relPath = AssetPath::normalize(argumentos["path"].get<std::string>());
    const fs::path archivo = raizSrc / relPath;
    std::error_code ec;
    if (!fs::exists(archivo, ec) || ec) {
        return ResultadoComando::fallo("not_found", "No existe el tileset JSON: " + relPath,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    nlohmann::json res = assets::validarTilesetJson(archivo, error);
    if (res.is_null()) {
        registrarErrorOperacional("invalid_tileset", error);
        return ResultadoComando::fallo("invalid_tileset", error, codigosSalida::kErrorUso);
    }
    res["project"] = nombreProyecto;
    res["path"] = relPath;
    return ResultadoComando::exito(std::move(res));
}

}  // namespace funshi
