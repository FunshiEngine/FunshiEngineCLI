/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/ComandosAssetsVista.h"

#include <Assets/AssetPath.h>
#include <Assets/Tipos/TiposArchivo.h>
#include <Audio/miniaudio.h>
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
#include <map>
#include <string>
#include <vector>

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

namespace {

struct InfoWav {
    std::string formato;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;
    std::size_t frames = 0;
    double duracion = 0.0;
    double pico = 0.0;
    double peakDbfs = -120.0;
    double rmsDbfs = -120.0;
    double lufs = -120.0;
    bool tieneLufs = false;
    bool clipping = false;
    std::size_t bytes = 0;
};

struct BiquadK {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;
    double procesar(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// ITU-R BS.1770-4 K-weighting + integrated gated loudness para cualquier sampleRate.
void construirFiltrosKWeighting(double fs, BiquadK& preShelf, BiquadK& rlbHp) {
    constexpr double kPi = 3.14159265358979323846;
    const double fsSeguro = std::max(8000.0, fs);
    // Etapa 1: filtro shelving (+4 dB agudos, f0 ~ 1681.97 Hz)
    {
        constexpr double db = 3.999843853973347;
        constexpr double f0 = 1681.974450955533;
        constexpr double Q = 0.7071752369554196;
        const double K = std::tan(kPi * f0 / fsSeguro);
        const double Vh = std::pow(10.0, db / 20.0);
        const double Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        preShelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        preShelf.b1 = 2.0 * (K * K - Vh) / a0;
        preShelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        preShelf.a1 = 2.0 * (K * K - 1.0) / a0;
        preShelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    // Etapa 2: filtro pasa-altos RLB (f0 ~ 38.14 Hz)
    {
        constexpr double f0 = 38.13547087602444;
        constexpr double Q = 0.5003270373238773;
        const double K = std::tan(kPi * f0 / fsSeguro);
        const double a0 = 1.0 + K / Q + K * K;
        rlbHp.b0 = 1.0 / a0;
        rlbHp.b1 = -2.0 / a0;
        rlbHp.b2 = 1.0 / a0;
        rlbHp.a1 = 2.0 * (K * K - 1.0) / a0;
        rlbHp.a2 = (1.0 - K / Q + K * K) / a0;
    }
}

double pesoCanalBs1770(std::uint16_t canal, std::uint16_t totalCanales) {
    if (totalCanales == 6) {
        if (canal == 3) return 0.0;                  // LFE excluido
        if (canal == 4 || canal == 5) return 1.41;   // Ls / Rs (+1.5 dB)
        return 1.0;
    }
    if (totalCanales >= 4 && (canal == 3 || canal == 4)) return 1.41;
    return 1.0;
}

double calcularLufsDesdePcmFloat(const std::vector<float>& pcm,
                                 std::uint32_t sampleRate,
                                 std::uint16_t channels,
                                 bool& okOut) {
    okOut = false;
    if (pcm.empty() || sampleRate == 0 || channels == 0) return -120.0;
    const std::size_t frames = pcm.size() / channels;
    if (frames == 0) return -120.0;

    BiquadK shelfBase, hpBase;
    construirFiltrosKWeighting(static_cast<double>(sampleRate), shelfBase, hpBase);
    std::vector<BiquadK> shelf(channels, shelfBase);
    std::vector<BiquadK> hp(channels, hpBase);
    std::vector<double> pesos(channels, 1.0);
    for (std::uint16_t c = 0; c < channels; ++c) {
        pesos[c] = pesoCanalBs1770(c, channels);
    }

    // Calcular energia ponderada por frame (suma ponderada de y_c^2).
    std::vector<double> energiaFrame(frames, 0.0);
    for (std::size_t f = 0; f < frames; ++f) {
        double e = 0.0;
        const std::size_t base = f * channels;
        for (std::uint16_t c = 0; c < channels; ++c) {
            const double y1 = shelf[c].procesar(static_cast<double>(pcm[base + c]));
            const double y2 = hp[c].procesar(y1);
            e += pesos[c] * y2 * y2;
        }
        energiaFrame[f] = e;
    }

    const std::size_t bloque =
        std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(0.4 * sampleRate)));
    const std::size_t paso =
        std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(0.1 * sampleRate)));

