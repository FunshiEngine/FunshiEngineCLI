/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// AgentLoop — continuidad del trabajo: decidir si una respuesta sin
// herramientas cierra el turno o el modelo se quedó a mitad de camino,
// reconocer llamadas repetidas y achicar los resultados viejos del historial.
#include "Agente/LLM/Bucle/AgentLoop.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace funshi::agente::llm::detalle {

namespace {

std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string recortado(const std::string& s) {
    const auto ini = s.find_first_not_of(" \t\r\n");
    if (ini == std::string::npos) return {};
    const auto fin = s.find_last_not_of(" \t\r\n");
    return s.substr(ini, fin - ini + 1);
}

bool esResultadoDeHerramientas(const ChatMessage& m) {
    if (m.role == "tool") return true;
    return m.role == "user" && m.content.rfind(kInicioSalida, 0) == 0;
}

}  // namespace

bool pareceAnuncio(const std::string& texto) {
    const std::string t = minusculas(recortado(texto));
    if (t.empty() || t.back() == '?') return false;
    // Solo el final importa: un resumen de lo hecho que termina en "listo" no es un anuncio.
    const std::string final = t.size() > 400 ? t.substr(t.size() - 400) : t;
    for (const char* frase : {"voy a ", "ahora voy", "a continuación", "a continuacion", "procederé", "procedere",
                              "lanzaré", "lanzare", "ahora crearé", "ahora creare", "ahora agregaré", "ahora agregare",
                              "luego crearé", "luego creare", "el siguiente paso", "siguiente paso es", "ahora haré",
                              "ahora hare", "comenzaré", "comenzare", "empezaré", "empezare", "i will now", "i'll now",
                              "next, i will", "next i will", "let me now", "now i will", "now i'll"}) {
        if (final.find(frase) != std::string::npos) return true;
    }
    return false;
}

bool pidePermisoParaSeguir(const std::string& texto) {
    const std::string t = minusculas(recortado(texto));
    if (t.empty() || t.back() != '?') return false;
    const std::string final = t.size() > 300 ? t.substr(t.size() - 300) : t;
    for (const char* frase : {"continuar", "continúe", "continue", "continúo", "continuo", "que siga", "sigo con",
                              "¿sigo", "procedo", "proceda", "seguimos", "avanzo", "lo hago", "quieres que haga",
                              "te gustaría que", "deseas que", "shall i", "should i continue", "want me to"}) {
        if (final.find(frase) != std::string::npos) return true;
    }
    return false;
}

bool dejaTrabajoPendiente(const std::string& texto) {
    const std::string t = minusculas(recortado(texto));
    if (t.empty()) return false;
    const std::string final = t.size() > 600 ? t.substr(t.size() - 600) : t;
    for (const char* frase : {"necesitamos", "necesito que", "necesitaría", "necesitaria", "hace falta", "faltan ",
                              "falta ", "no se pudo", "no pude", "una vez tengamos", "una vez que tengas",
                              "cuando tengas", "deberás", "deberas", "tendrás que", "tendras que", "puedes crear",
                              "puedes agregar"}) {
        if (final.find(frase) != std::string::npos) return true;
    }
    return false;
}

bool pareceLlamadaRota(const std::string& texto) {
    std::string compacto;
    for (char c : texto) {
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t') compacto += c;
    }
    for (const char* inicio : {"{\"comando\"", "{\"tool\"", "{\"command\""}) {
        if (compacto.find(inicio) != std::string::npos) return true;
    }
    return texto.find("```tool_call") != std::string::npos;
}

std::string sinLineasRepetidas(const std::string& texto) {
    std::string out;
    std::string anterior;
    std::size_t ini = 0;
    bool anteriorVacia = false;
    while (ini <= texto.size()) {
        auto fin = texto.find('\n', ini);
        if (fin == std::string::npos) fin = texto.size();
        const std::string linea = texto.substr(ini, fin - ini);
        const std::string clave = recortado(linea);
        const bool vacia = clave.empty();
        // Más de una línea en blanco seguida no aporta nada.
        if (vacia && anteriorVacia) {
            ini = fin + 1;
            continue;
        }
        anteriorVacia = vacia;
        // Una línea con contenido igual a la anterior es eco del modelo.
        if (clave.empty() || clave != anterior) {
            out += linea;
            if (fin < texto.size()) out += '\n';
        }
        if (!clave.empty()) anterior = clave;
        ini = fin + 1;
    }
    return out;
}

void compactarResultados(std::vector<ChatMessage>& messages, std::size_t conservar, std::size_t largoMaximo) {
    std::size_t vistos = 0;
    for (auto it = messages.rbegin(); it != messages.rend(); ++it) {
        if (!esResultadoDeHerramientas(*it)) continue;
        if (++vistos <= conservar) continue;
        std::string& c = it->content;
        if (c.size() <= largoMaximo) continue;
        if (c.find("[resultado resumido") != std::string::npos) continue;  // ya compactado
        std::size_t corte = largoMaximo * 2 / 3;
        // No partir un carácter UTF-8 a la mitad.
        while (corte > 0 && (static_cast<unsigned char>(c[corte]) & 0xC0) == 0x80) --corte;
        const std::size_t original = c.size();
        // En modo prompt el cierre del bloque sigue marcando el fin de la salida.
        const bool conMarcas = it->role == "user";
        c = c.substr(0, corte) + "\n… [resultado resumido: tenía " + std::to_string(original) +
            " caracteres; vuelve a consultarlo si lo necesitas]" + (conMarcas ? std::string("\n") + kFinSalida : "");
    }
}

std::string comandoEfectivo(const std::string& herramienta, const nlohmann::json& args) {
    if (herramienta == "ejecutar_comando" && args.is_object()) {
        for (const char* clave : {"comando", "command"}) {
            if (args.contains(clave) && args[clave].is_string()) return args[clave].get<std::string>();
        }
    }
    return herramienta;
}

std::string firmaLlamada(const std::string& herramienta, const nlohmann::json& args) {
    // nlohmann::json ordena las claves: el mismo pedido da la misma firma.
    return herramienta + " " + args.dump();
}

bool esCreacion(const std::string& comando) {
    const auto termina = [&](const char* sufijo) {
        const std::size_t n = std::strlen(sufijo);
        return comando.size() >= n && comando.compare(comando.size() - n, n, sufijo) == 0;
    };
    return termina(".create") || termina(".addcomponent") || comando == "project.src.create" || comando == "file.create";
}

}  // namespace funshi::agente::llm::detalle
