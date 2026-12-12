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
#include "Comandos/Escena/ComandosEscenas.h"

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Escena/SeleccionEscena.h"
#include "Nucleo/Registro.h"
#include "Proyectos/ResolucionProyectos.h"
#include "Validacion/ValidacionArgs.h"

#include <filesystem>
#include <string>

namespace funshi {

namespace fs = std::filesystem;

namespace {

ResultadoComando falloUso(const std::string& codigo, const std::string& mensaje, int salida) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, salida);
}

ResultadoComando falloOperacional(const std::string& codigo, const std::string& mensaje) {
    registrarErrorOperacional(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kFalloEscritura);
}

nlohmann::json escenaJson(const EscenaProyecto& e) {
    std::error_code ec;
    std::size_t objetos = 0;
    if (fs::is_directory(e.carpeta, ec)) {
        for (const auto& archivo : fs::directory_iterator(e.carpeta, ec)) {
            // ObjectN0 es la raíz de la escena, no un objeto del usuario.
            if (archivo.path().extension() == ".db" && archivo.path().stem() != "ObjectN0") ++objetos;
        }
    }
    return {{"id", e.entrada.id},
            {"name", e.entrada.nombre},
            {"initial", e.inicial},
            {"exists", fs::exists(e.bbdd, ec)},
            {"objects", objetos}};
}

// Proyecto, índice y (si se pide) la escena de args.scene.
struct Preparado {
    std::string proyecto;
    IndiceEscenas::Indice indice;
    const IndiceEscenas::Entrada* escena = nullptr;
};

bool preparar(nlohmann::json& argumentos, bool conEscena, Preparado& p, ResultadoComando& resultado) {
    if (!resolverProyectoDesdeArgs(argumentos, p.proyecto, resultado)) return false;
    std::string error;
    if (!leerIndiceEscenas(p.proyecto, p.indice, error)) {
        resultado = falloOperacional("scene_index_invalid", error);
        return false;
    }
    if (!conEscena) return true;
    if (!argumentos.contains("scene") || !argumentos["scene"].is_string() ||
        argumentos["scene"].get<std::string>().empty()) {
        resultado = falloUso("invalid_request", "args.scene (id o nombre de la escena) es requerido",
                             codigosSalida::kErrorUso);
        return false;
    }
    p.escena = buscarEscena(p.indice, argumentos["scene"].get<std::string>());
    if (p.escena == nullptr) {
        resultado = falloUso("scene_not_found",
                             "No hay una escena '" + argumentos["scene"].get<std::string>() + "' (scene.list)",
                             codigosSalida::kRecursoNoEncontrado);
        return false;
    }
    return true;
}

bool nombreRequerido(nlohmann::json& argumentos, ResultadoComando& resultado) {
    const std::vector<RequisitoArg> requisitos = {{"name", true, nlohmann::json::value_t::string}};
    std::string error;
    if (validarArgumentos(argumentos, requisitos, error)) return true;
    resultado = falloUso("invalid_request", error, codigosSalida::kErrorUso);
    return false;
}

ResultadoComando guardarIndice(const Preparado& p, const IndiceEscenas::Indice& nuevo,
                               const IndiceEscenas::Entrada& entrada) {
    std::string error;
    if (!escribirIndiceEscenas(p.proyecto, nuevo, error)) return falloOperacional("write_failed", error);
    return ResultadoComando::exito(
        {{"project", p.proyecto}, {"scene", escenaJson(escenaDe(p.proyecto, nuevo, entrada))}});
}

}  // namespace

ResultadoComando escenaListar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    Preparado p;
    ResultadoComando resultado;
    if (!preparar(argumentos, false, p, resultado)) return resultado;
    nlohmann::json escenas = nlohmann::json::array();
    for (const auto& e : p.indice.escenas) escenas.push_back(escenaJson(escenaDe(p.proyecto, p.indice, e)));
    const long long cantidad = static_cast<long long>(escenas.size());
    return ResultadoComando::exito({{"project", p.proyecto},
                                    {"initial", IndiceEscenas::inicial(p.indice).id},
                                    {"scenes", std::move(escenas)},
                                    {"count", cantidad}});
}