    // Suma prefija para bloques de 400ms con solapamiento 75% en O(N).
    std::vector<double> pref(frames + 1, 0.0);
    for (std::size_t f = 0; f < frames; ++f) pref[f + 1] = pref[f] + energiaFrame[f];

    // Clips cortos (< 400 ms, muy comunes en SFX): medir sobre toda la duracion.
    if (frames < bloque) {
        const double z = pref[frames] / static_cast<double>(frames);
        okOut = true;
        return (z > 1e-12) ? (-0.691 + 10.0 * std::log10(z)) : -120.0;
    }

    std::vector<double> bloquesZ;
    for (std::size_t ini = 0; ini + bloque <= frames; ini += paso) {
        const double z = (pref[ini + bloque] - pref[ini]) / static_cast<double>(bloque);
        bloquesZ.push_back(z);
    }
    if (bloquesZ.empty()) return -120.0;

    // Compuerta absoluta: -70 LUFS.
    double sumaAbs = 0.0;
    std::size_t cntAbs = 0;
    for (double z : bloquesZ) {
        if (z <= 1e-12) continue;
        const double l = -0.691 + 10.0 * std::log10(z);
        if (l > -70.0) {
            sumaAbs += z;
            ++cntAbs;
        }
    }
    if (cntAbs == 0) {
        okOut = true;
        return -120.0;
    }
    const double gammaRel =
        (-0.691 + 10.0 * std::log10(sumaAbs / static_cast<double>(cntAbs))) - 10.0;

    // Compuerta relativa: gamma_r = L_ungated - 10 LU.
    double sumaRel = 0.0;
    std::size_t cntRel = 0;
    for (double z : bloquesZ) {
        if (z <= 1e-12) continue;
        const double l = -0.691 + 10.0 * std::log10(z);
        if (l > gammaRel && l > -70.0) {
            sumaRel += z;
            ++cntRel;
        }
    }
    const double zFinal = (cntRel > 0) ? (sumaRel / static_cast<double>(cntRel))
                                       : (sumaAbs / static_cast<double>(cntAbs));
    okOut = true;
    return (zFinal > 1e-12) ? (-0.691 + 10.0 * std::log10(zFinal)) : -120.0;
}

