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
// diagnostics.tail: ultimas lineas del log del editor o de un registro de
// diagnosticos, sin cargar el archivo entero.
#include "Comandos/ComandosDiagnosticos.h"

#include <Configuracion/ProjectPaths.h>
#include <Configuracion/RutasLog.h>
#include <Configuracion/UbicacionMotor.h>
#include <Diagnosticos/RegistroDiagnosticos.h>

#include <algorithm>
#include <cctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"

namespace funshi {

namespace fs = std::filesystem;

namespace {

constexpr int kLineasMaximas = 1000;

ResultadoComando falloUso(const std::string& mensaje) {
    registrarErrorUso("invalid_request", mensaje);
    return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
}

std::string minusculasTexto(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool lineaCoincideFiltro(const std::string& linea, const std::string& moduloLower,
                         const std::string& contieneLower) {
    if (moduloLower.empty() && contieneLower.empty()) return true;
    const std::string lineaLower = minusculasTexto(linea);
    if (!moduloLower.empty()) {
        const std::string conCorchetes = "[" + moduloLower + "]";
        if (lineaLower.find(conCorchetes) == std::string::npos &&
            lineaLower.find(moduloLower) == std::string::npos) {
            return false;
        }
    }
    if (!contieneLower.empty() && lineaLower.find(contieneLower) == std::string::npos) {
        return false;
    }
    return true;
}

// Ultimas `cantidad` lineas que cumplen el filtro: lee hacia atras de a bloques hasta juntarlas.
// `hayMas` dice si el archivo tiene lineas coincidentes anteriores.
std::deque<std::string> ultimasLineas(const fs::path& archivo, int cantidad,
                                      const std::string& modulo, const std::string& contiene,
                                      bool& hayMas) {
    std::deque<std::string> lineas;
    hayMas = false;
    std::ifstream entrada(archivo, std::ios::binary);
    if (!entrada) return lineas;
    std::string moduloNorm = modulo;
    if (moduloNorm.size() >= 2 && moduloNorm.front() == '[' && moduloNorm.back() == ']') {
        moduloNorm = moduloNorm.substr(1, moduloNorm.size() - 2);
    }
    const std::string moduloLower = minusculasTexto(moduloNorm);
    const std::string contieneLower = minusculasTexto(contiene);

    entrada.seekg(0, std::ios::end);
    std::streamoff fin = entrada.tellg();
    std::string resto;  // pedazo de linea que empieza antes del bloque leido
    constexpr std::streamoff kBloque = 64 * 1024;
    bool primerBloque = true;
    while (fin > 0 && static_cast<int>(lineas.size()) <= cantidad) {
        const std::streamoff inicio = std::max<std::streamoff>(0, fin - kBloque);
        std::string bloque(static_cast<std::size_t>(fin - inicio), '\0');
        entrada.seekg(inicio);
        entrada.read(bloque.data(), static_cast<std::streamsize>(bloque.size()));
        bloque += resto;
        // La ultima linea del archivo puede terminar en '\n': no es una vacia.
        if (primerBloque && !bloque.empty() && bloque.back() == '\n') bloque.pop_back();
        primerBloque = false;
        std::size_t finLinea = bloque.size();
        for (std::size_t i = bloque.size(); i-- > 0;) {
            if (bloque[i] != '\n') continue;
            std::string linea = bloque.substr(i + 1, finLinea - i - 1);
            while (!linea.empty() && linea.back() == '\r') linea.pop_back();
            if (lineaCoincideFiltro(linea, moduloLower, contieneLower)) {
                lineas.push_front(std::move(linea));
            }
            finLinea = i;
        }
        resto = bloque.substr(0, finLinea);
        fin = inicio;
    }
    if (fin == 0 && !resto.empty()) {
        while (!resto.empty() && resto.back() == '\r') resto.pop_back();
        if (lineaCoincideFiltro(resto, moduloLower, contieneLower)) {
            lineas.push_front(resto);
        }
    }
    while (static_cast<int>(lineas.size()) > cantidad) {
        lineas.pop_front();
        hayMas = true;
    }
    if (fin > 0) hayMas = true;
    return lineas;
}

// Log de texto mas reciente del editor (FunshiEngineGL_<fecha>.log) en las
// mismas carpetas donde lo escribe el editor.
fs::path logMasRecienteDelEditor(std::vector<std::string>& buscadas) {
    UbicacionMotor::Datos motor;
    const bool hayMotor = UbicacionMotor::leer(UbicacionMotor::archivoPorDefecto(), motor);
    std::error_code ec;
    const std::string temporal = fs::temp_directory_path(ec).string();
    buscadas = RutasLog::candidatas(hayMotor ? motor.raizDatos : ProjectPaths::directorioBase(),
                                    hayMotor ? fs::path(motor.ejecutable).parent_path().string() : "",
                                    temporal);
    fs::path elegido;
    fs::file_time_type fechaElegida{};
    for (const std::string& carpeta : buscadas) {
        for (fs::directory_iterator it(carpeta, ec), fin; !ec && it != fin; it.increment(ec)) {
            const std::string nombre = it->path().filename().string();
            if (nombre.rfind("FunshiEngineGL_", 0) != 0 || it->path().extension() != ".log") continue;
            const auto fecha = it->last_write_time(ec);
            if (!ec && (elegido.empty() || fecha > fechaElegida)) {
                elegido = it->path();
                fechaElegida = fecha;
            }
        }
        ec.clear();
    }
    return elegido;
}

}  // namespace

ResultadoComando diagnosticoUltimas(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    const std::string fuente = argumentos.value("source", std::string("engine"));
    if (argumentos.contains("lines") && !argumentos["lines"].is_number_integer())
        return falloUso("lines tiene que ser un entero entre 1 y " + std::to_string(kLineasMaximas));
    const int cantidad = argumentos.value("lines", 50);
    if (cantidad < 1 || cantidad > kLineasMaximas)
        return falloUso("lines tiene que ser un entero entre 1 y " + std::to_string(kLineasMaximas));

    fs::path archivo;
    std::string proyecto;
    nlohmann::json buscadas = nlohmann::json::array();
    if (fuente == "engine") {
        std::vector<std::string> carpetas;
        archivo = logMasRecienteDelEditor(carpetas);
        buscadas = carpetas;
    } else if (fuente == "diagnostics") {
        UbicacionMotor::Datos motor;
        const std::string raiz = UbicacionMotor::leer(UbicacionMotor::archivoPorDefecto(), motor)
                                     ? motor.raizDatos
                                     : ProjectPaths::directorioBase();
        archivo = fs::path(raiz) / "logs" / "FunshiEngineGL_diagnosticos.jsonl";
    } else if (fuente == "project") {
        ResultadoComando resultado;
        if (!argumentos.contains("project")) return falloUso("source=project necesita project");
        if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;
        archivo = RegistroDiagnosticos::archivoDeProyecto(proyecto);
    } else if (fuente == "cli") {
        archivo = RegistroDiagnosticos::archivoPorDefecto();
    } else {
        return falloUso("source tiene que ser engine, diagnostics, project o cli");
    }

    std::error_code ec;
    if (archivo.empty() || !fs::is_regular_file(archivo, ec)) {
        nlohmann::json vacio = {{"source", fuente},
                                {"file", archivo.string()},
                                {"lines", nlohmann::json::array()},
                                {"truncated", false},
                                {"exists", false}};
        if (fuente == "engine") vacio["searched"] = buscadas;
        return ResultadoComando::exito(std::move(vacio));
    }
    const std::string modulo = argumentos.value("module", std::string());
    const std::string contiene = argumentos.value("contains", std::string());
    bool hayMas = false;
    const std::deque<std::string> lineas = ultimasLineas(archivo, cantidad, modulo, contiene, hayMas);
    nlohmann::json resultado = {{"source", fuente},
                                {"file", archivo.string()},
                                {"lines", nlohmann::json(std::vector<std::string>(lineas.begin(), lineas.end()))},
                                {"count", static_cast<int>(lineas.size())},
                                {"truncated", hayMas},
                                {"exists", true}};
    if (!modulo.empty()) resultado["module"] = modulo;
    if (!contiene.empty()) resultado["contains"] = contiene;
    if (!proyecto.empty()) resultado["project"] = proyecto;
    return ResultadoComando::exito(std::move(resultado));
}

ResultadoComando logsUltimas(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    if (!argumentos.contains("source")) argumentos["source"] = "engine";
    return diagnosticoUltimas(argumentos);
}

}  // namespace funshi
