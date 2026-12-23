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
#include "Escena/ParametrosEfecto.h"

#include <Configuracion/EditorConfig.h>

#include <cstddef>

namespace funshi {

namespace {

using escena::ParametroEfecto;

struct TipoParametro {
    const char* nombre;
    std::uint8_t tipo;
    std::size_t valores;  // 0: textura (usa path)
};

constexpr TipoParametro kTipos[] = {
    {"float", ParametroEfecto::Flotante, 1}, {"vec2", ParametroEfecto::Vec2, 2},
    {"vec3", ParametroEfecto::Vec3, 3},      {"vec4", ParametroEfecto::Vec4, 4},
    {"color", ParametroEfecto::ColorRGBA, 4}, {"texture", ParametroEfecto::Textura, 0},
};

const TipoParametro* tipoPorNombre(const std::string& nombre) {
    for (const auto& t : kTipos)
        if (nombre == t.nombre) return &t;
    return nullptr;
}

const TipoParametro* tipoPorValor(std::uint8_t tipo) {
    for (const auto& t : kTipos)
        if (tipo == t.tipo) return &t;
    return nullptr;
}

}  // namespace

bool leerParametrosEfecto(const nlohmann::json& lista,
                          const std::function<std::string(const std::string&)>& resolverRuta,
                          std::vector<ParametroEfecto>& salida, std::string& error) {
    if (!lista.is_array()) {
        error = "params debe ser una lista de {name, type, value} o {name, type: \"texture\", path}";
        return false;
    }
    std::vector<ParametroEfecto> leidos;
    for (std::size_t i = 0; i < lista.size(); ++i) {
        const auto& p = lista[i];
        const std::string donde = "params[" + std::to_string(i) + "]";
        if (!p.is_object() || !p.contains("name") || !p["name"].is_string() || p["name"].get<std::string>().empty()) {
            error = donde + ": falta name (el nombre del uniform)";
            return false;
        }
        const std::string tipoTexto = p.value("type", std::string("float"));
        const TipoParametro* tipo = tipoPorNombre(tipoTexto);
        if (!tipo) {
            error = donde + ": type debe ser float, vec2, vec3, vec4, color o texture";
            return false;
        }
        ParametroEfecto parametro;
        parametro.nombre = p["name"].get<std::string>();
        parametro.tipo = tipo->tipo;
        if (tipo->valores == 0) {
            if (!p.contains("path") || !p["path"].is_string() || p["path"].get<std::string>().empty()) {
                error = donde + ": una textura necesita path";
                return false;
            }
            parametro.ruta = resolverRuta ? resolverRuta(p["path"].get<std::string>()) : p["path"].get<std::string>();
        } else {
            nlohmann::json valor = p.contains("value") ? p["value"] : nlohmann::json();
            if (valor.is_number()) valor = nlohmann::json::array({valor});
            bool valido = valor.is_array() && valor.size() == tipo->valores;
            for (std::size_t k = 0; valido && k < valor.size(); ++k) valido = valor[k].is_number();
            if (!valido) {
                error = donde + ": " + tipoTexto + " necesita value con " + std::to_string(tipo->valores) +
                        (tipo->valores == 1 ? " numero" : " numeros");
                return false;
            }
            for (std::size_t k = 0; k < tipo->valores; ++k) parametro.valor[k] = valor[k].get<float>();
        }
        leidos.push_back(std::move(parametro));
    }
    salida = std::move(leidos);
    return true;
}

nlohmann::json parametrosEfectoAJson(const std::vector<ParametroEfecto>& parametros) {
    nlohmann::json lista = nlohmann::json::array();
    for (const auto& p : parametros) {
        const TipoParametro* tipo = tipoPorValor(p.tipo);
        nlohmann::json j = {{"name", p.nombre}, {"type", tipo ? tipo->nombre : "float"}};
        if (tipo && tipo->valores == 0) {
            j["path"] = EditorConfig::relativizarRuta(p.ruta);
        } else {
            const std::size_t n = tipo ? tipo->valores : 1;
            nlohmann::json v = nlohmann::json::array();
            for (std::size_t k = 0; k < n; ++k) v.push_back(p.valor[k]);
            j["value"] = std::move(v);
        }
        lista.push_back(std::move(j));
    }
    return lista;
}

}  // namespace funshi
