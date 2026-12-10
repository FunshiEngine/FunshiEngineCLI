/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosAssetsVista.h"

#include <Assets/AssetPath.h>
#include <Assets/Tipos/TiposArchivo.h>
#include <Configuracion/ProjectPaths.h>

#include "Comandos/ComandosBorrado.h"
#include "Comandos/ComandosComun.h"
#include "Comandos/ComandosPixelArt.h"
#include "Escena/ContextoEscena.h"
#include "Nucleo/Registro.h"
#include <funshi_assets/GeneradorMallas.h>
#include <funshi_assets/ImagenesAsset.h>
#include <funshi_assets/MusicaAsset.h>
#include <funshi_assets/SonidosAsset.h>
#include <funshi_assets/TexturasProcedurales.h>
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace funshi {

namespace fs = std::filesystem;

namespace {

constexpr int kLadoMaximo = 2048;
constexpr double kDuracionMaxima = 30.0;

ResultadoComando falloUso(const std::string& codigo, const std::string& mensaje) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
}

std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Proyecto y ruta dentro de src/ (validada: no escapa de src/).
bool rutaEnSrc(nlohmann::json& argumentos, std::string& proyecto, std::string& rel, fs::path& abs,
               ResultadoComando& resultado) {
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return false;
    std::string error;
    if (!validarArgumentos(argumentos, {{"path", true, nlohmann::json::value_t::string}}, error)) {
        resultado = falloUso("invalid_request", error);
        return false;
    }
    rel = AssetPath::normalize(argumentos["path"].get<std::string>());
    // "src/Texturas/a.png" o "src<Proyecto>/Texturas/a.png": se quita el prefijo de src.
    for (const std::string& prefijo : {std::string("src/"), "src" + proyecto + "/"}) {
        if (rel.rfind(prefijo, 0) == 0) rel = rel.substr(prefijo.size());
    }
    const fs::path src = ProjectPaths::directorioSrc(proyecto);
    abs = src / rel;
    std::error_code ec;
    fs::create_directories(src, ec);
    return rutaSegura(src, abs.parent_path().empty() ? src : abs.parent_path(),
                      "La ruta intenta escapar del directorio src del proyecto", resultado);
}

// Detalle del archivo según su tipo (sin usedBy).
nlohmann::json detalleDe(const fs::path& abs, TipoArchivo tipo) {
    nlohmann::json detalle = nlohmann::json::object();
    std::string error;
    switch (tipo) {
        case TipoArchivo::Imagen: {
            auto img = recursos::describirImagen(abs, error);
            detalle["image"] = img.is_null() ? nlohmann::json{{"error", error}} : img;
            break;
        }
        case TipoArchivo::Audio: {
            auto snd = recursos::describirSonido(abs, error);
            detalle["audio"] = snd.is_null() ? nlohmann::json{{"error", error}} : snd;
            break;
        }
        case TipoArchivo::Tileset: {
            std::ifstream f(abs, std::ios::binary);
            const auto j = nlohmann::json::parse(f, nullptr, false);
            if (j.is_object()) {
                nlohmann::json t;
                for (const char* clave : {"image", "imagewidth", "imageheight", "tilewidth", "tileheight", "columns",
                                          "tilecount"}) {
                    if (j.contains(clave)) t[clave] = j[clave];
                }
                detalle["tileset"] = t;
            }
            break;
        }
        case TipoArchivo::ScriptCpp:
        case TipoArchivo::ScriptJava: {
            std::ifstream f(abs, std::ios::binary);
            std::size_t lineas = 0;
            for (std::string l; std::getline(f, l);) ++lineas;
            detalle["script"] = {{"language", tipo == TipoArchivo::ScriptCpp ? "cpp" : "java"}, {"lines", lineas}};
            break;
        }
        case TipoArchivo::Desconocido:
        case TipoArchivo::Prefab:
        case TipoArchivo::Modelo3D:
        case TipoArchivo::PerfilParticulas:
        case TipoArchivo::InterfazHtml:
        case TipoArchivo::Proyecto:
            break;
    }
    return detalle;
}

nlohmann::json describir(const std::string& proyecto, const std::string& rel, const fs::path& abs) {
    const TipoArchivo tipo = TiposArchivo::clasificar(abs.string());
    std::error_code ec;
    nlohmann::json out = {{"project", proyecto},
                          {"path", rel},
                          {"type", TiposArchivo::nombre(tipo)},
                          {"size", static_cast<std::uint64_t>(fs::file_size(abs, ec))}};
    out.update(detalleDe(abs, tipo));
    nlohmann::json usos = nlohmann::json::array();
    {
        ContextoEscena contexto(proyecto);
        usos = objetosQueUsan(&contexto.registro(), rel, abs.string());
    }
    out["usedBy"] = usos;
    return out;
}

// Número opcional dentro de [minimo, maximo]; si no está, `porDefecto`.
bool numeroEnRango(const nlohmann::json& argumentos, const char* clave, double minimo, double maximo,
                   double porDefecto, double& valor, std::string& error) {
    valor = porDefecto;
    if (!argumentos.contains(clave)) return true;
    const auto& v = argumentos[clave];
    if (!v.is_number()) {
        error = std::string(clave) + " debe ser un número";
        return false;
    }
    valor = v.get<double>();
    if (valor < minimo || valor > maximo) {
        error = std::string(clave) + " debe estar entre " + std::to_string(static_cast<int>(minimo)) + " y " +
                std::to_string(static_cast<int>(maximo));
        return false;
    }
    return true;
}

}  // namespace

