/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Agente/LLM/Herramientas/HerramientasConocimiento.h"

#include "Agente/Conocimiento/BaseConocimiento.h"
#include "Nucleo/AyudaComandos.h"
#include "Nucleo/CatalogoComandos.h"

#include <algorithm>

namespace funshi::agente::llm {

ToolSpec BuscarComandosTool::spec() const {
    return ToolSpec{
        "buscar_comandos",
        "Busca en la documentación de los comandos del motor y en las guías paso a paso. "
        "Úsala cuando no sepas qué comando usar o con qué argumentos. Con el nombre exacto "
        "de un comando (ej. scene.object.settransform) devuelve su documentación completa.",
        R"J({"type":"object","properties":{)J"
        R"J("consulta":{"type":"string","description":"Qué quieres hacer, en palabras, o el nombre de un comando"},)J"
        R"J("max":{"type":"integer","description":"Máximo de resultados (1-8, por defecto 4)"}},)J"
        R"J("required":["consulta"]})J"};
}

ToolResult BuscarComandosTool::execute(const nlohmann::json& args, const ToolContext&) {
    const std::string consulta = args.value("consulta", std::string());
    if (consulta.empty()) return ToolResult::error("Falta 'consulta'");
    const auto base = conocimiento::BaseConocimiento::global();
    if (const auto* d = base->comando(consulta)) {
        return ToolResult::ok(conocimiento::BaseConocimiento::formatear(*d, herramientas_));
    }
    const int max = std::clamp(args.value("max", 4), 1, 8);
    const auto resultados = base->buscar(consulta, static_cast<std::size_t>(max));
    if (resultados.empty()) {
        return ToolResult::ok("Sin resultados para \"" + consulta +
                              "\". Prueba con otras palabras (ej. el objeto y la acción: "
                              "\"mover objeto\", \"agregar script\").");
    }
    std::string out;
    for (const auto& r : resultados) {
        out += conocimiento::BaseConocimiento::formatear(*r.documento, herramientas_) + "\n\n";
    }
    return ToolResult::ok(out);
}

ToolSpec EjecutarComandoTool::spec() const {
    return ToolSpec{
        "ejecutar_comando",
        "Ejecuta cualquier comando del motor por su nombre exacto (ej. scene.object.settransform, "
        "scene.object.addcomponent, project.src.list). Úsala para los comandos que no tienen "
        "herramienta propia. Los argumentos son los de la documentación (buscar_comandos).",
        R"J({"type":"object","properties":{)J"
        R"J("comando":{"type":"string","description":"Nombre exacto del comando"},)J"
        R"J("argumentos":{"type":"object","description":"Argumentos del comando, incluido project si lo requiere"}},)J"
        R"J("required":["comando"]})J"};
}

const std::set<std::string>& EjecutarComandoTool::bloqueados() {
    static const std::set<std::string> b = {
        "diagnostics.clear",   // borra el historial de diagnósticos
        "cli.config.set",      // cambia rutas y el modelo de la propia CLI
        "agente.procesar",     // recursión del agente
    };
    return b;
}

const std::set<std::string>& EjecutarComandoTool::requierenConfirmacion() {
    static const std::set<std::string> c = {"scene.object.delete", "scene.objects.delete", "script.delete", "asset.delete",
                                            "project.src.delete", "trash.empty"};
    return c;
}

std::string EjecutarComandoTool::descripcionDeBorrado(const std::string& comando, const nlohmann::json& argumentos) {
    const std::string proyecto = argumentos.value("project", harness_ ? harness_->proyectoPorDefecto() : std::string());
    const std::string enProyecto = proyecto.empty() ? std::string() : " del proyecto " + proyecto;
    const std::string ruta = argumentos.value("path", std::string());
    if (comando == "scene.object.delete") {
        const auto id = argumentos.contains("id") ? argumentos["id"].dump() : std::string("?");
        std::string nombre;
        if (harness_ && argumentos.contains("id")) {
            funshi::Solicitud ver;
            ver.comando = "scene.object.get";
            ver.argumentos = {{"id", argumentos["id"]}};
            if (!proyecto.empty()) ver.argumentos["project"] = proyecto;
            const auto r = harness_->ejecutar(ver);
            if (r.respuesta.correcta) nombre = r.respuesta.resultado.value("object", nlohmann::json::object()).value("name", "");
        }
        return "borrar el objeto " + (nombre.empty() ? "" : "«" + nombre + "» ") + "(id " + id + ") y sus hijos de la escena" +
               enProyecto;
    }
    if (comando == "scene.objects.delete") {
        if (argumentos.value("all", false)) return "borrar TODOS los objetos de la escena" + enProyecto + " (la raíz se conserva)";
        if (argumentos.contains("ids") && argumentos["ids"].is_array()) {
            return "borrar " + std::to_string(argumentos["ids"].size()) + " objeto(s) de la escena" + enProyecto + " y sus hijos";
        }
        return "borrar objetos de la escena" + enProyecto;
    }
    if (comando == "trash.empty") {
        return argumentos.contains("id") ? "borrar para siempre la entrada " + argumentos["id"].dump() + " de la papelera" + enProyecto
                                         : "vaciar la papelera" + enProyecto + " (lo borrado ya no se podrá recuperar)";
    }
    if (comando == "script.delete") return "borrar el script " + ruta + enProyecto + " y quitarlo de los objetos que lo usan";
    if (comando == "asset.delete") return "borrar el asset " + ruta + enProyecto + " y quitarlo de los objetos que lo usan";
    return "borrar " + ruta + " de src/" + enProyecto;
}

namespace {

// Distancia de edición entre dos nombres de comando.
std::size_t distanciaEdicion(const std::string& a, const std::string& b) {
    std::vector<std::size_t> fila(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) fila[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        std::size_t diag = fila[0];
        fila[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t arriba = fila[j];
            fila[j] = std::min({fila[j] + 1, fila[j - 1] + 1, diag + (a[i - 1] == b[j - 1] ? 0 : 1)});
            diag = arriba;
        }
    }
    return fila[b.size()];
}

// El único comando del catálogo a una letra del nombre ("scene.objects.addcomponent"
// → "scene.object.addcomponent"); vacío si no hay uno solo.
std::string comandoAUnaLetra(const std::string& nombre) {
    std::string encontrado;
    for (ComandoCLI c : todosLosComandos()) {
        const std::string real = textoDesdeComando(c);
        if (distanciaEdicion(nombre, real) != 1) continue;
        if (!encontrado.empty()) return {};
        encontrado = real;
    }
    return encontrado;
}

}  // namespace

ToolResult EjecutarComandoTool::execute(const nlohmann::json& args, const ToolContext& ctx) {
    std::string comando = args.value("comando", std::string());
    std::string corregido;  // nombre pedido, si se corrigió
    if (!comando.empty() && comandoDesdeTexto(comando) == ComandoCLI::Desconocido) {
        const std::string real = comandoAUnaLetra(comando);
        if (!real.empty()) {
            corregido = comando;
            comando = real;
        }
    }
    if (comando.empty()) {
        // Sugerencia por los argumentos que sí mandó: los comandos que usan
        // más de esos nombres.
        nlohmann::json dados = args;
        for (const char* clave : {"argumentos", "arguments", "args"}) {
            if (args.contains(clave) && args[clave].is_object()) dados = args[clave];
        }
        std::vector<std::pair<int, std::string>> candidatos;
        for (const auto& a : funshi::ayudaComandos()) {
            int coincidencias = 0;
            for (const auto& arg : a.argumentos) coincidencias += dados.is_object() && dados.contains(arg.nombre);
            if (coincidencias >= 2) candidatos.push_back({coincidencias, a.comando});
        }
        std::sort(candidatos.begin(), candidatos.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
        std::string msg = "Falta 'comando': ejecutar_comando necesita {\"comando\":\"nombre.exacto\",\"argumentos\":{...}}.";
        if (!candidatos.empty()) {
            msg += " Por los argumentos, quizá sea " + candidatos[0].second;
            if (candidatos.size() > 1 && candidatos[1].first == candidatos[0].first) msg += " o " + candidatos[1].second;
            msg += ".";
        }
        return ToolResult::error(msg);
    }
    if (comandoDesdeTexto(comando) == ComandoCLI::Desconocido) {
        std::string msg = "Comando desconocido: " + comando + ".";
        std::string bajo = comando;
        std::transform(bajo.begin(), bajo.end(), bajo.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (bajo.find("script") != std::string::npos || bajo.find("code") != std::string::npos ||
            bajo.find("codigo") != std::string::npos || bajo.find("file") != std::string::npos) {
            // Los inventados más comunes: el código de un script es un archivo de src/.
            msg += " El código de un script se escribe con project.src.create {\"project\":P,\"path\":\"Scripts/Nombre.cpp\","
                   "\"file\":true,\"content\":CODIGO} (o project.src.write si ya existe), y se compila con script.compile.";
        } else {
            // Los comandos más parecidos por sus palabras.
            std::string consulta = comando;
            std::replace(consulta.begin(), consulta.end(), '.', ' ');
            std::string sugeridos;
            for (const auto& r : conocimiento::BaseConocimiento::global()->buscar(consulta, 6)) {
                if (r.documento->tipo != conocimiento::Documento::Tipo::Comando) continue;
                sugeridos += (sugeridos.empty() ? "" : ", ") + r.documento->id;
            }
            if (!sugeridos.empty()) msg += " Comandos parecidos: " + sugeridos + ".";
        }
        return ToolResult::error(msg + " Usa buscar_comandos si no es ninguno de estos.");
    }
    if (bloqueados().count(comando)) {
        return ToolResult::error("El agente no puede ejecutar " + comando +
                                 " por su cuenta. Pídele al usuario que lo ejecute con /" + comando + ".");
    }
    // "argumentos" es la clave pedida; los modelos también usan las inglesas.
    nlohmann::json argumentos = nlohmann::json::object();
    for (const char* clave : {"argumentos", "arguments", "args", "parameters", "parametros"}) {
        if (args.contains(clave)) {
            argumentos = args[clave];
            break;
        }
    }
    if (argumentos.is_string()) {
        // Algunos modelos mandan el objeto como texto JSON.
        argumentos = nlohmann::json::parse(argumentos.get<std::string>(), nullptr, false);
    }
    if (!argumentos.is_object()) return ToolResult::error("'argumentos' debe ser un objeto JSON");
    if (requierenConfirmacion().count(comando)) {
        PermissionRequest pedido;
        pedido.chatId = ctx.chatId;
        pedido.tool = comando;
        pedido.category = ToolCategory::FILES;
        pedido.summary = descripcionDeBorrado(comando, argumentos);
        pedido.argsJson = argumentos.dump();
        if (!ctx.requestPermission || ctx.requestPermission(pedido) == PermissionDecision::DENY) {
            return ToolResult::error("El usuario no autorizó " + pedido.summary +
                                     ". No lo vuelvas a intentar salvo que el usuario lo pida de nuevo.");
        }
    }

    ToolResult r = executeCommand(comando, argumentos);
    if (!corregido.empty()) {
        const std::string nota = "[Corregí el comando " + corregido + " → " + comando + "; usa ese nombre.]\n";
        if (r.ok()) r.text = nota + r.text;
        else r.errorMessage = nota + r.errorMessage;
    }
    if (r.ok() && r.text.size() > kMaxResultado) {
        r.text = r.text.substr(0, kMaxResultado) +
                 "…[resultado recortado: usa un comando más específico para ver el resto]";
    }
    return r;
}

}  // namespace funshi::agente::llm