bool decodificarAudioConMiniaudio(const std::vector<std::uint8_t>& bytes,
                                  const std::string& formatoNombre,
                                  InfoWav& out,
                                  std::string& error) {
    if (bytes.empty()) {
        error = "Archivo de audio vacio";
        return false;
    }
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, 0);
    ma_decoder dec{};
    const ma_result rInit =
        ma_decoder_init_memory(bytes.data(), bytes.size(), &cfg, &dec);
    if (rInit != MA_SUCCESS) {
        error = "No se pudo decodificar audio (" + formatoNombre + ")";
        return false;
    }

    const std::uint16_t canales = static_cast<std::uint16_t>(dec.outputChannels);
    const std::uint32_t tasa = static_cast<std::uint32_t>(dec.outputSampleRate);
    if (canales == 0 || tasa == 0) {
        ma_decoder_uninit(&dec);
        error = "Metadatos de canales o sampleRate invalidos";
        return false;
    }

    std::vector<float> pcm;
    constexpr ma_uint64 kChunk = 4096;
    std::vector<float> buf(static_cast<std::size_t>(kChunk) * canales);
    std::size_t framesTotales = 0;
    double pico = 0.0;
    double sumaCuad = 0.0;
    std::size_t muestrasTotales = 0;
    bool clip = false;

    // Tope de seguridad de 20 minutos en memoria (~210 MB estereo 44.1kHz).
    constexpr std::size_t kMaxFrames = 48000u * 60u * 20u;
    while (framesTotales < kMaxFrames) {
        ma_uint64 leidos = 0;
        const ma_result rr = ma_decoder_read_pcm_frames(&dec, buf.data(), kChunk, &leidos);
        if (leidos == 0) break;
        const std::size_t nMuestras = static_cast<std::size_t>(leidos) * canales;
        pcm.insert(pcm.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(nMuestras));
        for (std::size_t i = 0; i < nMuestras; ++i) {
            const double v = static_cast<double>(buf[i]);
            const double av = std::fabs(v);
            if (av > pico) pico = av;
            if (av >= 0.999) clip = true;
            sumaCuad += v * v;
        }
        framesTotales += static_cast<std::size_t>(leidos);
        muestrasTotales += nMuestras;
        if (rr != MA_SUCCESS) break;
    }
    ma_decoder_uninit(&dec);

    out.formato = formatoNombre;
    out.channels = canales;
    out.sampleRate = tasa;
    out.frames = framesTotales;
    out.duracion = static_cast<double>(framesTotales) / static_cast<double>(tasa);
    out.pico = pico;
    out.clipping = clip;
    out.bytes = bytes.size();
    const double rms = (muestrasTotales > 0)
                           ? std::sqrt(sumaCuad / static_cast<double>(muestrasTotales))
                           : 0.0;
    out.peakDbfs = (pico > 1e-9) ? (20.0 * std::log10(pico)) : -120.0;
    out.rmsDbfs = (rms > 1e-9) ? (20.0 * std::log10(rms)) : -120.0;
    out.lufs = calcularLufsDesdePcmFloat(pcm, tasa, canales, out.tieneLufs);
    return true;
}

double redondear2(double v) { return std::round(v * 100.0) / 100.0; }