ResultadoComando assetInfo(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;
    std::error_code ec;
    if (!fs::is_regular_file(abs, ec)) {
        const std::string mensaje = "No existe el archivo " + rel + " en src/ (asset.list muestra los assets)";
        registrarErrorOperacional("file_not_found", mensaje);
        return ResultadoComando::fallo("file_not_found", mensaje, codigosSalida::kRecursoNoEncontrado);
    }
    return ResultadoComando::exito(describir(proyecto, rel, abs));
}

ResultadoComando assetCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"shape", false, nlohmann::json::value_t::string},
        {"pattern", false, nlohmann::json::value_t::string},
        {"width", false, nlohmann::json::value_t::number_unsigned},
        {"height", false, nlohmann::json::value_t::number_unsigned},
        {"borderPx", false, nlohmann::json::value_t::number_unsigned},
        {"mouthAngle", false, nlohmann::json::value_t::number_float},
        {"seed", false, nlohmann::json::value_t::number_unsigned},
        {"wave", false, nlohmann::json::value_t::string},
        {"frequency", false, nlohmann::json::value_t::number_float},
        {"frequencyEnd", false, nlohmann::json::value_t::number_float},
        {"duration", false, nlohmann::json::value_t::number_float},
        {"volume", false, nlohmann::json::value_t::number_float},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso("invalid_request", error);

    std::string ext = minusculas(abs.extension().string());
    if (ext != ".png" && ext != ".wav") {
        return falloUso("unsupported_extension",
                        "asset.create genera imágenes .png y sonidos .wav: usa una ruta como "
                        "Texturas/pelota.png o Sonidos/rebote.wav");
    }
    // Sin carpeta, va donde asset.import pone los de su tipo.
    if (rel.find('/') == std::string::npos) {
        rel = (ext == ".png" ? "Texturas/" : "Sonidos/") + rel;
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }
    std::error_code ec;
    if (fs::exists(abs, ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists", "Ya existe " + rel + ": usa otra ruta o overwrite=true para reemplazarlo");
    }

    if (ext == ".png") {
        double ancho = 0, alto = 0, bordePx = 0, anguloBoca = 55.0;
        const bool usaPatron = argumentos.contains("pattern") && !argumentos["pattern"].get<std::string>().empty();
        if (!numeroEnRango(argumentos, "width", 1, kLadoMaximo, usaPatron ? 256 : 32, ancho, error) ||
            !numeroEnRango(argumentos, "height", 1, kLadoMaximo, ancho, alto, error) ||
            !numeroEnRango(argumentos, "borderPx", 0, kLadoMaximo / 2, 0, bordePx, error) ||
            !numeroEnRango(argumentos, "mouthAngle", 0, 359, 55.0, anguloBoca, error)) {
            return falloUso("invalid_request", error);
        }
        recursos::ColorRgba color, fondo{0.0f, 0.0f, 0.0f, 0.0f};
        if (argumentos.contains("color") && !recursos::colorDesdeJson(argumentos["color"], color)) {
            return falloUso("invalid_request", "color debe ser [r,g,b] o [r,g,b,a] (0 a 1) o un nombre como \"blanco\"");
        }
        if (argumentos.contains("background") && !recursos::colorDesdeJson(argumentos["background"], fondo)) {
            return falloUso("invalid_request",
                            "background debe ser [r,g,b,a] (0 a 1), un nombre de color o \"transparente\"");
        }
        if (usaPatron) {
            recursos::PatronTextura patron = recursos::PatronTextura::Arenisca;
            if (!recursos::patronDesdeTexto(argumentos["pattern"].get<std::string>(), patron)) {
                return falloUso("invalid_request",
                                "pattern debe ser sandstone, brick, wood_crate, concrete, metal, bombsite_a, bombsite_b, grid o camo");
            }
            recursos::ColorRgba acento{color.r * 0.65f, color.g * 0.65f, color.b * 0.65f, 1.0f};
            if (argumentos.contains("accentColor") && !recursos::colorDesdeJson(argumentos["accentColor"], acento)) {
                return falloUso("invalid_request", "accentColor inválido");
            } else if (!argumentos.contains("accentColor") && argumentos.contains("background")) {
                acento = fondo;
            }
            const unsigned int seed = argumentos.value("seed", 1337u);
            if (!recursos::crearTexturaProcedural(abs, static_cast<int>(ancho), static_cast<int>(alto), patron,
                                                  color, acento, error, seed)) {
                registrarErrorOperacional("create_failed", error);
                return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
            }
        } else {
            recursos::FormaImagen forma = recursos::FormaImagen::Rectangulo;
            if (!recursos::formaDesdeTexto(argumentos.value("shape", std::string()), forma)) {
                return falloUso("invalid_request", "shape debe ser rect, circle, triangle, frame, pacman o ring");
            }
            recursos::OpcionesFormaImagen opciones;
            opciones.bordePx = static_cast<int>(bordePx);
            opciones.anguloBoca = static_cast<float>(anguloBoca);
            if (!recursos::crearImagen(abs, static_cast<int>(ancho), static_cast<int>(alto), forma, color, fondo, error,
                                       opciones)) {
                registrarErrorOperacional("create_failed", error);
                return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
            }
        }
    } else {
        recursos::ParametrosSonido p;
        if (!recursos::ondaDesdeTexto(argumentos.value("wave", std::string()), p.onda)) {
            return falloUso("invalid_request", "wave debe ser sine, square, triangle, saw o noise");
        }
        if (!numeroEnRango(argumentos, "frequency", 20, 20000, 440, p.frecuencia, error) ||
            !numeroEnRango(argumentos, "frequencyEnd", 0, 20000, 0, p.frecuenciaFinal, error) ||
            !numeroEnRango(argumentos, "duration", 0.01, kDuracionMaxima, 0.2, p.duracion, error) ||
            !numeroEnRango(argumentos, "volume", 0, 1, 0.6, p.volumen, error)) {
            return falloUso("invalid_request", error);
        }
        if (!recursos::crearSonido(abs, p, error)) {
            registrarErrorOperacional("create_failed", error);
            return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
        }
    }
    registrarEvento("Asset creado: " + rel, proyecto);
    nlohmann::json out = describir(proyecto, rel, abs);
    out["created"] = true;
    return ResultadoComando::exito(out);
}

