/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Comandos/Mallas/ComandosMallas.h"

#include <Assets/AssetPath.h>
#include <Assets/Tipos/TiposArchivo.h>
#include <Configuracion/ProjectPaths.h>

#include "Comandos/ComandosBorrado.h"
#include "Comandos/ComandosComun.h"
#include "Escena/ContextoEscena.h"
#include "Mallas/MallaObj.h"
#include "Mallas/ThumbnailMalla.h"
#include "Nucleo/Registro.h"
#include "Validacion/ValidacionArgs.h"

#include <funshi_assets/ImagenesAsset.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace funshi {

namespace fs = std::filesystem;

namespace {

constexpr double kDistanciaSoldadura = 0.0003;
constexpr double kAnguloSuavizado = 40.0;

ResultadoComando falloUso(const std::string& codigo, const std::string& mensaje) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
}

ResultadoComando falloOperativo(const std::string& codigo, const std::string& mensaje,
                                int salida) {
    registrarErrorOperacional(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, salida);
}

std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string extensionMinusculas(const fs::path& ruta) {
    return minusculas(ruta.extension().string());
}

// Normaliza una ruta de asset: quita "src/" o "src<Proyecto>/" y comprueba que
// quede dentro de src/. Devuelve false con `resultado` listo si no es válida.
bool prepararRutaSrc(const std::string& proyecto, const std::string& texto,
                     std::string& rel, fs::path& abs, ResultadoComando& resultado,
                     bool debeExistir) {
    rel = AssetPath::normalize(texto);
    for (const std::string& prefijo : {std::string("src/"), "src" + proyecto + "/"}) {
        if (rel.rfind(prefijo, 0) == 0) {
            rel = rel.substr(prefijo.size());
            break;
        }
    }
    if (rel.empty()) {
        resultado = falloUso("invalid_request", "La ruta no puede estar vacía");
        return false;
    }
    const fs::path src = ProjectPaths::directorioSrc(proyecto);
    abs = src / rel;
    const fs::path padre = abs.parent_path().empty() ? src : abs.parent_path();
    if (!rutaSegura(src, padre, "La ruta intenta escapar del directorio src del proyecto",
                    resultado)) {
        return false;
    }
    std::error_code ec;
    if (debeExistir) {
        if (!fs::is_regular_file(abs, ec) || ec) {
            resultado = falloOperativo(
                "file_not_found",
                "No existe el archivo " + rel + " en src/ (asset.list muestra los assets)",
                codigosSalida::kRecursoNoEncontrado);
            return false;
        }
    }
    return true;
}

bool leerNumero(const nlohmann::json& argumentos, const char* clave, double porDefecto,
                double minimo, double maximo, double& valor, std::string& error) {
    valor = porDefecto;
    if (!argumentos.contains(clave)) return true;
    const auto& v = argumentos[clave];
    if (!v.is_number()) {
        error = std::string(clave) + " debe ser un número";
        return false;
    }
    valor = v.get<double>();
    if (!std::isfinite(valor) || valor < minimo || valor > maximo) {
        error = std::string(clave) + " debe estar entre " + std::to_string(minimo) + " y " +
                std::to_string(maximo);
        return false;
    }
    return true;
}

bool leerEntero(const nlohmann::json& argumentos, const char* clave, int porDefecto,
                int minimo, int maximo, int& valor, std::string& error) {
    valor = porDefecto;
    if (!argumentos.contains(clave)) return true;
    const auto& v = argumentos[clave];
    if (!v.is_number_unsigned() && !v.is_number_integer()) {
        error = std::string(clave) + " debe ser un entero";
        return false;
    }
    const long long n = v.get<long long>();
    if (n < minimo || n > maximo) {
        error = std::string(clave) + " debe estar entre " + std::to_string(minimo) + " y " +
                std::to_string(maximo);
        return false;
    }
    valor = static_cast<int>(n);
    return true;
}