bool analizarWavBytes(const std::vector<std::uint8_t>& bytes, InfoWav& out,
                      std::string& codigoError, std::string& error) {
    out = {};
    out.bytes = bytes.size();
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
        codigoError = "unsupported_audio";
        error = "Cabecera RIFF/WAVE ausente o invalida";
        return false;
    }

    bool tieneFmt = false;
    bool tieneData = false;
    std::uint16_t audioFormat = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;

    std::size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const std::uint32_t chunkSize = u32(pos + 4);
        const std::size_t body = pos + 8;
        if (std::memcmp(bytes.data() + pos, "fmt ", 4) == 0 && body + 16 <= bytes.size()) {
            audioFormat = u16(body);
            out.channels = u16(body + 2);
            out.sampleRate = u32(body + 4);
            out.bitsPerSample = u16(body + 14);
            tieneFmt = true;
        } else if (std::memcmp(bytes.data() + pos, "data", 4) == 0) {
            dataOffset = body;
            dataSize = (std::min)(static_cast<std::size_t>(chunkSize), bytes.size() - body);
            tieneData = true;
        }
        const std::size_t salto = static_cast<std::size_t>(chunkSize) + (chunkSize & 1u);
        if (salto > bytes.size() - body) break;
        pos = body + salto;
    }

    if (!tieneFmt || !tieneData || out.channels == 0 || out.sampleRate == 0 ||
        out.bitsPerSample == 0) {
        codigoError = "invalid_wav";
        error = "Cabecera WAV incompleta o invalida";
        return false;
    }

    const std::size_t bytesPorMuestra = out.bitsPerSample / 8;
    const std::size_t bytesPorFrame = bytesPorMuestra * out.channels;
    out.frames = (bytesPorFrame > 0) ? (dataSize / bytesPorFrame) : 0;
    out.duracion = (out.sampleRate > 0)
                       ? (static_cast<double>(out.frames) / static_cast<double>(out.sampleRate))
                       : 0.0;

    double sumaCuadrados = 0.0;
    std::size_t muestrasAnalizadas = 0;
    std::vector<float> pcmFloat;

    if ((audioFormat == 1 && (out.bitsPerSample == 8 || out.bitsPerSample == 16 ||
                              out.bitsPerSample == 24 || out.bitsPerSample == 32)) ||
        (audioFormat == 3 && out.bitsPerSample == 32)) {
        const std::size_t totalMuestras = (bytesPorMuestra > 0) ? (dataSize / bytesPorMuestra) : 0;
        pcmFloat.reserve(totalMuestras);
        for (std::size_t i = 0; i < totalMuestras; ++i) {
            const std::size_t off = dataOffset + i * bytesPorMuestra;
            if (off + bytesPorMuestra > bytes.size()) break;
            double v = 0.0;
            if (audioFormat == 3 && out.bitsPerSample == 32) {
                float f = 0.0f;
                std::memcpy(&f, bytes.data() + off, 4);
                v = static_cast<double>(f);
            } else if (out.bitsPerSample == 8) {
                v = (static_cast<int>(bytes[off]) - 128) / 128.0;
            } else if (out.bitsPerSample == 16) {
                const auto s = static_cast<std::int16_t>(u16(off));
                v = static_cast<double>(s) / 32768.0;
            } else if (out.bitsPerSample == 24) {
                std::int32_t s = static_cast<std::int32_t>(bytes[off]) |
                                 (static_cast<std::int32_t>(bytes[off + 1]) << 8) |
                                 (static_cast<std::int32_t>(bytes[off + 2]) << 16);
                if (s & 0x800000) s |= ~0xFFFFFF;
                v = static_cast<double>(s) / 8388608.0;
            } else if (out.bitsPerSample == 32) {
                const auto s = static_cast<std::int32_t>(u32(off));
                v = static_cast<double>(s) / 2147483648.0;
            }
            pcmFloat.push_back(static_cast<float>(v));
            const double av = std::fabs(v);
            if (av > out.pico) out.pico = av;
            if (av >= 0.999) out.clipping = true;
            sumaCuadrados += v * v;
            ++muestrasAnalizadas;
        }
    }

    const double rms = (muestrasAnalizadas > 0)
                           ? std::sqrt(sumaCuadrados / static_cast<double>(muestrasAnalizadas))
                           : 0.0;
    out.peakDbfs = (out.pico > 1e-9) ? (20.0 * std::log10(out.pico)) : -120.0;
    out.rmsDbfs = (rms > 1e-9) ? (20.0 * std::log10(rms)) : -120.0;
    out.lufs = calcularLufsDesdePcmFloat(pcmFloat, out.sampleRate, out.channels, out.tieneLufs);
    out.formato = (audioFormat == 3) ? "IEEE_FLOAT" : (audioFormat == 1 ? "PCM" : "OTHER");
    return true;
}