ResultadoComando assetMaterialCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"pattern", false, nlohmann::json::value_t::string},
        {"width", false, nlohmann::json::value_t::number_unsigned},
        {"height", false, nlohmann::json::value_t::number_unsigned},
        {"normalStrength", false, nlohmann::json::value_t::number_float},
        {"seed", false, nlohmann::json::value_t::number_unsigned},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso("invalid_request", error);

    // Quitar extension .png si se pasó
    if (minusculas(abs.extension().string()) == ".png") {
        rel = rel.substr(0, rel.size() - 4);
        abs = abs.parent_path() / abs.stem();
    }
    if (rel.find('/') == std::string::npos) {
        rel = "Texturas/" + rel;
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }

    recursos::PatronTextura patron = recursos::PatronTextura::Arenisca;
    if (!recursos::patronDesdeTexto(argumentos.value("pattern", std::string("sandstone")), patron)) {
        return falloUso("invalid_request",
                        "pattern debe ser sandstone, brick, wood_crate, concrete, metal, bombsite_a, bombsite_b, grid o camo");
    }
    double ancho = 0, alto = 0, fuerzaNormal = 3.0;
    if (!numeroEnRango(argumentos, "width", 16, kLadoMaximo, 256, ancho, error) ||
        !numeroEnRango(argumentos, "height", 16, kLadoMaximo, ancho, alto, error) ||
        !numeroEnRango(argumentos, "normalStrength", 0.2, 12.0, 3.0, fuerzaNormal, error)) {
        return falloUso("invalid_request", error);
    }
    recursos::ColorRgba colorBase{0.76f, 0.67f, 0.52f, 1.0f};
    if (argumentos.contains("color") && !recursos::colorDesdeJson(argumentos["color"], colorBase)) {
        return falloUso("invalid_request", "color inválido");
    }
    recursos::ColorRgba colorAcento{colorBase.r * 0.62f, colorBase.g * 0.60f, colorBase.b * 0.56f, 1.0f};
    if (argumentos.contains("accentColor") && !recursos::colorDesdeJson(argumentos["accentColor"], colorAcento)) {
        return falloUso("invalid_request", "accentColor inválido");
    }

    const fs::path diffCheck(abs.string() + "_diffuse.png");
    std::error_code ec;
    if (fs::exists(diffCheck, ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists", "Ya existe " + rel + "_diffuse.png (usa overwrite=true)");
    }

    recursos::PaqueteMaterialPbr paquete;
    const unsigned int seed = argumentos.value("seed", 1337u);
    if (!recursos::crearPaqueteMaterialPbr(abs, static_cast<int>(ancho), static_cast<int>(alto), patron,
                                           colorBase, colorAcento, static_cast<float>(fuerzaNormal),
                                           paquete, error, seed)) {
        registrarErrorOperacional("create_failed", error);
        return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
    }

    registrarEvento("Material PBR creado: " + rel, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"prefix", rel},
        {"pattern", recursos::nombrePatron(patron)},
        {"width", static_cast<int>(ancho)},
        {"height", static_cast<int>(alto)},
        {"diffuseMap", rel + "_diffuse.png"},
        {"normalMap", rel + "_normal.png"},
        {"specularMap", rel + "_specular.png"},
        {"created", true},
    });
}