nlohmann::json advertenciasDe(const mallas::EstadisticasMalla& s) {
    nlohmann::json lista = nlohmann::json::array();
    auto agregar = [&](const char* codigo, const std::string& mensaje) {
        lista.push_back({{"code", codigo}, {"message", mensaje}});
    };
    if (s.verticesDuplicados > 0) {
        agregar("duplicate_vertices",
                "Hay " + std::to_string(s.verticesDuplicados) +
                    " vértices duplicados: asset.mesh.optimize los suelda");
    }
    if (s.caras > 0 && s.bordesAbiertos > 0) {
        agregar("open_mesh", "La malla tiene " + std::to_string(s.bordesAbiertos) +
                                 " bordes abiertos (no es cerrada)");
    }
    if (s.aristasNoManifold > 0) {
        agregar("non_manifold", "La malla tiene " + std::to_string(s.aristasNoManifold) +
                                    " aristas no-manifold");
    }
    if (s.caras > 0 && !s.tieneUVs) {
        agregar("no_uvs", "La malla no declara coordenadas UV");
    }
    if (s.caras > 0 && !s.tieneNormales) {
        agregar("no_normals", "La malla no declara normales");
    }
    if (s.volumen < -1e-9) {
        agregar("inward_normals",
                "El volumen es negativo: las normales apuntan hacia adentro. "
                "asset.mesh.optimize las reorienta");
    }
    if (s.componentes > 1) {
        agregar("multiple_components",
                "La malla se compone de " + std::to_string(s.componentes) +
                    " piezas separadas");
    }
    return lista;
}

mallas::OpcionesOptimizar opcionesOptimizar(const nlohmann::json& argumentos,
                                            bool porDefectoOptimizar) {
    mallas::OpcionesOptimizar op;
    op.soldar = argumentos.value("weld", porDefectoOptimizar);
    op.distanciaSoldadura = argumentos.value("weldDistance", kDistanciaSoldadura);
    op.quitarVerticesSueltos = argumentos.value("removeLoose", porDefectoOptimizar);
    op.recalcularNormales = argumentos.value("recalcNormals", porDefectoOptimizar);
    op.suavizar = op.recalcularNormales;
    op.anguloSuavizado = argumentos.value("smoothAngle", kAnguloSuavizado);
    if (!op.suavizar) op.anguloSuavizado = 0.0;
    op.quitarCubosBasura = argumentos.value("removeStrayCubes", false);
    return op;
}

std::vector<fs::path> objBajoSrc(const fs::path& src) {
    std::vector<fs::path> archivos;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(src, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        if (extensionMinusculas(it->path()) == ".obj") archivos.push_back(it->path());
    }
    std::sort(archivos.begin(), archivos.end());
    return archivos;
}

bool esExtensionTexto(const fs::path& ruta) {
    static const std::set<std::string> extensiones = {
        ".obj",  ".mtl",  ".json", ".prefab", ".html", ".txt",  ".xml",
        ".yml",  ".yaml", ".ini",  ".cfg",    ".scene", ".java", ".cpp",
        ".h",    ".hpp",  ".fscene"};
    return extensiones.count(extensionMinusculas(ruta)) > 0;
}

}  // namespace

ResultadoComando assetMeshInfo(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"path", true, nlohmann::json::value_t::string}}, error)) {
        return falloUso("invalid_request", error);
    }

    std::string rel;
    fs::path abs;
    if (!prepararRutaSrc(proyecto, argumentos["path"].get<std::string>(), rel, abs, resultado,
                         true)) {
        return resultado;
    }
    if (extensionMinusculas(abs) != ".obj") {
        return falloUso("unsupported_extension",
                        "asset.mesh.info solo analiza archivos .obj (recibido " + rel + ")");
    }

    mallas::MallaObj malla;
    if (!mallas::leerObj(abs, malla, error)) {
        return falloOperativo("read_failed", error, codigosSalida::kRecursoNoEncontrado);
    }
    const mallas::EstadisticasMalla stats = mallas::analizarMalla(malla);
    std::error_code ec;
    return ResultadoComando::exito({
        {"project", proyecto},
        {"path", rel},
        {"size", static_cast<std::uint64_t>(fs::file_size(abs, ec))},
        {"stats", mallas::estadisticasAJson(stats)},
        {"warnings", advertenciasDe(stats)},
    });
}

