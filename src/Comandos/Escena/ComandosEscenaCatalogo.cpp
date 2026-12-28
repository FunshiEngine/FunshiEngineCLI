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
#include "Comandos/Escena/ComandosEscenaCatalogo.h"

#include <Inspeccion/InspeccionEscena.h>
#include <Inspeccion/PropiedadesComponentes.h>
#include <Inspeccion/TextoValor.h>
#include <Objetos/GameObject.h>
#include <Objetos/Componentes/Juego2D/Animador2D.h>

#include <algorithm>
#include <cctype>

#include "Comandos/Escena/ComandosEscenaInterno.h"
#include "Escena/ContextoEscena.h"
#include "Nucleo/Registro.h"

namespace funshi {

namespace {

using MotorInspeccion::CatalogoPropiedades;
using MotorInspeccion::DefPropiedad;
using MotorInspeccion::TipoValor;

std::string minusculas(std::string texto) {
    std::transform(texto.begin(), texto.end(), texto.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return texto;
}

ResultadoComando falloUso(const std::string& codigo, const std::string& mensaje) {
    registrarErrorUso(codigo, mensaje);
    return ResultadoComando::fallo(codigo, mensaje, codigosSalida::kErrorUso);
}

// Nombres en ingles que usan otros motores y los LLM, para las enumeraciones.
std::string aliasEnumeracion(const std::string& texto) {
    const std::string t = minusculas(texto);
    if (t == "perspective") return "perspectiva";
    if (t == "orthographic" || t == "ortho") return "ortografica";
    return t;
}

// args.value -> texto del formato del motor. Una enumeracion acepta su nombre
// sin distinguir mayusculas, un alias en ingles o el indice.
bool textoDeValor(const DefPropiedad& propiedad, const nlohmann::json& valor, std::string& texto,
                  std::string& error) {
    if (propiedad.tipo == TipoValor::Enumeracion) {
        if (valor.is_number_integer()) {
            const auto i = valor.get<long long>();
            if (i >= 0 && i < static_cast<long long>(propiedad.admitidos.size())) {
                texto = propiedad.admitidos[static_cast<std::size_t>(i)];
                return true;
            }
        } else if (valor.is_string()) {
            const std::string buscado = aliasEnumeracion(valor.get<std::string>());
            for (const std::string& admitido : propiedad.admitidos) {
                if (minusculas(admitido) == buscado) {
                    texto = admitido;
                    return true;
                }
            }
            texto = valor.get<std::string>();  // el motor explica los admitidos
            return true;
        }
        error = "value tiene que ser uno de los nombres admitidos o su indice";
        return false;
    }
    if (valor.is_string()) {
        texto = valor.get<std::string>();
    } else if (valor.is_boolean()) {
        texto = valor.get<bool>() ? "true" : "false";
    } else if (valor.is_number_integer() || valor.is_number_unsigned()) {
        texto = valor.dump();
    } else if (valor.is_number_float()) {
        texto = MotorInspeccion::textoFlotante(valor.get<float>());
    } else if (valor.is_array()) {
        texto.clear();
        for (const auto& elemento : valor) {
            if (!elemento.is_number()) {
                error = "value: el vector solo admite numeros";
                return false;
            }
            if (!texto.empty()) texto += ' ';
            texto += MotorInspeccion::textoFlotante(elemento.get<float>());
        }
    } else {
        error = "value es requerido (numero, booleano, texto o vector)";
        return false;
    }
    return true;
}

std::string camposDe(const std::vector<DefPropiedad>& propiedades) {
    std::string lista;
    for (const DefPropiedad& p : propiedades) {
        if (!lista.empty()) lista += ", ";
        lista += p.nombre;
    }
    return lista;
}

// Nombre del tipo en el JSON (estable, en ingles como el resto de la API).
const char* nombreTipoJson(TipoValor tipo) {
    switch (tipo) {
        case TipoValor::Entero: return "int";
        case TipoValor::Flotante: return "float";
        case TipoValor::Booleano: return "bool";
        case TipoValor::Texto: return "string";
        case TipoValor::Vec2: return "vec2";
        case TipoValor::Vec3: return "vec3";
        case TipoValor::Vec4: return "vec4";
        case TipoValor::Enumeracion: return "enum";
    }
    return "unknown";
}

nlohmann::json esquemaDe(const std::string& tipo) {
    nlohmann::json campos = nlohmann::json::array();
    for (const DefPropiedad& p : *CatalogoPropiedades::instancia().de(tipo)) {
        nlohmann::json campo = {{"name", p.nombre},
                                {"label", p.etiqueta},
                                {"type", nombreTipoJson(p.tipo)}};
        if (!p.admitidos.empty()) campo["allowed"] = p.admitidos;
        if (p.tieneMinimo) campo["min"] = p.minimo;
        if (p.tieneMaximo) campo["max"] = p.maximo;
        if (!p.porDefecto.empty()) campo["default"] = p.porDefecto;
        campos.push_back(std::move(campo));
    }
    return {{"type", tipo}, {"fields", std::move(campos)}};
}

}  // namespace

ResultadoComando componenteEsquema(const nlohmann::json& argumentos) {
    if (argumentos.contains("type") && !argumentos["type"].is_string())
        return falloUso("invalid_request", "args.type tiene que ser texto");
    const std::string pedido = argumentos.value("type", std::string());
    nlohmann::json componentes = nlohmann::json::array();
    if (!pedido.empty()) {
        const std::string canonico = tipoEnCatalogo(pedido);
        if (canonico.empty())
            return falloUso("unsupported", "El motor no expone campos de " + pedido +
                                               " (component.schema sin type lista los tipos)");
        componentes.push_back(esquemaDe(canonico));
    } else {
        for (const std::string& tipo : CatalogoPropiedades::instancia().tipos())
            componentes.push_back(esquemaDe(tipo));
    }
    return ResultadoComando::exito({{"components", std::move(componentes)}});
}

std::string tipoEnCatalogo(const std::string& tipo) {
    const std::string buscado = minusculas(tipo);
    for (const std::string& candidato : CatalogoPropiedades::instancia().tipos()) {
        const std::string c = minusculas(candidato);
        if (c == buscado || c == buscado + "component") return candidato;
    }
    return std::string();
}

ResultadoComando asignarComponenteDesdeCatalogo(ContextoEscena& contexto,
                                                const std::string& proyecto,
                                                GameObject* objeto,
                                                const std::string& tipo,
                                                const std::string& campo,
                                                const nlohmann::json& argumentos,
                                                bool guardar) {
    const std::string canonico = tipoEnCatalogo(tipo);
    if (canonico.empty())
        return falloUso("unsupported", "Tipo de componente no soportado: " + tipo +
                                           " (component.schema lista los tipos)");
    const auto& catalogo = CatalogoPropiedades::instancia();
    const DefPropiedad* propiedad = catalogo.buscar(canonico, campo);
    if (!propiedad)
        return falloUso("invalid_request", "El componente " + canonico + " no tiene el campo '" + campo +
                                               "'. Campos: " + camposDe(*catalogo.de(canonico)));
    Component* componente = objeto->getComponentByName(canonico);
    if (!componente) {
        const std::string mensaje = "El objeto " + std::to_string(objeto->getId()) +
                                    " no tiene el componente " + canonico;
        registrarErrorOperacional("component_not_found", mensaje);
        return ResultadoComando::fallo("component_not_found", mensaje,
                                       codigosSalida::kRecursoNoEncontrado);
    }
    std::string texto, error;
    if (!textoDeValor(*propiedad, argumentos.contains("value") ? argumentos["value"] : nlohmann::json(),
                      texto, error))
        return falloUso("invalid_request", error);

    MotorInspeccion::InspeccionEscena api(&contexto.registro(), &contexto.editor());
    if (!api.asignarVariable(objeto->getId(), canonico, propiedad->nombre, texto, error))
        return falloUso("invalid_request", canonico + "." + propiedad->nombre + ": " + error);

    // Cambiar el primer fotograma de un animador pausado debe moverlo ya; en
    // cualquier caso el sprite refleja el fotograma vigente sin esperar play.
    if (canonico == "Animador2D") {
        if (propiedad->nombre == "firstFrame") {
            if (auto* animador = objeto->getComponent<Animador2D>()) animador->reiniciar();
        }
        sincronizarAnimador2D(objeto);
    }

    if (guardar) guardarEscena(contexto, proyecto);
    return ResultadoComando::exito({{"project", proyecto},
                                    {"id", objeto->getId()},
                                    {"name", objeto->inputName},
                                    {"componentType", canonico},
                                    {"field", propiedad->nombre},
                                    {"value", propiedad->leer(componente)},
                                    {"modified", true}});
}

}  // namespace funshi