ResultadoComando assetSkyboxCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"preset", false, nlohmann::json::value_t::string},
        {"size", false, nlohmann::json::value_t::number_unsigned},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso("invalid_request", error);

    if (rel.find('/') == std::string::npos) {
        rel = "Texturas/Skybox/" + rel;
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }
    double lado = 0;
    if (!numeroEnRango(argumentos, "size", 16, 1024, 256, lado, error)) {
        return falloUso("invalid_request", error);
    }
    std::error_code ec;
    if (fs::exists(fs::path(abs.string() + "_px.png"), ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists", "Ya existe skybox " + rel + "_px.png (usa overwrite=true)");
    }

    const std::string preset = argumentos.value("preset", std::string("desert"));
    std::array<fs::path, 6> caras;
    if (!recursos::crearSkyboxCubemap(abs, static_cast<int>(lado), preset, caras, error)) {
        registrarErrorOperacional("create_failed", error);
        return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
    }

    registrarEvento("Skybox creado: " + rel, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"prefix", rel},
        {"preset", preset},
        {"size", static_cast<int>(lado)},
        {"faces", {
            {"px", rel + "_px.png"},
            {"nx", rel + "_nx.png"},
            {"py", rel + "_py.png"},
            {"ny", rel + "_ny.png"},
            {"pz", rel + "_pz.png"},
            {"nz", rel + "_nz.png"},
        }},
        {"created", true},
    });
}