ResultadoComando assetMeshOptimize(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"path", false, nlohmann::json::value_t::string},
                            {"paths", false, nlohmann::json::value_t::array},
                            {"all", false, nlohmann::json::value_t::boolean},
                            {"weld", false, nlohmann::json::value_t::boolean},
                            {"weldDistance", false, nlohmann::json::value_t::number_float},
                            {"removeLoose", false, nlohmann::json::value_t::boolean},
                            {"recalcNormals", false, nlohmann::json::value_t::boolean},
                            {"smoothAngle", false, nlohmann::json::value_t::number_float},
                            {"removeStrayCubes", false, nlohmann::json::value_t::boolean},
                            {"backup", false, nlohmann::json::value_t::boolean},
                            {"dryRun", false, nlohmann::json::value_t::boolean}},
                           error)) {
        return falloUso("invalid_request", error);
    }

    const int fuentes = (argumentos.contains("path") ? 1 : 0) +
                        (argumentos.contains("paths") ? 1 : 0) +
                        (argumentos.value("all", false) ? 1 : 0);
    if (fuentes != 1) {
        return falloUso("invalid_request",
                        "Indica exactamente una fuente: path, paths[] o all=true");
    }

    double distancia = kDistanciaSoldadura;
    double angulo = kAnguloSuavizado;
    if (!leerNumero(argumentos, "weldDistance", kDistanciaSoldadura, 0.0, 1000.0, distancia,
                    error) ||
        !leerNumero(argumentos, "smoothAngle", kAnguloSuavizado, 0.0, 180.0, angulo, error)) {
        return falloUso("invalid_request", error);
    }
    argumentos["weldDistance"] = distancia;
    argumentos["smoothAngle"] = angulo;

    std::vector<std::pair<std::string, fs::path>> archivos;
    const fs::path src = ProjectPaths::directorioSrc(proyecto);
    if (argumentos.contains("path")) {
        std::string rel;
        fs::path abs;
        if (!prepararRutaSrc(proyecto, argumentos["path"].get<std::string>(), rel, abs, resultado,
                             true)) {
            return resultado;
        }
        if (extensionMinusculas(abs) != ".obj") {
            return falloUso("unsupported_extension",
                            "asset.mesh.optimize solo procesa archivos .obj (recibido " + rel + ")");
        }
        archivos.emplace_back(rel, abs);
    } else if (argumentos.contains("paths")) {
        for (const auto& valor : argumentos["paths"]) {
            if (!valor.is_string()) {
                return falloUso("invalid_request", "paths debe ser una lista de textos");
            }
            std::string rel;
            fs::path abs;
            if (!prepararRutaSrc(proyecto, valor.get<std::string>(), rel, abs, resultado, true)) {
                return resultado;
            }
            if (extensionMinusculas(abs) != ".obj") {
                return falloUso("unsupported_extension",
                                "asset.mesh.optimize solo procesa archivos .obj (recibido " + rel + ")");
            }
            archivos.emplace_back(rel, abs);
        }
    } else {
        for (const fs::path& abs : objBajoSrc(src)) {
            std::error_code ec;
            const std::string rel = AssetPath::normalize(fs::relative(abs, src, ec).generic_string());
            if (!ec) archivos.emplace_back(rel, abs);
        }
    }
    if (archivos.empty()) {
        return falloUso("no_assets", "No se encontraron archivos .obj para optimizar");
    }

    const bool backup = argumentos.value("backup", true);
    const bool dryRun = argumentos.value("dryRun", false);
    const mallas::OpcionesOptimizar opciones = opcionesOptimizar(argumentos, true);

    nlohmann::json informe = nlohmann::json::array();
    std::size_t cambiados = 0;
    std::size_t verticesAntes = 0;
    std::size_t verticesDespues = 0;
    std::size_t carasAntes = 0;
    std::size_t carasDespues = 0;

    for (const auto& [rel, abs] : archivos) {
        mallas::MallaObj malla;
        if (!mallas::leerObj(abs, malla, error)) {
            return falloOperativo("read_failed", error, codigosSalida::kRecursoNoEncontrado);
        }
        std::error_code ec;
        const std::uint64_t bytesAntes = fs::file_size(abs, ec);
        const mallas::ResumenOptimizar resumen = mallas::optimizarMalla(malla, opciones);
        const bool normalesRegeneradas = opciones.recalcularNormales || opciones.suavizar;
        const bool cambio =
            normalesRegeneradas || resumen.verticesSoldados > 0 ||
            resumen.verticesSueltosQuitados > 0 || resumen.cubosQuitados > 0 ||
            resumen.carasQuitadas > 0 || resumen.carasReorientadas > 0;

        nlohmann::json item = {
            {"path", rel},
            {"changed", cambio},
            {"before", mallas::estadisticasAJson(resumen.antes)},
            {"after", mallas::estadisticasAJson(resumen.despues)},
            {"changes",
             {{"weldedVertices", resumen.verticesSoldados},
              {"looseVerticesRemoved", resumen.verticesSueltosQuitados},
              {"strayCubesRemoved", resumen.cubosQuitados},
              {"facesRemoved", resumen.carasQuitadas},
              {"facesReoriented", resumen.carasReorientadas}}},
            {"bytesBefore", bytesAntes},
        };

        if (dryRun) {
            item["written"] = false;
            item["bytesAfter"] = bytesAntes;
        } else {
            if (backup) {
                const fs::path copia = fs::path(abs.string() + ".bak");
                if (!fs::exists(copia, ec)) {
                    fs::copy_file(abs, copia, fs::copy_options::none, ec);
                    if (ec) {
                        return falloOperativo("backup_failed",
                                              "No se pudo crear el respaldo " +
                                                  copia.string() + ": " + ec.message(),
                                              codigosSalida::kFalloEscritura);
                    }
                    item["backup"] = rel + ".bak";
                }
            }
            if (!mallas::escribirObj(abs, malla, error)) {
                return falloOperativo("write_failed", error, codigosSalida::kFalloEscritura);
            }
            item["written"] = true;
            item["bytesAfter"] = static_cast<std::uint64_t>(fs::file_size(abs, ec));
        }
        if (cambio) ++cambiados;
        verticesAntes += resumen.antes.posiciones;
        verticesDespues += resumen.despues.posiciones;
        carasAntes += resumen.antes.caras;
        carasDespues += resumen.despues.caras;
        informe.push_back(std::move(item));
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"dryRun", dryRun},
        {"count", archivos.size()},
        {"changed", cambiados},
        {"files", std::move(informe)},
        {"totals",
         {{"verticesBefore", verticesAntes},
          {"verticesAfter", verticesDespues},
          {"facesBefore", carasAntes},
          {"facesAfter", carasDespues}}},
    });
}

