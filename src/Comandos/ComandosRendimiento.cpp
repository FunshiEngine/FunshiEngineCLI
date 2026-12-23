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
#include "Comandos/ComandosRendimiento.h"

#include <Configuracion/ConfigRendimiento.h>
#include <Configuracion/ProjectPaths.h>

#include <filesystem>
#include <string>
#include <vector>

#include "Comandos/ComandosComun.h"
#include "Nucleo/Registro.h"

namespace funshi {

namespace {

namespace fs = std::filesystem;

std::string rutaRendimiento(const std::string& proyecto) {
    return (fs::path(ProjectPaths::directorioMemory(proyecto)) / ConfigRendimiento::kNombreArchivo).string();
}

ResultadoComando falloUso(const std::string& mensaje) {
    registrarErrorUso("invalid_request", mensaje);
    return ResultadoComando::fallo("invalid_request", mensaje, codigosSalida::kErrorUso);
}

// Claves "grupo.clave" que conoce el motor, sacadas de la configuracion por
// defecto (sin lista escrita a mano).
std::vector<std::string> clavesConocidas() {
    std::vector<std::string> claves;
    const nlohmann::json j = ConfigRendimiento().aJson();
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!it.value().is_object()) continue;
        for (auto c = it.value().begin(); c != it.value().end(); ++c) claves.push_back(it.key() + "." + c.key());
    }
    return claves;
}

std::string listaClaves() {
    std::string out;
    for (const std::string& c : clavesConocidas()) out += (out.empty() ? "" : ", ") + c;
    return out;
}

bool esClaveConocida(const std::string& grupo, const std::string& clave) {
    const nlohmann::json j = ConfigRendimiento().aJson();
    return j.contains(grupo) && j[grupo].is_object() && j[grupo].contains(clave);
}

// Aplana values: {"fisica.hz": 50} y {"fisica": {"hz": 50}} quedan igual.
bool aplanarValores(const nlohmann::json& valores, std::vector<std::pair<std::string, nlohmann::json>>& salida,
                    std::string& error) {
    for (auto it = valores.begin(); it != valores.end(); ++it) {
        const std::string& k = it.key();
        if (it.value().is_object()) {
            for (auto c = it.value().begin(); c != it.value().end(); ++c) salida.emplace_back(k + "." + c.key(), c.value());
            continue;
        }
        if (k.find('.') == std::string::npos) {
            error = "Clave sin grupo: " + k + ". Usa grupo.clave (" + listaClaves() + ")";
            return false;
        }
        salida.emplace_back(k, it.value());
    }
    return true;
}

nlohmann::json respuesta(const std::string& proyecto, const std::string& ruta, const ConfigRendimiento& c) {
    std::error_code ec;
    return {{"project", proyecto},
            {"path", ruta},
            {"exists", fs::exists(ruta, ec)},
            {"profile", ConfigRendimiento::nombre(c.perfil)},
            {"settings", c.aJson()}};
}

}  // namespace

ResultadoComando proyectoRendimientoLeer(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const std::string ruta = rutaRendimiento(proyecto);
    ConfigRendimiento c;
    std::string aviso;
    if (!ConfigRendimiento::cargar(ruta, c, &aviso)) {
        registrarErrorOperacional("invalid_file", aviso);
        return ResultadoComando::fallo("invalid_file", aviso, codigosSalida::kFalloGeneral);
    }
    nlohmann::json salida = respuesta(proyecto, ruta, c);
    if (!aviso.empty()) salida["warning"] = aviso;
    return ResultadoComando::exito(std::move(salida));
}

ResultadoComando proyectoRendimientoEscribir(const nlohmann::json& argumentosIn) {
    nlohmann::json argumentos = argumentosIn;
    std::string proyecto;
    ResultadoComando resultado;
    if (!resolverProyectoDesdeArgs(argumentos, proyecto, resultado)) return resultado;

    const bool conPerfil = argumentos.contains("profile");
    const bool conValores = argumentos.contains("values");
    if (!conPerfil && !conValores) return falloUso("Indica profile (bajo, medio, alto, personalizado) y/o values");

    ConfigRendimiento::Perfil perfil = ConfigRendimiento::Perfil::Personalizado;
    if (conPerfil && (!argumentos["profile"].is_string() ||
                      !ConfigRendimiento::perfilDesdeNombre(argumentos["profile"].get<std::string>(), perfil)))
        return falloUso("profile debe ser bajo, medio, alto o personalizado");

    std::vector<std::pair<std::string, nlohmann::json>> valores;
    if (conValores) {
        if (!argumentos["values"].is_object() || argumentos["values"].empty())
            return falloUso("values debe ser un objeto no vacio, por ejemplo {\"fisica.hz\": 50}");
        std::string error;
        if (!aplanarValores(argumentos["values"], valores, error)) return falloUso(error);
    }

    const std::string ruta = rutaRendimiento(proyecto);
    ConfigRendimiento c;
    std::string aviso;
    if (!ConfigRendimiento::cargar(ruta, c, &aviso)) {
        // Un archivo roto no se pisa: se perderia lo que tenga.
        registrarErrorOperacional("invalid_file", aviso);
        return ResultadoComando::fallo("invalid_file", aviso + ". Corregilo o borralo antes de cambiarlo",
                                       codigosSalida::kFalloGeneral);
    }

    if (conPerfil) c.aplicarPerfil(perfil);
    // Valores pedidos que el motor tuvo que acotar a su rango: clave -> valor final.
    nlohmann::json acotados = nlohmann::json::object();
    if (!valores.empty()) {
        nlohmann::json j = c.aJson();
        for (const auto& [clave, valor] : valores) {
            const std::size_t punto = clave.find('.');
            const std::string grupo = clave.substr(0, punto);
            const std::string nombre = clave.substr(punto + 1);
            if (!esClaveConocida(grupo, nombre))
                return falloUso("Clave desconocida: " + clave + ". Las validas son: " + listaClaves());
            j[grupo][nombre] = valor;
        }
        std::string errorTipo;
        ConfigRendimiento nueva = ConfigRendimiento::desdeJson(j, &errorTipo);
        if (!errorTipo.empty()) return falloUso("Valor invalido en values: " + errorTipo);
        // Como en la ventana del editor: tocar un valor deja el perfil personalizado.
        nueva.perfil = ConfigRendimiento::Perfil::Personalizado;
        const nlohmann::json final = nueva.aJson();
        for (const auto& [clave, valor] : valores) {
            const std::size_t punto = clave.find('.');
            const nlohmann::json& quedo = final[clave.substr(0, punto)][clave.substr(punto + 1)];
            const bool igual = (valor.is_number() && quedo.is_number())
                                   ? valor.get<double>() == quedo.get<double>()
                                   : valor == quedo;
            if (!igual) acotados[clave] = quedo;
        }
        c = std::move(nueva);
    }

    std::string error;
    if (!c.guardar(ruta, &error)) {
        registrarErrorOperacional("write_failed", error);
        return ResultadoComando::fallo("write_failed", error, codigosSalida::kFalloGeneral);
    }
    nlohmann::json salida = respuesta(proyecto, ruta, c);
    salida["clamped"] = acotados;
    return ResultadoComando::exito(std::move(salida));
}

}  // namespace funshi