ResultadoComando assetMallaCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"primitive", false, nlohmann::json::value_t::string},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso("invalid_request", error);

    if (minusculas(abs.extension().string()) != ".obj") {
        rel += ".obj";
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }
    if (rel.find('/') == std::string::npos) {
        rel = "Modelos/" + rel;
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }
    std::error_code ec;
    if (fs::exists(abs, ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists", "Ya existe " + rel + " (usa overwrite=true)");
    }

    recursos::ResumenMallaGenerada resumen;
    if (!recursos::crearMallaObj(abs, argumentos, resumen, error)) {
        registrarErrorOperacional("create_failed", error);
        return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
    }

    registrarEvento("Malla 3D creada: " + rel, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"path", rel},
        {"vertices", resumen.vertices},
        {"triangles", resumen.triangulos},
        {"parts", resumen.partes},
        {"created", true},
    });
}

ResultadoComando assetMusicaCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;
    std::string error;
    const std::vector<RequisitoArg> requisitos = {
        {"bpm", false, nlohmann::json::value_t::number_float},
        {"bars", false, nlohmann::json::value_t::number_unsigned},
        {"sampleRate", false, nlohmann::json::value_t::number_unsigned},
        {"overwrite", false, nlohmann::json::value_t::boolean},
    };
    if (!validarArgumentos(argumentos, requisitos, error)) return falloUso("invalid_request", error);

    if (minusculas(abs.extension().string()) != ".wav") {
        rel += ".wav";
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }
    if (rel.find('/') == std::string::npos) {
        rel = "Musica/" + rel;
        abs = fs::path(ProjectPaths::directorioSrc(proyecto)) / rel;
    }
    std::error_code ec;
    if (fs::exists(abs, ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists", "Ya existe " + rel + " (usa overwrite=true)");
    }

    recursos::ResumenMusicaGenerada resumen;
    if (!recursos::crearMusicaWav(abs, argumentos, resumen, error)) {
        registrarErrorOperacional("create_failed", error);
        return ResultadoComando::fallo("create_failed", error, codigosSalida::kFalloEscritura);
    }

    registrarEvento("Música sintetizada: " + rel, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"path", rel},
        {"durationSeconds", resumen.duracionSegundos},
        {"sampleRate", resumen.sampleRate},
        {"tracks", resumen.pistas},
        {"notes", resumen.notas},
        {"created", true},
    });
}