ResultadoComando assetMeshExport(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"path", true, nlohmann::json::value_t::string},
                            {"output", false, nlohmann::json::value_t::string},
                            {"overwrite", false, nlohmann::json::value_t::boolean},
                            {"optimize", false, nlohmann::json::value_t::boolean},
                            {"weld", false, nlohmann::json::value_t::boolean},
                            {"weldDistance", false, nlohmann::json::value_t::number_float},
                            {"removeLoose", false, nlohmann::json::value_t::boolean},
                            {"recalcNormals", false, nlohmann::json::value_t::boolean},
                            {"smoothAngle", false, nlohmann::json::value_t::number_float},
                            {"removeStrayCubes", false, nlohmann::json::value_t::boolean},
                            {"scale", false, nlohmann::json::value_t::number_float},
                            {"center", false, nlohmann::json::value_t::boolean}},
                           error)) {
        return falloUso("invalid_request", error);
    }

    double escala = 1.0;
    double distancia = kDistanciaSoldadura;
    double angulo = kAnguloSuavizado;
    if (!leerNumero(argumentos, "scale", 1.0, 0.000001, 1000000.0, escala, error) ||
        !leerNumero(argumentos, "weldDistance", kDistanciaSoldadura, 0.0, 1000.0, distancia,
                    error) ||
        !leerNumero(argumentos, "smoothAngle", kAnguloSuavizado, 0.0, 180.0, angulo, error)) {
        return falloUso("invalid_request", error);
    }

    std::string rel;
    fs::path abs;
    if (!prepararRutaSrc(proyecto, argumentos["path"].get<std::string>(), rel, abs, resultado,
                         true)) {
        return resultado;
    }
    if (extensionMinusculas(abs) != ".obj") {
        return falloUso("unsupported_extension",
                        "asset.mesh.export solo exporta archivos .obj (recibido " + rel + ")");
    }

    std::string salidaRel;
    fs::path salidaAbs;
    if (argumentos.contains("output")) {
        if (!prepararRutaSrc(proyecto, argumentos["output"].get<std::string>(), salidaRel,
                             salidaAbs, resultado, false)) {
            return resultado;
        }
    } else {
        const fs::path rutaRel(rel);
        const fs::path carpeta = rutaRel.parent_path();
        const std::string nombre = rutaRel.stem().string() + "_export.obj";
        salidaRel = (carpeta / nombre).generic_string();
        salidaAbs = fs::path(ProjectPaths::directorioSrc(proyecto)) / salidaRel;
    }
    if (extensionMinusculas(salidaAbs) != ".obj") {
        return falloUso("unsupported_extension", "output debe terminar en .obj");
    }
    if (salidaAbs == abs) {
        return falloUso("invalid_request",
                        "output no puede ser el mismo archivo que path: usa asset.mesh.optimize");
    }
    std::error_code ec;
    if (fs::exists(salidaAbs, ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists",
                        "Ya existe " + salidaRel + ": usa otro output u overwrite=true");
    }

    mallas::MallaObj malla;
    if (!mallas::leerObj(abs, malla, error)) {
        return falloOperativo("read_failed", error, codigosSalida::kRecursoNoEncontrado);
    }

    if (escala != 1.0) {
        for (mallas::Vec3& p : malla.posiciones) {
            p.x *= escala;
            p.y *= escala;
            p.z *= escala;
        }
    }
    if (argumentos.value("center", false) && !malla.posiciones.empty()) {
        mallas::Vec3 mn = malla.posiciones[0];
        mallas::Vec3 mx = malla.posiciones[0];
        for (const mallas::Vec3& p : malla.posiciones) {
            mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y); mn.z = std::min(mn.z, p.z);
            mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y); mx.z = std::max(mx.z, p.z);
        }
        const mallas::Vec3 centro{(mn.x + mx.x) * 0.5, (mn.y + mx.y) * 0.5,
                                  (mn.z + mx.z) * 0.5};
        for (mallas::Vec3& p : malla.posiciones) {
            p.x -= centro.x;
            p.y -= centro.y;
            p.z -= centro.z;
        }
    }

    argumentos["weldDistance"] = distancia;
    argumentos["smoothAngle"] = angulo;
    const bool optimizar = argumentos.value("optimize", false);
    mallas::OpcionesOptimizar opciones = opcionesOptimizar(argumentos, optimizar);
    opciones.quitarCubosBasura = argumentos.value("removeStrayCubes", false);
    const mallas::ResumenOptimizar resumen = mallas::optimizarMalla(malla, opciones);

    if (!mallas::escribirObj(salidaAbs, malla, error)) {
        return falloOperativo("write_failed", error, codigosSalida::kFalloEscritura);
    }
    registrarEvento("Malla exportada: " + rel + " -> " + salidaRel, proyecto);
    return ResultadoComando::exito({
        {"project", proyecto},
        {"source", rel},
        {"output", salidaRel},
        {"size", static_cast<std::uint64_t>(fs::file_size(salidaAbs, ec))},
        {"stats", mallas::estadisticasAJson(resumen.despues)},
        {"changes",
         {{"weldedVertices", resumen.verticesSoldados},
          {"looseVerticesRemoved", resumen.verticesSueltosQuitados},
          {"strayCubesRemoved", resumen.cubosQuitados},
          {"facesRemoved", resumen.carasQuitadas},
          {"facesReoriented", resumen.carasReorientadas}}},
    });
}