std::string extensionMinuscula(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

bool validarCabeceraComprimida(const std::string& ext, const std::vector<std::uint8_t>& bytes,
                               std::string& formatoOut, std::uint32_t& sampleRateOut,
                               std::uint16_t& channelsOut) {
    sampleRateOut = 0;
    channelsOut = 0;
    if (bytes.size() < 4) return false;
    if (ext == ".ogg") {
        formatoOut = "OGG";
        if (std::memcmp(bytes.data(), "OggS", 4) != 0) return false;
        // Cabecera Vorbis opcional (0x01 + "vorbis") dentro de los primeros bytes.
        for (std::size_t i = 0;
             i + 16 < (std::min)(bytes.size(), static_cast<std::size_t>(128)); ++i) {
            if (bytes[i] == 1 && std::memcmp(bytes.data() + i + 1, "vorbis", 6) == 0 &&
                i + 16 <= bytes.size()) {
                channelsOut = bytes[i + 11];
                sampleRateOut = static_cast<std::uint32_t>(bytes[i + 12]) |
                                (static_cast<std::uint32_t>(bytes[i + 13]) << 8) |
                                (static_cast<std::uint32_t>(bytes[i + 14]) << 16) |
                                (static_cast<std::uint32_t>(bytes[i + 15]) << 24);
                break;
            }
        }
        return true;
    }
    if (ext == ".flac") {
        formatoOut = "FLAC";
        if (std::memcmp(bytes.data(), "fLaC", 4) != 0) return false;
        if (bytes.size() >= 26 && (bytes[4] & 0x7Fu) == 0) {
            const std::uint32_t packed = (static_cast<std::uint32_t>(bytes[18]) << 16) |
                                         (static_cast<std::uint32_t>(bytes[19]) << 8) |
                                         static_cast<std::uint32_t>(bytes[20]);
            sampleRateOut = (packed >> 4) & 0xFFFFFu;
            channelsOut = static_cast<std::uint16_t>(((packed >> 1) & 0x7u) + 1u);
        }
        return true;
    }
    if (ext == ".mp3") {
        formatoOut = "MP3";
        if (std::memcmp(bytes.data(), "ID3", 3) == 0) return true;
        return bytes[0] == 0xFF && (bytes[1] & 0xE0u) == 0xE0u;
    }
    return false;
}

}  // namespace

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

    InfoWav info;
    std::string codigoErr;
    std::string msgErr;
    const std::string ext = extensionMinuscula(abs);
    bool ok = false;
    if (ext == ".wav") {
        ok = analizarWavBytes(bytes, info, codigoErr, msgErr);
    } else if (ext == ".ogg" || ext == ".mp3" || ext == ".flac") {
        const std::string fmt = (ext == ".ogg") ? "OGG" : ((ext == ".mp3") ? "MP3" : "FLAC");
        ok = decodificarAudioConMiniaudio(bytes, fmt, info, msgErr);
        if (!ok) codigoErr = "corrupt_audio";
    } else {
        codigoErr = "unsupported_audio";
        msgErr = "Formato de audio no soportado";
    }
    if (!ok) {
        const int salida = (codigoErr == "unsupported_audio")
                               ? codigosSalida::kErrorUso
                               : codigosSalida::kFalloGeneral;
        return ResultadoComando::fallo(codigoErr, msgErr + ": " + rel, salida);
    }

    nlohmann::json salida = {
        {"project", proyecto},
        {"path", rel},
        {"format", info.formato},
        {"channels", info.channels},
        {"sampleRate", info.sampleRate},
        {"bitsPerSample", info.bitsPerSample},
        {"frames", info.frames},
        {"durationSeconds", info.duracion},
        {"peakLinear", info.pico},
        {"peakDbfs", redondear2(info.peakDbfs)},
        {"rmsDbfs", redondear2(info.rmsDbfs)},
        {"lufs", redondear2(info.lufs)},
        {"clipping", info.clipping},
        {"bytes", info.bytes},
    };
    return ResultadoComando::exito(std::move(salida));
}