ResultadoComando assetsCrearLote(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resProy)) {
        return resProy;
    }

    const nlohmann::json* lista = nullptr;
    if (argumentos.contains("items") && argumentos["items"].is_array()) {
        lista = &argumentos["items"];
    } else if (argumentos.contains("assets") && argumentos["assets"].is_array()) {
        lista = &argumentos["assets"];
    }
    if (!lista || lista->empty()) {
        return falloUso("invalid_request",
                        "Se requiere un arreglo no vacío 'items' (o 'assets')");
    }

    const bool overwriteDefecto = argumentos.value("overwrite", false);
    const bool detenerEnError = argumentos.value("stopOnError", false);

    auto inferirTipo = [](const nlohmann::json& item) -> std::string {
        if (item.contains("kind") && item["kind"].is_string()) {
            return minusculas(item["kind"].get<std::string>());
        }
        if (item.contains("tracks")) return "music";
        if (item.contains("parts") || item.contains("primitive")) return "mesh";
        if (item.contains("preset") && !item.contains("type")) return "skybox";
        if (item.contains("basePath") || item.contains("material")) return "material";
        if (item.contains("path") && item["path"].is_string()) {
            const std::string ext = minusculas(fs::path(item["path"].get<std::string>()).extension().string());
            if (ext == ".obj") return "mesh";
            if (ext == ".wav") return item.contains("bpm") ? "music" : "sound";
            if (ext == ".png") return "image";
        }
        return "image";
    };

    nlohmann::json resultados = nlohmann::json::array();
    int creados = 0;
    int fallidos = 0;

    for (std::size_t idx = 0; idx < lista->size(); ++idx) {
        const auto& item = (*lista)[idx];
        if (!item.is_object()) {
            ++fallidos;
            resultados.push_back({{"index", idx}, {"ok", false}, {"error", "El ítem debe ser un objeto JSON"}});
            if (detenerEnError) break;
            continue;
        }

        const std::string kind = inferirTipo(item);
        nlohmann::json subArgs = item;
        subArgs.erase("kind");
        subArgs["project"] = proyecto;
        if (!subArgs.contains("overwrite")) subArgs["overwrite"] = overwriteDefecto;

        ResultadoComando r = ResultadoComando::fallo("invalid_request", "Tipo de asset no soportado: " + kind,
                                                     codigosSalida::kErrorUso);
        if (kind == "image" || kind == "imagen" || kind == "texture" || kind == "textura" ||
            kind == "sound" || kind == "sonido" || kind == "audio" || kind == "sfx") {
            r = assetCrear(subArgs);
        } else if (kind == "material" || kind == "pbr") {
            r = assetMaterialCrear(subArgs);
        } else if (kind == "mesh" || kind == "malla" || kind == "model" || kind == "obj") {
            r = assetMallaCrear(subArgs);
        } else if (kind == "skybox" || kind == "cubemap") {
            r = assetSkyboxCrear(subArgs);
        } else if (kind == "music" || kind == "musica") {
            r = assetMusicaCrear(subArgs);
        } else if (kind == "pixel_canvas" || kind == "pixel" || kind == "pixel_art") {
            r = assetPixelRender(subArgs);
        } else if (kind == "pixel_tileset" || kind == "autotile") {
            r = assetPixelTileset(subArgs);
        } else if (kind == "terrain" || kind == "terreno") {
            r = assetTerrainGenerate(subArgs);
        }

        if (r.respuesta.correcta) {
            ++creados;
            resultados.push_back({
                {"index", idx},
                {"kind", kind},
                {"ok", true},
                {"result", r.respuesta.resultado},
            });
        } else {
            ++fallidos;
            resultados.push_back({
                {"index", idx},
                {"kind", kind},
                {"ok", false},
                {"code", r.respuesta.codigoError},
                {"error", r.respuesta.mensajeError},
            });
            if (detenerEnError) break;
        }
    }

    if (fallidos > 0 && creados == 0) {
        return ResultadoComando::fallo("batch_failed",
                                       "No se pudo crear ningún asset del lote",
                                       codigosSalida::kFalloEscritura);
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"total", lista->size()},
        {"created", creados},
        {"failed", fallidos},
        {"results", std::move(resultados)},
    });
}

