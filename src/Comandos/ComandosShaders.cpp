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
#include "Comandos/ComandosShaders.h"

#include <Assets/AssetPath.h>
#include <Configuracion/ProjectPaths.h>
#include <Rendering/Shaders/PreprocesadorShaders.h>
#include <Rendering/Shaders/ShaderSources.h>

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace funshi {

namespace {

// Los fragmentos que el motor deja incluir con #include "nombre" (los mismos
// que registra GestorShaders).
const Rendering::PreprocesadorShaders::Fragmentos& fragmentosMotor() {
    static const Rendering::PreprocesadorShaders::Fragmentos fragmentos = {
        {"iluminacion", kFragmentoIluminacion},
        {"resaltado_mascara", kFragmentoResaltadoMascara},
        {"efecto_comun", kFragmentoEfectoComun},
    };
    return fragmentos;
}

void iniciarGlslang() {
    static std::once_flag listo;
    std::call_once(listo, [] { glslang::InitializeProcess(); });
}

// Etapa por extension: .vert vertice; .frag y .glsl fragmento.
bool etapaDe(const fs::path& ruta, EShLanguage& etapa, std::string& nombre) {
    std::string ext = ruta.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (ext == ".vert") {
        etapa = EShLangVertex;
        nombre = "vertex";
        return true;
    }
    if (ext == ".frag" || ext == ".glsl") {
        etapa = EShLangFragment;
        nombre = "fragment";
        return true;
    }
    return false;
}

// Nombres de las fuentes del #line: 0 es el archivo; los fragmentos los
// anota el preprocesador como "// fragmento N: nombre".
std::map<int, std::string> nombresDeFuentes(const std::string& compuesto,
                                            const std::string& archivo) {
    std::map<int, std::string> nombres{{0, archivo}};
    static const std::regex patron(R"(// fragmento (\d+): ([\w.]+))");
    for (auto it = std::sregex_iterator(compuesto.begin(), compuesto.end(), patron);
         it != std::sregex_iterator(); ++it)
        nombres[std::stoi((*it)[1].str())] = (*it)[2].str();
    return nombres;
}

// "ERROR: 0:12: 'x' : undeclared identifier" -> {source, line, message}.
void leerLog(const std::string& log, const std::map<int, std::string>& fuentes,
             nlohmann::json& errores, nlohmann::json& avisos) {
    static const std::regex patron(R"(^(ERROR|WARNING): (?:(\d+):(\d+): )?(.*)$)");
    std::istringstream entrada(log);
    std::string linea;
    while (std::getline(entrada, linea)) {
        if (!linea.empty() && linea.back() == '\r') linea.pop_back();
        std::smatch m;
        if (!std::regex_match(linea, m, patron)) continue;
        const std::string mensaje = m[4].str();
        // glslang cierra con un resumen ("1 compilation errors..."): no es un error mas.
        if (!m[2].matched && mensaje.find("compilation errors") != std::string::npos) continue;
        nlohmann::json e = {{"message", mensaje}};
        if (m[2].matched) {
            const int fuente = std::stoi(m[2].str());
            const auto it = fuentes.find(fuente);
            e["source"] = it != fuentes.end() ? it->second : std::to_string(fuente);
            e["line"] = std::stoi(m[3].str());
        }
        (m[1].str() == "ERROR" ? errores : avisos).push_back(std::move(e));
    }
}

nlohmann::json validarArchivo(const fs::path& archivo, const std::string& relPath) {
    nlohmann::json r = {{"path", relPath}, {"errors", nlohmann::json::array()},
                        {"warnings", nlohmann::json::array()}};
    EShLanguage etapa = EShLangFragment;
    std::string nombreEtapa;
    etapaDe(archivo, etapa, nombreEtapa);
    r["stage"] = nombreEtapa;

    std::ifstream entrada(archivo, std::ios::binary);
    std::stringstream contenido;
    contenido << entrada.rdbuf();
    std::string compuesto;
    try {
        compuesto = Rendering::PreprocesadorShaders::preprocesar(contenido.str(), fragmentosMotor());
    } catch (const std::exception& e) {
        r["errors"].push_back({{"source", relPath}, {"message", e.what()}});
        r["valid"] = false;
        return r;
    }
    const auto fuentes = nombresDeFuentes(compuesto, relPath);

    iniciarGlslang();
    const TBuiltInResource* recursos = GetDefaultResources();
    const EShMessages mensajes = EShMsgDefault;
    auto shader = std::make_unique<glslang::TShader>(etapa);
    const char* texto = compuesto.c_str();
    shader->setStrings(&texto, 1);
    const bool compila = shader->parse(recursos, 330, false, mensajes);
    leerLog(shader->getInfoLog(), fuentes, r["errors"], r["warnings"]);

    bool enlaza = true;
    // Un fragmento se enlaza con el vertice de los efectos: avisa si usa
    // entradas que el vertice no da.
    if (compila && etapa == EShLangFragment) {
        glslang::TShader vertice(EShLangVertex);
        const char* textoVertice = kEfectoVertexShader;
        vertice.setStrings(&textoVertice, 1);
        if (vertice.parse(recursos, 330, false, mensajes)) {
            glslang::TProgram programa;
            programa.addShader(&vertice);
            programa.addShader(shader.get());
            enlaza = programa.link(mensajes);
            if (!enlaza) leerLog(programa.getInfoLog(), fuentes, r["errors"], r["warnings"]);
            r["linkedWith"] = "effect_vertex";
        }
    }
    if (!compila && r["errors"].empty())
        r["errors"].push_back({{"source", relPath}, {"message", shader->getInfoLog()}});
    r["valid"] = compila && enlaza;
    return r;
}

}  // namespace

ResultadoComando assetShaderValidar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string nombreProyecto;
    ResultadoComando resProy;
    if (!resolverProyectoDesdeArgs(argumentos, nombreProyecto, resProy)) return resProy;

    std::string error;
    if (!validarArgumentos(argumentos,
                           {{"path", false, nlohmann::json::value_t::string},
                            {"all", false, nlohmann::json::value_t::boolean}},
                           error)) {
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }
    const bool todos = argumentos.value("all", false);
    if (todos == argumentos.contains("path")) {
        error = "Indicá path (un shader dentro de src/) o all=true, uno de los dos";
        registrarErrorUso("invalid_request", error);
        return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
    }

    const fs::path raizSrc(ProjectPaths::directorioSrc(nombreProyecto));
    std::vector<std::pair<fs::path, std::string>> archivos;
    std::error_code ec;
    if (todos) {
        for (fs::recursive_directory_iterator it(raizSrc, ec), fin; !ec && it != fin; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            EShLanguage etapa;
            std::string nombre;
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext == ".glsl" || !etapaDe(it->path(), etapa, nombre)) continue;
            archivos.emplace_back(it->path(),
                                  AssetPath::normalize(fs::relative(it->path(), raizSrc).generic_string()));
        }
        std::sort(archivos.begin(), archivos.end(),
                  [](const auto& a, const auto& b) { return a.second < b.second; });
    } else {
        const std::string relPath = AssetPath::normalize(argumentos["path"].get<std::string>());
        const fs::path archivo = raizSrc / relPath;
        EShLanguage etapa;
        std::string nombre;
        if (!etapaDe(archivo, etapa, nombre)) {
            error = "El shader tiene que ser .frag, .vert o .glsl: " + relPath;
            registrarErrorUso("invalid_request", error);
            return ResultadoComando::fallo("invalid_request", error, codigosSalida::kErrorUso);
        }
        if (!fs::is_regular_file(archivo, ec)) {
            return ResultadoComando::fallo("not_found", "No existe el shader: " + relPath,
                                           codigosSalida::kRecursoNoEncontrado);
        }
        archivos.emplace_back(archivo, relPath);
    }

    nlohmann::json resultados = nlohmann::json::array();
    int invalidos = 0;
    for (const auto& [archivo, relPath] : archivos) {
        nlohmann::json r = validarArchivo(archivo, relPath);
        if (!r.value("valid", false)) ++invalidos;
        resultados.push_back(std::move(r));
    }
    nlohmann::json res = {{"project", nombreProyecto},
                          {"valid", invalidos == 0},
                          {"checked", resultados.size()},
                          {"invalid", invalidos},
                          {"shaders", std::move(resultados)}};
    return ResultadoComando::exito(std::move(res));
}

}  // namespace funshi
