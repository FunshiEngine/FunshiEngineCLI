/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosPixelArt.h"

#include <Assets/AssetPath.h>
#include <Configuracion/ProjectPaths.h>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <funshi_assets/IaAssetsBridge.h>
#include <funshi_assets/PixelArtAsset.h>
#include <funshi_assets/TerrenoAsset.h>

#include <filesystem>
#include <string>
#include <vector>

namespace funshi {

namespace fs = std::filesystem;

namespace {

ResultadoComando falloUsoPx(const std::string& codigo, const std::string& mensaje) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
}

bool resolverRutaEnSrc(const std::string& proyecto, const std::string& entrada, std::string& relOut,
                       fs::path& absOut, ResultadoComando& errorOut) {
    relOut = AssetPath::normalize(entrada);
    for (const std::string& prefijo : {std::string("src/"), "src" + proyecto + "/"}) {
        if (relOut.rfind(prefijo, 0) == 0) relOut = relOut.substr(prefijo.size());
    }
    const fs::path src = ProjectPaths::directorioSrc(proyecto);
    absOut = src / relOut;
    std::error_code ec;
    fs::create_directories(src, ec);
    return rutaSegura(src, absOut.parent_path().empty() ? src : absOut.parent_path(),
                      "La ruta intenta escapar del directorio src del proyecto", errorOut);
}

bool validarSobreescrituraPx(const fs::path& abs, const nlohmann::json& args, ResultadoComando& errorOut) {
    std::error_code ec;
    if (fs::exists(abs, ec) && !args.value("overwrite", false)) {
        errorOut = falloUsoPx("already_exists",
                              "Ya existe " + abs.filename().string() + " (usa overwrite=true para reemplazarlo)");
        return false;
    }
    return true;
}

}  // namespace