ResultadoComando assetAudioInfo(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto, rel;
    fs::path abs;
    ResultadoComando resultado;
    if (!rutaEnSrc(argumentos, proyecto, rel, abs, resultado)) return resultado;

    std::error_code ec;
    if (!fs::is_regular_file(abs, ec)) {
        registrarErrorOperacional("not_found", "Archivo de audio no encontrado: " + rel);
        return ResultadoComando::fallo("not_found", "No existe el archivo de audio: " + rel,
                                       codigosSalida::kRecursoNoEncontrado);
    }

    std::ifstream in(abs, std::ios::binary);
    if (!in) {
        return ResultadoComando::fallo("read_failed", "No se pudo abrir " + rel,
                                       codigosSalida::kFalloEscritura);
    }
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    auto u16 = [&](std::size_t off) -> std::uint16_t {
        return static_cast<std::uint16_t>(bytes[off]) |
               static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[off + 1]) << 8);
    };
    auto u32 = [&](std::size_t off) -> std::uint32_t {
        return static_cast<std::uint32_t>(bytes[off]) |
               (static_cast<std::uint32_t>(bytes[off + 1]) << 8) |
               (static_cast<std::uint32_t>(bytes[off + 2]) << 16) |
               (static_cast<std::uint32_t>(bytes[off + 3]) << 24);
    };

    if (bytes.size() < 44 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        return ResultadoComando::fallo("unsupported_audio",
                                       "Solo se soporta inspeccion detallada de archivos WAV RIFF: " + rel,
                                       codigosSalida::kErrorUso);
    }

    bool tieneFmt = false;
    bool tieneData = false;
    std::uint16_t audioFormat = 0;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;

    std::size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const std::uint32_t chunkSize = u32(pos + 4);
        const std::size_t body = pos + 8;
        if (std::memcmp(bytes.data() + pos, "fmt ", 4) == 0 && body + 16 <= bytes.size()) {
            audioFormat = u16(body);
            channels = u16(body + 2);
            sampleRate = u32(body + 4);
            bitsPerSample = u16(body + 14);
            tieneFmt = true;
        } else if (std::memcmp(bytes.data() + pos, "data", 4) == 0) {
            dataOffset = body;
            dataSize = std::min<std::size_t>(chunkSize, bytes.size() - body);
            tieneData = true;
        }
        pos = body + chunkSize + (chunkSize & 1u);
    }

    if (!tieneFmt || !tieneData || channels == 0 || sampleRate == 0 || bitsPerSample == 0) {
        return ResultadoComando::fallo("invalid_wav",
                                       "Cabecera WAV incompleta o invalida en " + rel,
                                       codigosSalida::kFalloGeneral);
    }

    const std::size_t bytesPorMuestra = bitsPerSample / 8;
    const std::size_t bytesPorFrame = bytesPorMuestra * channels;
    const std::size_t frames = (bytesPorFrame > 0) ? (dataSize / bytesPorFrame) : 0;
    const double duracion = (sampleRate > 0)
                                ? (static_cast<double>(frames) / static_cast<double>(sampleRate))
                                : 0.0;

    double pico = 0.0;
    double sumaCuadrados = 0.0;
    std::size_t muestrasAnalizadas = 0;
    bool clipping = false;

    if ((audioFormat == 1 && (bitsPerSample == 8 || bitsPerSample == 16 || bitsPerSample == 24 || bitsPerSample == 32)) ||
        (audioFormat == 3 && bitsPerSample == 32)) {
        const std::size_t totalMuestras = (bytesPorMuestra > 0) ? (dataSize / bytesPorMuestra) : 0;
        for (std::size_t i = 0; i < totalMuestras; ++i) {
            const std::size_t off = dataOffset + i * bytesPorMuestra;
            if (off + bytesPorMuestra > bytes.size()) break;
            double v = 0.0;
            if (audioFormat == 3 && bitsPerSample == 32) {
                float f = 0.0f;
                std::memcpy(&f, bytes.data() + off, 4);
                v = static_cast<double>(f);
            } else if (bitsPerSample == 8) {
                v = (static_cast<int>(bytes[off]) - 128) / 128.0;
            } else if (bitsPerSample == 16) {
                const auto s = static_cast<std::int16_t>(u16(off));
                v = static_cast<double>(s) / 32768.0;
            } else if (bitsPerSample == 24) {
                std::int32_t s = static_cast<std::int32_t>(bytes[off]) |
                                 (static_cast<std::int32_t>(bytes[off + 1]) << 8) |
                                 (static_cast<std::int32_t>(bytes[off + 2]) << 16);
                if (s & 0x800000) s |= ~0xFFFFFF;
                v = static_cast<double>(s) / 8388608.0;
            } else if (bitsPerSample == 32) {
                const auto s = static_cast<std::int32_t>(u32(off));
                v = static_cast<double>(s) / 2147483648.0;
            }
            const double av = std::fabs(v);
            if (av > pico) pico = av;
            if (av >= 0.999) clipping = true;
            sumaCuadrados += v * v;
            ++muestrasAnalizadas;
        }
    }

    const double rms = (muestrasAnalizadas > 0)
                           ? std::sqrt(sumaCuadrados / static_cast<double>(muestrasAnalizadas))
                           : 0.0;
    const double peakDbfs = (pico > 1e-9) ? (20.0 * std::log10(pico)) : -120.0;
    const double rmsDbfs = (rms > 1e-9) ? (20.0 * std::log10(rms)) : -120.0;
    const std::string formato = (audioFormat == 3) ? "IEEE_FLOAT" : (audioFormat == 1 ? "PCM" : "OTHER");

    return ResultadoComando::exito({
        {"project", proyecto},
        {"path", rel},
        {"format", formato},
        {"channels", channels},
        {"sampleRate", sampleRate},
        {"bitsPerSample", bitsPerSample},
        {"frames", frames},
        {"durationSeconds", duracion},
        {"peakLinear", pico},
        {"peakDbfs", peakDbfs},
        {"rmsDbfs", rmsDbfs},
        {"clipping", clipping},
        {"bytes", bytes.size()},
    });
}

}  // namespace funshi