ResultadoComando assetThumbnail(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"path", true, nlohmann::json::value_t::string},
                            {"output", false, nlohmann::json::value_t::string},
                            {"width", false, nlohmann::json::value_t::number_unsigned},
                            {"height", false, nlohmann::json::value_t::number_unsigned},
                            {"overwrite", false, nlohmann::json::value_t::boolean},
                            {"azimuth", false, nlohmann::json::value_t::number_float},
                            {"elevation", false, nlohmann::json::value_t::number_float},
                            {"zoom", false, nlohmann::json::value_t::number_float}},
                           error)) {
        return falloUso("invalid_request", error);
    }

    int ancho = 256;
    int alto = 256;
    double azimut = 35.0;
    double elevacion = 22.0;
    double zoom = 1.0;
    if (!leerEntero(argumentos, "width", 256, 16, 2048, ancho, error) ||
        !leerEntero(argumentos, "height", 256, 16, 2048, alto, error) ||
        !leerNumero(argumentos, "azimuth", 35.0, -3600.0, 3600.0, azimut, error) ||
        !leerNumero(argumentos, "elevation", 22.0, -90.0, 90.0, elevacion, error) ||
        !leerNumero(argumentos, "zoom", 1.0, 0.05, 20.0, zoom, error)) {
        return falloUso("invalid_request", error);
    }

    std::string rel;
    fs::path abs;
    if (!prepararRutaSrc(proyecto, argumentos["path"].get<std::string>(), rel, abs, resultado,
                         true)) {
        return resultado;
    }
    if (extensionMinusculas(abs) != ".obj") {
        return falloUso("unsupported_extension",
                        "asset.thumbnail rasteriza mallas .obj (recibido " + rel + ")");
    }

    std::string salidaRel;
    fs::path salidaAbs;
    if (argumentos.contains("output")) {
        if (!prepararRutaSrc(proyecto, argumentos["output"].get<std::string>(), salidaRel,
                             salidaAbs, resultado, false)) {
            return resultado;
        }
    } else {
        salidaRel = (fs::path("Miniaturas") / (fs::path(rel).stem().string() + ".png"))
                        .generic_string();
        salidaAbs = fs::path(ProjectPaths::directorioSrc(proyecto)) / salidaRel;
    }
    if (extensionMinusculas(salidaAbs) != ".png") {
        return falloUso("unsupported_extension", "output debe terminar en .png");
    }
    std::error_code ec;
    if (fs::exists(salidaAbs, ec) && !argumentos.value("overwrite", false)) {
        return falloUso("already_exists",
                        "Ya existe " + salidaRel + ": usa otro output u overwrite=true");
    }

    recursos::ColorRgba color{0.78f, 0.81f, 0.88f, 1.0f};
    recursos::ColorRgba fondo{0.11f, 0.12f, 0.15f, 1.0f};
    if (argumentos.contains("color") && !recursos::colorDesdeJson(argumentos["color"], color)) {
        return falloUso("invalid_request", "color debe ser [r,g,b] o [r,g,b,a] (0 a 1)");
    }
    if (argumentos.contains("background") &&
        !recursos::colorDesdeJson(argumentos["background"], fondo)) {
        return falloUso("invalid_request",
                        "background debe ser [r,g,b,a] (0 a 1), un nombre de color o \"transparente\"");
    }

    mallas::MallaObj malla;
    if (!mallas::leerObj(abs, malla, error)) {
        return falloOperativo("read_failed", error, codigosSalida::kRecursoNoEncontrado);
    }

    mallas::OpcionesMiniatura opciones;
    opciones.ancho = ancho;
    opciones.alto = alto;
    opciones.color = color;
    opciones.fondo = fondo;
    opciones.azimut = azimut;
    opciones.elevacion = elevacion;
    opciones.zoom = zoom;
    if (!mallas::guardarMiniatura(malla, salidaAbs, opciones, error)) {
        return falloOperativo("render_failed", error, codigosSalida::kFalloEscritura);
    }
    return ResultadoComando::exito({
        {"project", proyecto},
        {"path", rel},
        {"output", salidaRel},
        {"width", ancho},
        {"height", alto},
        {"size", static_cast<std::uint64_t>(fs::file_size(salidaAbs, ec))},
    });
}