ResultadoComando assetAudioAudit(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string errValid;
    if (!validarArgumentos(argumentos,
                           {{"folder", false, nlohmann::json::value_t::string},
                            {"minDuration", false, nlohmann::json::value_t::number_float},
                            {"maxPeakDbfs", false, nlohmann::json::value_t::number_float},
                            {"silenceDbfs", false, nlohmann::json::value_t::number_float},
                            {"maxFolderDeltaLufs", false, nlohmann::json::value_t::number_float},
                            {"maxOutlierLufs", false, nlohmann::json::value_t::number_float}},
                           errValid)) {
        registrarErrorUso("invalid_request", errValid);
        return ResultadoComando::fallo("invalid_request", errValid, codigosSalida::kErrorUso);
    }

    const double minDuracion = argumentos.value("minDuration", 0.05);
    const double maxPicoDbfs = argumentos.value("maxPeakDbfs", -0.1);
    const double umbralSilencioDbfs = argumentos.value("silenceDbfs", -60.0);
    const double maxDeltaCarpeta = argumentos.value("maxFolderDeltaLufs", 6.0);
    const double maxOutlierLufs = argumentos.value("maxOutlierLufs", 6.0);

    const fs::path srcDir(ProjectPaths::directorioSrc(proyecto));
    fs::path raiz = srcDir;
    if (argumentos.contains("folder") && !argumentos["folder"].get<std::string>().empty()) {
        std::string relFolder = AssetPath::normalize(argumentos["folder"].get<std::string>());
        for (const std::string& prefijo : {std::string("src/"), "src" + proyecto + "/"}) {
            if (relFolder.rfind(prefijo, 0) == 0) relFolder = relFolder.substr(prefijo.size());
        }
        raiz = srcDir / relFolder;
        if (!rutaSegura(srcDir, raiz,
                        "folder intenta escapar del directorio src del proyecto", resultado)) {
            return resultado;
        }
    }

    std::vector<fs::path> archivosAudio;
    std::error_code ec;
    if (fs::is_directory(raiz, ec) && !ec) {
        for (const auto& entry : fs::recursive_directory_iterator(raiz, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::string ext = extensionMinuscula(entry.path());
            if (ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac") {
                archivosAudio.push_back(entry.path());
            }
        }
    }
    std::sort(archivosAudio.begin(), archivosAudio.end());

    nlohmann::json archivosJson = nlohmann::json::array();
    nlohmann::json issues = nlohmann::json::array();
    int errores = 0;
    int avisos = 0;

    auto emitirIssue = [&](const std::string& severidad, const std::string& codigo,
                           const std::string& relPath, const std::string& mensaje) {
        if (severidad == "error") ++errores;
        else ++avisos;
        issues.push_back({
            {"severity", severidad},
            {"code", codigo},
            {"path", relPath},
            {"message", mensaje},
        });
    };

    struct AcumCarpeta {
        int count = 0;
        int lufsCount = 0;
        double sumLufs = 0.0;
        double minLufs = 1e9;
        double maxLufs = -1e9;
        double sumRms = 0.0;
        double sumPeak = 0.0;
        double totalDur = 0.0;
        std::vector<std::pair<std::string, double>> archivosLufs;
    };
    std::map<std::string, AcumCarpeta> porCarpeta;

    for (const fs::path& absPath : archivosAudio) {
        const std::string relPath =
            AssetPath::normalize(fs::relative(absPath, srcDir, ec).generic_string());
        const fs::path parentRel = fs::path(relPath).parent_path();
        const std::string carpeta = parentRel.empty() ? "." : AssetPath::normalize(parentRel.generic_string());
        const std::string ext = extensionMinuscula(absPath);

        std::ifstream in(absPath, std::ios::binary);
        if (!in) {
            emitirIssue("error", "read_failed", relPath, "No se pudo abrir el archivo de audio");
            archivosJson.push_back({{"path", relPath}, {"folder", carpeta}, {"valid", false}, {"error", "read_failed"}});
            continue;
        }
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                              std::istreambuf_iterator<char>());

        InfoWav info;
        bool decodificadoOk = false;
        std::string msgErr;
        if (ext == ".wav") {
            std::string codErr;
            decodificadoOk = analizarWavBytes(bytes, info, codErr, msgErr);
            if (!decodificadoOk) {
                emitirIssue("error", "invalid_wav", relPath, msgErr);
                archivosJson.push_back({
                    {"path", relPath},
                    {"folder", carpeta},
                    {"format", "WAV"},
                    {"bytes", bytes.size()},
                    {"valid", false},
                    {"error", msgErr},
                });
                continue;
            }
        } else {
            std::string formato;
            std::uint32_t srHdr = 0;
            std::uint16_t chHdr = 0;
            const bool headerOk = validarCabeceraComprimida(ext, bytes, formato, srHdr, chHdr);
            if (!headerOk) {
                emitirIssue("error", "corrupt_audio", relPath,
                            "Cabecera de audio comprimido invalida o archivo vacio");
                archivosJson.push_back({
                    {"path", relPath},
                    {"folder", carpeta},
                    {"format", formato},
                    {"bytes", bytes.size()},
                    {"headerValid", false},
                    {"valid", false},
                });
                continue;
            }
            decodificadoOk = decodificarAudioConMiniaudio(bytes, formato, info, msgErr);
            if (!decodificadoOk) {
                // Cabecera valida pero miniaudio no decodifico (ej. stream truncado)
                nlohmann::json item = {
                    {"path", relPath},
                    {"folder", carpeta},
                    {"format", formato},
                    {"bytes", bytes.size()},
                    {"headerValid", true},
                    {"decoded", false},
                    {"valid", true},
                    {"decodeWarning", msgErr},
                };
                if (srHdr > 0) item["sampleRate"] = srHdr;
                if (chHdr > 0) item["channels"] = chHdr;
                archivosJson.push_back(std::move(item));
                continue;
            }
        }

        nlohmann::json fileIssues = nlohmann::json::array();
        if (info.clipping || info.peakDbfs > maxPicoDbfs) {
            emitirIssue("warning", "clipping", relPath,
                        "El audio satura o supera maxPeakDbfs");
            fileIssues.push_back("clipping");
        }
        if (info.duracion < minDuracion) {
            emitirIssue("warning", "too_short", relPath,
                        "Duracion por debajo del umbral minDuration");
            fileIssues.push_back("too_short");
        }
        if (info.rmsDbfs <= umbralSilencioDbfs) {
            emitirIssue("warning", "near_silent", relPath,
                        "Nivel RMS por debajo del umbral silenceDbfs");
            fileIssues.push_back("near_silent");
        }

        AcumCarpeta& ac = porCarpeta[carpeta];
        ac.count++;
        ac.sumRms += info.rmsDbfs;
        ac.sumPeak += info.peakDbfs;
        ac.totalDur += info.duracion;
        if (info.tieneLufs && info.lufs > -115.0) {
            ac.lufsCount++;
            ac.sumLufs += info.lufs;
            ac.minLufs = std::min(ac.minLufs, info.lufs);
            ac.maxLufs = std::max(ac.maxLufs, info.lufs);
            ac.archivosLufs.emplace_back(relPath, info.lufs);
        }

        archivosJson.push_back({
            {"path", relPath},
            {"folder", carpeta},
            {"format", info.formato},
            {"channels", info.channels},
            {"sampleRate", info.sampleRate},
            {"bitsPerSample", info.bitsPerSample},
            {"frames", info.frames},
            {"durationSeconds", info.duracion},
            {"peakLinear", info.pico},
            {"peakDbfs", redondear2(info.peakDbfs)},
            {"rmsDbfs", redondear2(info.rmsDbfs)},
            {"lufs", redondear2(info.lufs)},
            {"clipping", info.clipping},
            {"bytes", info.bytes},
            {"decoded", true},
            {"valid", true},
            {"warnings", std::move(fileIssues)},
        });
    }

    // Estadisticas por carpeta + deteccion de outliers internos.
    nlohmann::json carpetasJson = nlohmann::json::array();
    struct ResumenCarpeta {
        std::string nombre;
        double avgLufs = -120.0;
        bool tieneLufs = false;
    };
    std::vector<ResumenCarpeta> resumenesCarpetas;
    for (const auto& [carpeta, ac] : porCarpeta) {
        const bool tieneLufs = ac.lufsCount > 0;
        const double avgLufs = tieneLufs ? (ac.sumLufs / static_cast<double>(ac.lufsCount)) : -120.0;
        const double avgRms = ac.count > 0 ? (ac.sumRms / static_cast<double>(ac.count)) : -120.0;
        const double avgPeak = ac.count > 0 ? (ac.sumPeak / static_cast<double>(ac.count)) : -120.0;
        nlohmann::json fj = {
            {"folder", carpeta},
            {"count", ac.count},
            {"avgLufs", redondear2(avgLufs)},
            {"minLufs", tieneLufs ? redondear2(ac.minLufs) : -120.0},
            {"maxLufs", tieneLufs ? redondear2(ac.maxLufs) : -120.0},
            {"avgRmsDbfs", redondear2(avgRms)},
            {"avgPeakDbfs", redondear2(avgPeak)},
            {"totalDurationSeconds", redondear2(ac.totalDur)},
        };
        carpetasJson.push_back(std::move(fj));
        resumenesCarpetas.push_back({carpeta, avgLufs, tieneLufs});

        if (ac.archivosLufs.size() >= 2) {
            for (const auto& [rutaArch, lufsArch] : ac.archivosLufs) {
                const double diff = std::fabs(lufsArch - avgLufs);
                if (diff > maxOutlierLufs) {
                    emitirIssue("warning", "loudness_outlier", rutaArch,
                                "Sonoridad (" + std::to_string(redondear2(lufsArch)) +
                                    " LUFS) desvia " + std::to_string(redondear2(diff)) +
                                    " LU respecto al promedio de la carpeta '" + carpeta + "' (" +
                                    std::to_string(redondear2(avgLufs)) + " LUFS)");
                }
            }
        }
    }

    // Comparacion par-a-par entre carpetas (p. ej. Musica vs Sonidos).
    nlohmann::json comparacionesJson = nlohmann::json::array();
    for (std::size_t i = 0; i < resumenesCarpetas.size(); ++i) {
        if (!resumenesCarpetas[i].tieneLufs) continue;
        for (std::size_t j = i + 1; j < resumenesCarpetas.size(); ++j) {
            if (!resumenesCarpetas[j].tieneLufs) continue;
            const double delta = resumenesCarpetas[i].avgLufs - resumenesCarpetas[j].avgLufs;
            const double absDelta = std::fabs(delta);
            const bool desbalance = absDelta > maxDeltaCarpeta;
            comparacionesJson.push_back({
                {"folderA", resumenesCarpetas[i].nombre},
                {"folderB", resumenesCarpetas[j].nombre},
                {"avgLufsA", redondear2(resumenesCarpetas[i].avgLufs)},
                {"avgLufsB", redondear2(resumenesCarpetas[j].avgLufs)},
                {"deltaLufs", redondear2(delta)},
                {"absDeltaLufs", redondear2(absDelta)},
                {"mismatch", desbalance},
            });
            if (desbalance) {
                emitirIssue("warning", "folder_loudness_mismatch",
                            resumenesCarpetas[i].nombre + " vs " + resumenesCarpetas[j].nombre,
                            "Diferencia media de sonoridad de " +
                                std::to_string(redondear2(absDelta)) +
                                " LUFS entre carpetas (supera maxFolderDeltaLufs)");
            }
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"scanned", archivosAudio.size()},
        {"valid", errores == 0},
        {"errorCount", errores},
        {"warningCount", avisos},
        {"thresholds", {{"minDuration", minDuracion},
                        {"maxPeakDbfs", maxPicoDbfs},
                        {"silenceDbfs", umbralSilencioDbfs},
                        {"maxFolderDeltaLufs", maxDeltaCarpeta},
                        {"maxOutlierLufs", maxOutlierLufs}}},
        {"byFolder", std::move(carpetasJson)},
        {"folderComparisons", std::move(comparacionesJson)},
        {"files", std::move(archivosJson)},
        {"issues", std::move(issues)},
    });
}

}  // namespace funshi