ResultadoComando escenaCrear(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    Preparado p;
    ResultadoComando resultado;
    if (!preparar(argumentos, false, p, resultado)) return resultado;
    if (!nombreRequerido(argumentos, resultado)) return resultado;

    IndiceEscenas::Indice nuevo = p.indice;
    IndiceEscenas::Entrada entrada;
    std::string error;
    if (!IndiceEscenas::crear(nuevo, argumentos["name"].get<std::string>(), entrada, error)) {
        return falloUso("invalid_request", error, codigosSalida::kErrorUso);
    }
    const EscenaProyecto escena = escenaDe(p.proyecto, nuevo, entrada);
    std::error_code ec;
    fs::create_directories(escena.carpeta, ec);
    if (ec) return falloOperacional("write_failed", "no se pudo crear la carpeta de la escena");
    if (!escribirIndiceEscenas(p.proyecto, nuevo, error)) return falloOperacional("write_failed", error);

    // La escena se guarda vacía para que exista en disco. El editor le agrega
    // la grilla y la cámara la primera vez que la abre, igual que a la escena
    // de un proyecto recién creado.
    {
        AmbitoEscena ambito(entrada.id);
        ContextoEscena contexto(p.proyecto);
        guardarEscena(contexto, p.proyecto);
    }
    return ResultadoComando::exito({{"project", p.proyecto}, {"scene", escenaJson(escena)}});
}

ResultadoComando escenaRenombrar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    Preparado p;
    ResultadoComando resultado;
    if (!preparar(argumentos, true, p, resultado)) return resultado;
    if (!nombreRequerido(argumentos, resultado)) return resultado;
    IndiceEscenas::Indice nuevo = p.indice;
    std::string error;
    if (!IndiceEscenas::renombrar(nuevo, p.escena->id, argumentos["name"].get<std::string>(), error)) {
        return falloUso("invalid_request", error, codigosSalida::kErrorUso);
    }
    return guardarIndice(p, nuevo, *IndiceEscenas::buscarPorId(nuevo, p.escena->id));
}

ResultadoComando escenaMarcarInicial(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    Preparado p;
    ResultadoComando resultado;
    if (!preparar(argumentos, true, p, resultado)) return resultado;
    IndiceEscenas::Indice nuevo = p.indice;
    std::string error;
    if (!IndiceEscenas::marcarInicial(nuevo, p.escena->id, error)) {
        return falloUso("invalid_request", error, codigosSalida::kErrorUso);
    }
    return guardarIndice(p, nuevo, *IndiceEscenas::buscarPorId(nuevo, p.escena->id));
}

ResultadoComando escenaBorrar(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    Preparado p;
    ResultadoComando resultado;
    if (!preparar(argumentos, true, p, resultado)) return resultado;
    const IndiceEscenas::Entrada borrada = *p.escena;
    const EscenaProyecto escena = escenaDe(p.proyecto, p.indice, borrada);
    IndiceEscenas::Indice nuevo = p.indice;
    std::string error;
    if (!IndiceEscenas::borrar(nuevo, borrada.id, error)) {
        return falloUso("invalid_request", error, codigosSalida::kErrorUso);
    }
    if (!escribirIndiceEscenas(p.proyecto, nuevo, error)) return falloOperacional("write_failed", error);
    // Primero el índice y después los archivos, como el editor: si se corta a
    // mitad queda una carpeta huérfana y no una entrada que apunta a nada.
    std::error_code ec;
    fs::remove(escena.bbdd, ec);
    fs::remove(escena.manifiesto, ec);
    fs::remove_all(escena.carpeta, ec);
    if (borrada.prefijo != IndiceEscenas::kPrefijoPrincipal) fs::remove(fs::path(escena.prefijo).parent_path(), ec);
    return ResultadoComando::exito({{"project", p.proyecto},
                                    {"deleted", {{"id", borrada.id}, {"name", borrada.nombre}}},
                                    {"initial", IndiceEscenas::inicial(nuevo).id}});
}

}  // namespace funshi