ResultadoComando assetPixelRender(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string pathArg = args.value("path", args.value("output", std::string()));
    if (pathArg.empty()) {
        return falloUsoPx("invalid_request", "Se requiere el campo 'path' (o 'output') relativo a src/");
    }

    std::string rel;
    fs::path abs;
    if (!resolverRutaEnSrc(proyecto, pathArg, rel, abs, err)) return err;
    if (!validarSobreescrituraPx(abs, args, err)) return err;

    nlohmann::json spec = args;
    // Resolver rutas opcionales relativas a src/ de forma segura.
    if (args.contains("baseImage") && args["baseImage"].is_string() &&
        !args["baseImage"].get<std::string>().empty()) {
        std::string relBase;
        fs::path absBase;
        if (!resolverRutaEnSrc(proyecto, args["baseImage"].get<std::string>(), relBase, absBase, err)) return err;
        spec["baseImage"] = absBase.string();
    }
    std::string relPreview;
    if (args.contains("previewPath") && args["previewPath"].is_string() &&
        !args["previewPath"].get<std::string>().empty()) {
        fs::path absPrev;
        if (!resolverRutaEnSrc(proyecto, args["previewPath"].get<std::string>(), relPreview, absPrev, err)) return err;
        spec["previewOutput"] = absPrev.string();
    } else if (args.contains("previewOutput") && args["previewOutput"].is_string() &&
               !args["previewOutput"].get<std::string>().empty()) {
        fs::path absPrev;
        if (!resolverRutaEnSrc(proyecto, args["previewOutput"].get<std::string>(), relPreview, absPrev, err)) return err;
        spec["previewOutput"] = absPrev.string();
    }

    std::string errorAssets;
    const auto res = funshi::assets::renderizarCanvasPixelArt(abs, spec, errorAssets);
    if (res.is_null()) {
        return ResultadoComando::fallo("create_failed", errorAssets, codigosSalida::kFalloEscritura);
    }

    nlohmann::json out = res;
    out["project"] = proyecto;
    out["path"] = rel;
    if (!relPreview.empty()) out["previewPath"] = relPreview;
    registrarEvento("asset.pixel.render", "Renderizado pixel art " + rel);
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando assetPixelQuantize(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string inputArg = args.value("input", std::string());
    const std::string pathArg = args.value("path", args.value("output", std::string()));
    if (inputArg.empty() || pathArg.empty()) {
        return falloUsoPx("invalid_request", "Se requieren 'input' y 'path' (o 'output') relativos a src/");
    }

    std::string relIn, relOut;
    fs::path absIn, absOut;
    if (!resolverRutaEnSrc(proyecto, inputArg, relIn, absIn, err)) return err;
    if (!resolverRutaEnSrc(proyecto, pathArg, relOut, absOut, err)) return err;
    if (!fs::exists(absIn)) {
        return ResultadoComando::fallo("asset_not_found", "No existe la imagen origen: " + relIn,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (!validarSobreescrituraPx(absOut, args, err)) return err;

    funshi::assets::OpcionesCuantizacionPixelArt opts;
    opts.scaleFactor = args.value("scaleFactor", 0);
    opts.targetWidth = args.value("targetWidth", args.value("width", 0));
    opts.targetHeight = args.value("targetHeight", args.value("height", 0));
    opts.maxColors = args.value("maxColors", 16);
    opts.toleranciaFondo = args.value("bgTolerance", 24);
    opts.incluirPixelData = args.value("includePixelData", false);
    opts.incluirGrillaAscii = args.value("includeGrid", false);

    const std::string method = args.value("method", std::string("cell_mode"));
    if (method == "nearest") {
        opts.modo = funshi::assets::ModoCuantizacion::Nearest;
    } else if (method == "box" || method == "box_then_quantize") {
        opts.modo = funshi::assets::ModoCuantizacion::BoxThenQuantize;
    } else {
        opts.modo = funshi::assets::ModoCuantizacion::CellMode;
    }

    const std::string dist = args.value("distance", std::string("redmean"));
    opts.metrica = (dist == "rgb") ? funshi::assets::MetricaColor::Rgb : funshi::assets::MetricaColor::Redmean;

    const std::string dither = args.value("dither", std::string("none"));
    opts.dither = (dither == "bayer4") ? funshi::assets::ModoDither::Bayer4 : funshi::assets::ModoDither::Ninguno;

    const std::string rmBg = args.value("removeBackground", std::string("none"));
    if (rmBg == "border_flood") {
        opts.limpiezaFondo = funshi::assets::LimpiezaFondo::BorderFlood;
    } else if (rmBg == "chroma_key") {
        opts.limpiezaFondo = funshi::assets::LimpiezaFondo::ChromaKey;
        if (args.contains("chromaKey") && args["chromaKey"].is_string()) {
            funshi::assets::parsearColorHex(args["chromaKey"].get<std::string>(), opts.chromaKey);
        }
    }

    if (args.contains("palette") && args["palette"].is_array()) {
        for (const auto& c : args["palette"]) {
            funshi::assets::ColorRgb8 rgb;
            if (c.is_string() && funshi::assets::parsearColorHex(c.get<std::string>(), rgb)) {
                opts.paleta.push_back(rgb);
            }
        }
    } else if (args.contains("palettePreset") && args["palettePreset"].is_string()) {
        std::vector<std::string> hexes;
        if (!funshi::assets::paletaPreset(args["palettePreset"].get<std::string>(), hexes)) {
            return falloUsoPx("invalid_request", "Preset de paleta desconocido");
        }
        for (const auto& hx : hexes) {
            funshi::assets::ColorRgb8 rgb;
            if (funshi::assets::parsearColorHex(hx, rgb)) opts.paleta.push_back(rgb);
        }
    }

    std::string errorAssets;
    const auto res = funshi::assets::cuantizarPixelArt(absIn, absOut, opts, errorAssets);
    if (res.is_null()) {
        return ResultadoComando::fallo("create_failed", errorAssets, codigosSalida::kFalloEscritura);
    }

    nlohmann::json out = res;
    out["project"] = proyecto;
    out["input"] = relIn;
    out["path"] = relOut;
    registrarEvento("asset.pixel.quantize", "Cuantizado pixel art " + relOut);
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando assetPixelPalette(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    if (args.value("listPresets", false)) {
        return ResultadoComando::exito({{"presets", funshi::assets::nombresPresetsPaleta()}});
    }
    if (args.contains("preset") && args["preset"].is_string() && !args["preset"].get<std::string>().empty()) {
        const std::string nombre = args["preset"].get<std::string>();
        std::vector<std::string> hexes;
        if (!funshi::assets::paletaPreset(nombre, hexes)) {
            return falloUsoPx("invalid_request", "Preset de paleta desconocido: " + nombre);
        }
        return ResultadoComando::exito({{"preset", nombre}, {"count", hexes.size()}, {"colors", hexes}});
    }

    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string inputArg = args.value("path", args.value("input", std::string()));
    if (inputArg.empty()) {
        return falloUsoPx("invalid_request", "Se requiere 'path' (o 'input'), 'preset' o 'listPresets=true'");
    }
    std::string relIn;
    fs::path absIn;
    if (!resolverRutaEnSrc(proyecto, inputArg, relIn, absIn, err)) return err;
    if (!fs::exists(absIn)) {
        return ResultadoComando::fallo("asset_not_found", "No existe la imagen: " + relIn,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    std::string errorAssets;
    const auto res = funshi::assets::extraerPaleta(absIn, args.value("maxColors", 16), errorAssets);
    if (res.is_null()) {
        return ResultadoComando::fallo("read_failed", errorAssets, codigosSalida::kFalloGeneral);
    }
    nlohmann::json out = res;
    out["project"] = proyecto;
    out["path"] = relIn;
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando assetPixelTileset(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string inputArg = args.value("input", args.value("baseImage", std::string()));
    if (inputArg.empty()) {
        return falloUsoPx("invalid_request", "Se requiere 'input' (tile base PNG en src/)");
    }
    std::string relIn;
    fs::path absIn;
    if (!resolverRutaEnSrc(proyecto, inputArg, relIn, absIn, err)) return err;
    if (!fs::exists(absIn)) {
        return ResultadoComando::fallo("asset_not_found", "No existe el tile base: " + relIn,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    funshi::assets::OpcionesAutotile16 opts;
    opts.prefijo = args.value("prefix", std::string("tile"));
    opts.nombreTileset = args.value("name", opts.prefijo);
    opts.esquinasRedondeadas = args.value("roundedCorners", true);

    std::string relSheet, relJson, relDir;
    const std::string sheetArg = args.value("spritesheet", args.value("path", args.value("output", std::string())));
    if (!sheetArg.empty()) {
        fs::path absSheet;
        if (!resolverRutaEnSrc(proyecto, sheetArg, relSheet, absSheet, err)) return err;
        if (!validarSobreescrituraPx(absSheet, args, err)) return err;
        opts.rutaSpritesheet = absSheet;
    }
    if (args.contains("tilesetJson") && args["tilesetJson"].is_string() &&
        !args["tilesetJson"].get<std::string>().empty()) {
        fs::path absJson;
        if (!resolverRutaEnSrc(proyecto, args["tilesetJson"].get<std::string>(), relJson, absJson, err)) return err;
        if (!validarSobreescrituraPx(absJson, args, err)) return err;
        opts.rutaTilesetJson = absJson;
    }
    if (args.contains("outputDir") && args["outputDir"].is_string() &&
        !args["outputDir"].get<std::string>().empty()) {
        fs::path absDir;
        if (!resolverRutaEnSrc(proyecto, args["outputDir"].get<std::string>(), relDir, absDir, err)) return err;
        opts.directorioIndividuales = absDir;
    }

    std::string errorAssets;
    const auto res = funshi::assets::generarAutotiles16(absIn, opts, errorAssets);
    if (res.is_null()) {
        return ResultadoComando::fallo("create_failed", errorAssets, codigosSalida::kFalloEscritura);
    }

    nlohmann::json out = res;
    out["project"] = proyecto;
    out["input"] = relIn;
    if (!relSheet.empty()) out["spritesheet"] = relSheet;
    if (!relJson.empty()) out["tilesetJson"] = relJson;
    if (!relDir.empty()) out["outputDir"] = relDir;
    registrarEvento("asset.pixel.tileset", "Generado autotile 16 desde " + relIn);
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando assetPixelGenerate(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string prompt = args.value("prompt", std::string());
    const std::string pathArg = args.value("path", args.value("output", std::string()));
    if (prompt.empty() || pathArg.empty()) {
        return falloUsoPx("invalid_request", "Se requieren 'prompt' y 'path' (o 'output') relativos a src/");
    }

    std::string rel;
    fs::path abs;
    if (!resolverRutaEnSrc(proyecto, pathArg, rel, abs, err)) return err;
    if (!validarSobreescrituraPx(abs, args, err)) return err;

    std::string errorIa;
    const auto res = funshi::assets::generarPixelArtConIa(abs, args, errorIa);
    if (res.is_null()) {
        return ResultadoComando::fallo("ai_worker_unavailable", errorIa, codigosSalida::kFalloGeneral);
    }

    nlohmann::json out = res;
    out["project"] = proyecto;
    out["path"] = rel;
    registrarEvento("asset.pixel.generate", "Generado pixel art con IA en " + rel);
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando assetTerrainGenerate(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string pathArg = args.value("path", args.value("output", std::string()));
    if (pathArg.empty()) {
        return falloUsoPx("invalid_request", "Se requiere 'path' (o 'output') .ftern relativo a src/");
    }
    std::string rel;
    fs::path abs;
    if (!resolverRutaEnSrc(proyecto, pathArg, rel, abs, err)) return err;
    if (!validarSobreescrituraPx(abs, args, err)) return err;

    funshi::assets::ParametrosGeneracionTerreno params;
    std::string errorAssets;
    if (!funshi::assets::parametrosTerrenoDesdeJson(args, params, errorAssets)) {
        return falloUsoPx("invalid_request", errorAssets);
    }
    funshi::assets::DatosTerrenoAsset terreno;
    funshi::assets::ResumenTerrenoGenerado resumen;
    if (!funshi::assets::generarTerreno(params, terreno, resumen, errorAssets) ||
        !funshi::assets::guardarTerrenoFtern(abs, terreno, errorAssets)) {
        return ResultadoComando::fallo("create_failed", errorAssets, codigosSalida::kFalloEscritura);
    }

    nlohmann::json out = {
        {"project", proyecto},
        {"path", rel},
        {"resolution", resumen.resolucion},
        {"chunksPerSide", resumen.chunksPorLado},
        {"minHeight", resumen.alturaMinMundo},
        {"maxHeight", resumen.alturaMaxMundo},
        {"meanSlopeDegrees", resumen.pendienteMediaGrados},
        {"splatChannels", terreno.canalesSplat},
        {"created", true},
    };
    if (args.contains("previewPath") && args["previewPath"].is_string() &&
        !args["previewPath"].get<std::string>().empty()) {
        std::string relPrev;
        fs::path absPrev;
        if (!resolverRutaEnSrc(proyecto, args["previewPath"].get<std::string>(), relPrev, absPrev, err)) return err;
        if (!funshi::assets::exportarPreviewTerrenoPng(absPrev, terreno, errorAssets)) {
            return ResultadoComando::fallo("create_failed", errorAssets, codigosSalida::kFalloEscritura);
        }
        out["previewPath"] = relPrev;
    }
    registrarEvento("asset.terrain.generate", "Generado terreno " + rel);
    return ResultadoComando::exito(std::move(out));
}

ResultadoComando assetTerrainInfo(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string pathArg = args.value("path", args.value("input", std::string()));
    if (pathArg.empty()) {
        return falloUsoPx("invalid_request", "Se requiere 'path' del archivo .ftern en src/");
    }
    std::string rel;
    fs::path abs;
    if (!resolverRutaEnSrc(proyecto, pathArg, rel, abs, err)) return err;
    if (!fs::exists(abs)) {
        return ResultadoComando::fallo("asset_not_found", "No existe el terreno: " + rel,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    std::string errorAssets;
    const auto desc = funshi::assets::describirTerreno(abs, errorAssets);
    if (desc.is_null()) {
        return ResultadoComando::fallo("read_failed", errorAssets, codigosSalida::kFalloGeneral);
    }
    return ResultadoComando::exito({{"project", proyecto}, {"path", rel}, {"terrain", desc}});
}

ResultadoComando assetTerrainResize(const nlohmann::json& argumentos) {
    nlohmann::json args = argumentos;
    std::string proyecto;
    ResultadoComando err = ResultadoComando::exito({});
    if (!resolverProyectoDesdeArgs(args, proyecto, err)) return err;

    const std::string inArg = args.value("input", std::string());
    const std::string outArg = args.value("path", args.value("output", std::string()));
    const int nuevaRes = args.value("resolution", 0);
    if (inArg.empty() || outArg.empty() || nuevaRes <= 0) {
        return falloUsoPx("invalid_request", "Se requieren 'input', 'path' (o 'output') y 'resolution'");
    }
    std::string relIn, relOut;
    fs::path absIn, absOut;
    if (!resolverRutaEnSrc(proyecto, inArg, relIn, absIn, err)) return err;
    if (!resolverRutaEnSrc(proyecto, outArg, relOut, absOut, err)) return err;
    if (!fs::exists(absIn)) {
        return ResultadoComando::fallo("asset_not_found", "No existe el terreno origen: " + relIn,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    if (!validarSobreescrituraPx(absOut, args, err)) return err;

    funshi::assets::DatosTerrenoAsset origen, destino;
    std::string errorAssets;
    if (!funshi::assets::cargarTerrenoFtern(absIn, origen, errorAssets)) {
        return ResultadoComando::fallo("read_failed", errorAssets, codigosSalida::kFalloGeneral);
    }
    if (!funshi::assets::redimensionarTerreno(origen, nuevaRes, destino, errorAssets) ||
        !funshi::assets::guardarTerrenoFtern(absOut, destino, errorAssets)) {
        return ResultadoComando::fallo("create_failed", errorAssets, codigosSalida::kFalloEscritura);
    }
    registrarEvento("asset.terrain.resize", "Redimensionado terreno " + relOut);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"input", relIn},
        {"path", relOut},
        {"previousResolution", origen.resolucion},
        {"resolution", destino.resolucion},
        {"chunksPerSide", destino.chunksPorLado()},
        {"created", true},
    });
}

}  // namespace funshi