ResultadoComando assetOrphans(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const fs::path src = ProjectPaths::directorioSrc(proyecto);
    std::error_code ec;

    struct Asset {
        std::string rel;
        fs::path abs;
        std::string tipo;
        std::uint64_t tamano = 0;
    };
    std::vector<Asset> assets;
    std::vector<Asset> textos;
    for (auto it = fs::recursive_directory_iterator(src, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const fs::path abs = it->path();
        const TipoArchivo tipo = TiposArchivo::clasificar(abs.string());
        const std::string rel = AssetPath::normalize(fs::relative(abs, src, ec).generic_string());
        if (ec) continue;
        if (esExtensionTexto(abs) && fs::file_size(abs, ec) <= 8u * 1024u * 1024u) {
            textos.push_back({rel, abs, std::string(), 0});
        }
        if (tipo == TipoArchivo::Desconocido || tipo == TipoArchivo::Proyecto ||
            tipo == TipoArchivo::ScriptJava || tipo == TipoArchivo::ScriptCpp) {
            continue;
        }
        assets.push_back({rel, abs, TiposArchivo::nombre(tipo),
                          static_cast<std::uint64_t>(fs::file_size(abs, ec))});
    }
    std::sort(assets.begin(), assets.end(),
              [](const Asset& a, const Asset& b) { return a.rel < b.rel; });

    // Contenido en minúsculas de los archivos de texto: un asset está en uso si
    // otro archivo lo nombra.
    std::vector<std::pair<std::string, std::string>> contenidos;
    contenidos.reserve(textos.size());
    for (const Asset& t : textos) {
        std::ifstream entrada(t.abs, std::ios::binary);
        if (!entrada) continue;
        std::string contenido((std::istreambuf_iterator<char>(entrada)),
                              std::istreambuf_iterator<char>());
        contenidos.emplace_back(t.rel, minusculas(std::move(contenido)));
    }

    ContextoEscena contexto(proyecto);
    nlohmann::json huerfanos = nlohmann::json::array();
    std::size_t usados = 0;
    for (const Asset& asset : assets) {
        bool enUso =
            !objetosQueUsan(&contexto.registro(), asset.rel, asset.abs.string()).empty();
        if (!enUso) {
            const std::string relMin = minusculas(asset.rel);
            const std::string nombreMin = minusculas(asset.abs.filename().string());
            for (const auto& [archivo, contenido] : contenidos) {
                if (archivo == asset.rel) continue;
                if (contenido.find(relMin) != std::string::npos ||
                    (!nombreMin.empty() && contenido.find(nombreMin) != std::string::npos)) {
                    enUso = true;
                    break;
                }
            }
        }
        if (enUso) {
            ++usados;
        } else {
            huerfanos.push_back(
                {{"path", asset.rel}, {"type", asset.tipo}, {"size", asset.tamano}});
        }
    }

    return ResultadoComando::exito({
        {"project", proyecto},
        {"count", huerfanos.size()},
        {"used", usados},
        {"orphans", std::move(huerfanos)},
    });
}

}  // namespace funshi
