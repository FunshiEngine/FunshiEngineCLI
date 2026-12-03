/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// agente-tests: la información con la que el modelo usa los comandos —
// esquemas generados de la ayuda, firmas con tipos, proyecto por defecto,
// errores con el uso correcto y guías convertidas en llamadas reales.
#include "PruebasAgente.h"

#include "Agente/Auditoria.h"
#include "Agente/Conocimiento/BaseConocimiento.h"
#include "Agente/Conocimiento/GuiasEjecutables.h"
#include "Agente/Harness.h"
#include "Agente/Silvy.h"
#include "Agente/LLM/Bucle/AgentLoop.h"
#include "Agente/LLM/Herramientas/PerfilesHerramientas.h"
#include "Nucleo/AyudaComandos.h"
#include "Nucleo/NucleoCLI.h"

#include <Configuracion/ProjectPaths.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>

namespace pruebas_agente {

namespace {

nlohmann::ordered_json esquemaDe(const llm::ToolRegistry& reg, const std::string& nombre) {
    for (const auto& s : reg.specs()) {
        if (s.name == nombre) return nlohmann::ordered_json::parse(s.parametersSchema);
    }
    return {};
}

std::vector<std::string> claves(const nlohmann::ordered_json& esquema) {
    std::vector<std::string> v;
    for (const auto& [k, _] : esquema["properties"].items()) v.push_back(k);
    return v;
}

}  // namespace

void probarUsoDeComandos() {
    namespace con = funshi::agente::conocimiento;
    funshi::Auditoria auditoria("auditoria-comandos.log");
    auto harness = std::make_shared<funshi::Harness>(auditoria);
    auto reg = llm::crearRegistroPerfil(harness, "completo");

    // 1. Esquemas = ayuda del comando.
    const auto diag = esquemaDe(*reg, "diagnostics.list");
    CHECK(claves(diag) == (std::vector<std::string>{"project", "limit"}) &&
              diag["required"] == nlohmann::ordered_json::array({"project"}),
          "esquemas: diagnostics.list con project (log del proyecto) y limit opcional");
    const auto crear = esquemaDe(*reg, "project.create");
    CHECK(crear["required"] == nlohmann::ordered_json::array({"name"}), "esquemas: dimension opcional en project.create");
    const auto obj = esquemaDe(*reg, "scene.object.create");
    CHECK(claves(obj) == (std::vector<std::string>{"project", "name", "parentId", "position", "components"}) &&
              obj["properties"]["parentId"]["type"] == "integer" && obj["properties"]["components"]["type"] == "array",
          "esquemas: project primero, tipos de la ayuda");
    bool todasDescritas = true;
    for (const auto& s : reg->specs()) {
        if (!funshi::buscarAyudaComando(s.name)) continue;
        for (const auto& [k, v] : nlohmann::ordered_json::parse(s.parametersSchema)["properties"].items()) {
            todasDescritas = todasDescritas && v.contains("description");
        }
    }
    CHECK(todasDescritas, "esquemas: cada argumento tiene descripción");
    {
        const auto c = claves(esquemaDe(*reg, "project.src.create"));
        CHECK(c.size() >= 2 && c[c.size() - 2] == "resumen" && c.back() == "sobrescribir",
              "esquemas: se conservan resumen y sobrescribir");
    }

    // 2. Firma con tipos en el prompt del modo sin tools nativas.
    {
        auto registro = std::make_shared<GatewayGuion::Registro>();
        auto gw = std::make_shared<GatewayGuion>(
            [](const LlamadaVista&) { return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("ok")}; }, registro);
        llm::AgentLoop bucle(gw, reg, false);
        std::vector<llm::ChatMessage> h{llm::ChatMessage::user("hola")};
        bucle.run(h);
        const std::string sistema = registro->llamadas.at(0).mensajes.front().content;
        CHECK(sistema.find("scene.object.create(project*:texto, name*:texto, parentId:entero, position:[x,y,z], components:[{componentType,...}])") != std::string::npos,
              "firma: tipos y orden de la ayuda");
        CHECK(sistema.find("scene.object.settag(project*:texto, id*:entero, tag*:texto)") != std::string::npos,
              "firma: obligatorios marcados");
        CHECK(sistema.find("respondé") == std::string::npos && sistema.find("ejecutás") == std::string::npos,
              "prompt: sin voseo mezclado");
    }

    // 3. Proyecto por defecto: se completa en los comandos que lo usan.
    funshi::Solicitud alta;
    alta.comando = "project.create";
    alta.argumentos = {{"name", "Pdef"}, {"dimension", "3d"}};
    CHECK(funshi::ejecutarSolicitud(alta).respuesta.correcta, "proyecto por defecto: se crea el proyecto de prueba");
    harness->setProyectoPorDefecto("Pdef");
    CHECK(harness->ejecutarTexto("scene.list").respuesta.correcta, "proyecto por defecto: scene.list sin project");
    CHECK(harness->ejecutarTexto("project.list").respuesta.correcta, "proyecto por defecto: no toca comandos sin proyecto");
    CHECK(!harness->ejecutarTexto("scene.list", {{"project", "NoExiste"}}).respuesta.correcta,
          "proyecto por defecto: no pisa el project explícito");
    harness->setProyectoPorDefecto("");

    // 3b. "project" con la ruta o con otras mayúsculas: se corrige al nombre.
    harness->setProyectosConocidos({"Pdef"});
    CHECK(harness->ejecutarTexto("scene.list", {{"project", "/datos/FunshiEngine-DATA/Proyects/Pdef/srcPdef"}})
              .respuesta.correcta,
          "proyecto reconocido: ruta de src del proyecto");
    CHECK(harness->ejecutarTexto("scene.list", {{"project", "C:\\datos\\Proyects\\Pdef"}}).respuesta.correcta,
          "proyecto reconocido: ruta de Windows");
    CHECK(harness->ejecutarTexto("scene.list", {{"project", "pdef"}}).respuesta.correcta,
          "proyecto reconocido: otras mayúsculas");
    CHECK(funshi::Harness::proyectoReconocido("srcPdef", {"Pdef"}).empty(),
          "proyecto reconocido: un nombre suelto no se toma como carpeta src");
    CHECK(funshi::Harness::proyectoReconocido("/a/Otro/b", {"Pdef"}).empty(),
          "proyecto reconocido: ruta sin proyecto conocido");
    CHECK(!harness->ejecutarTexto("scene.list", {{"project", "NoExiste"}}).respuesta.correcta,
          "proyecto reconocido: un nombre desconocido sigue fallando");
    // Con las correcciones del agente y un proyecto activo, un nombre que no
    // existe se lleva al activo y el resultado lo avisa.
    harness->setCorreccionesDelAgente(true);
    harness->setProyectoPorDefecto("Pdef");
    {
        const auto r = harness->ejecutarTexto("scene.list", {{"project", "Space Invaders"}});
        CHECK(r.respuesta.correcta && r.respuesta.resultado.value("nota", "").find("\"Pdef\"") != std::string::npos,
              "proyecto inexistente con proyecto activo: usa el activo y lo avisa");
    }
    {
        // Un proyecto creado en el pedido pasa a ser conocido: no se redirige al activo.
        funshi::Solicitud nuevo;
        nuevo.comando = "project.create";
        nuevo.argumentos = {{"name", "PNuevoPedido"}, {"dimension", 2}};
        harness->ejecutar(nuevo);
        const auto r = harness->ejecutarTexto("scene.list", {{"project", "PNuevoPedido"}});
        CHECK(r.respuesta.correcta && r.respuesta.resultado.value("project", "") == "PNuevoPedido" &&
                  !r.respuesta.resultado.contains("nota"),
              "proyecto creado en el pedido: los comandos siguientes lo usan");
    }
    harness->setCorreccionesDelAgente(false);
    harness->setProyectoPorDefecto("");
    harness->setProyectosConocidos({});

    // 4. Error de argumentos: el resultado enseña el uso correcto.
    {
        llm::ToolContext ctx;
        const auto tool = reg->byName("ejecutar_comando");
        const auto r = tool->execute({{"comando", "scene.object.settag"}, {"argumentos", {{"project", "Pdef"}}}}, ctx);
        const std::string texto = r.render();
        CHECK(!r.ok() && texto.find("Uso correcto de scene.object.settag") != std::string::npos &&
                  texto.find("Ejemplo: {\"comando\":\"scene.object.settag\",\"argumentos\":{\"project\":") != std::string::npos,
              "errores: argumentos y ejemplo del comando (" + texto.substr(0, 120) + ")");
    }

    // Consulta al RAG sin la mención del proyecto existente.
    CHECK(funshi::Silvy::consultaParaConocimiento("crea un objeto llamado Cubo en el proyecto Demo", {"Demo"}).find("proyecto") == std::string::npos,
          "rag: sin «en el proyecto X» de un proyecto existente");
    CHECK(funshi::Silvy::consultaParaConocimiento("crea el proyecto Nuevo", {"Demo"}) == "crea el proyecto Nuevo",
          "rag: un proyecto que no existe sí queda (pedido de crear)");
    {
        const auto r = con::BaseConocimiento::global()->buscar(
            funshi::Silvy::consultaParaConocimiento("crea un objeto llamado Cubo en el proyecto Demo", {"Demo"}), 1);
        CHECK(!r.empty() && r.front().documento->id == "scene.object.create", "rag: el objeto encabeza la búsqueda");
    }
    // Llamada envuelta y "arguments" en lugar de "argumentos".
    {
        const auto sc = llm::ToolCallSanitizer::block(
            "```json\n{\"tool_call\":{\"tool\":\"ejecutar_comando\",\"arguments\":{\"comando\":\"scene.list\",\"arguments\":{\"project\":\"Pdef\"}}}}\n```");
        CHECK(sc.ok() && sc.name == "ejecutar_comando", "sanitizador: llamada envuelta en tool_call");
        llm::ToolContext ctx;
        CHECK(sc.ok() && reg->byName("ejecutar_comando")->execute(sc.args, ctx).ok(), "ejecutar_comando: acepta \"arguments\"");
    }

    // 4a. Sin "comando": el error sugiere uno por los argumentos; listas
    // escritas como texto llegan al comando como listas.
    {
        llm::ToolContext ctx;
        const auto tool = reg->byName("ejecutar_comando");
        const auto sin = tool->execute({{"argumentos", {{"componentType", "SpriteRenderer"}, {"tint", "[1,0,0,1]"}, {"id", 1}}}}, ctx);
        CHECK(!sin.ok() && sin.render().find("quizá sea scene.object.addcomponent") != std::string::npos,
              "ejecutar_comando: sin comando sugiere el que usa esos argumentos (" + sin.render() + ")");
        const auto creado = tool->execute({{"comando", "scene.object.create"}, {"argumentos", {{"project", "Pdef"}, {"name", "Texto"}}}}, ctx);
        const int id = creado.ok() ? nlohmann::json::parse(creado.text).value("id", 0) : 0;
        const auto sprite = tool->execute({{"comando", "scene.object.addcomponent"},
                                           {"argumentos", {{"project", "Pdef"}, {"id", id}, {"componentType", "SpriteRenderer"},
                                                           {"tint", "[1, 0, 0, 1]"}, {"size", "[2,1]"}}}}, ctx);
        const auto obj = tool->execute({{"comando", "scene.object.get"}, {"argumentos", {{"project", "Pdef"}, {"id", id}}}}, ctx);
        bool rojo = false;
        if (obj.ok()) {
            const auto leido = nlohmann::json::parse(obj.text);
            for (const auto& c : leido["object"]["components"]) {
                if (c.value("typeName", "") == "SpriteRenderer") rojo = c["tint"][1] == 0.0 && c["size"][0] == 2.0;
            }
        }
        CHECK(sprite.ok() && rojo, "ejecutar_comando: \"tint\":\"[1,0,0,1]\" como texto llega como lista");
    }

    {
        llm::ToolContext ctx;
        const auto tool = reg->byName("ejecutar_comando");
        const auto inventado = tool->execute({{"comando", "script.create"}, {"argumentos", {{"project", "Pdef"}}}}, ctx);
        CHECK(!inventado.ok() && inventado.render().find("project.src.create") != std::string::npos,
              "ejecutar_comando: script.create inventado orienta a project.src.create");
        const auto letra = tool->execute({{"comando", "scene.objects.list"}, {"argumentos", {{"project", "Pdef"}}}}, ctx);
        const auto typo = tool->execute({{"comando", "scene.lists"}, {"argumentos", {{"project", "Pdef"}}}}, ctx);
        CHECK(typo.ok() && typo.text.find("Corregí el comando scene.lists → scene.list") != std::string::npos && !letra.ok(),
              "ejecutar_comando: un nombre a una letra de un solo comando se corrige");
        const auto otro = tool->execute({{"comando", "scene.object.move"}, {"argumentos", {{"project", "Pdef"}}}}, ctx);
        CHECK(!otro.ok() && otro.render().find("Comandos parecidos: scene.object") != std::string::npos,
              "ejecutar_comando: un comando desconocido sugiere los parecidos (" + otro.render() + ")");
    }

    // 4b. Formatos de llamada de modelos chicos.
    {
        // Los argumentos de ejecutar_comando escritos como la llamada, y sin la última llave.
        const auto sc = llm::ToolCallSanitizer::block(
            "```tool_call\n{\"comando\":\"scene.list\",\"argumentos\":{\"project\":\"Pdef\"}\n```");
        CHECK(sc.ok() && sc.name == "ejecutar_comando" && sc.args.value("comando", "") == "scene.list" &&
                  sc.args["argumentos"].value("project", "") == "Pdef",
              "sanitizador: {\"comando\"…} sin tool → ejecutar_comando");
        // Código con comillas triples o con saltos de línea crudos dentro de la cadena.
        const auto triples = llm::ToolCallSanitizer::block(
            "```json\n{\"tool\":\"project.src.create\",\"arguments\":{\"path\":\"A.java\",\"content\": \"\"\"\n"
            "public class A {\n    String s = \"hola\";\n}\n\"\"\"}}\n```");
        CHECK(triples.ok() && triples.args.value("content", "") == "public class A {\n    String s = \"hola\";\n}\n",
              "sanitizador: contenido entre comillas triples");
        const auto crudo = llm::ToolCallSanitizer::block(
            "{\"tool\":\"project.src.create\",\"arguments\":{\"path\":\"A.java\",\"content\":\"linea 1\n\tlinea 2\"}}");
        CHECK(crudo.ok() && crudo.args.value("content", "") == "linea 1\n\tlinea 2",
              "sanitizador: saltos de línea crudos dentro de una cadena");
        // Dos llamadas en un bloque, una por línea, la primera sin cerrar.
        const auto partes = llm::PromptToolParser::llamadasSinCerco(
            "```json\n{\"tool\":\"ejecutar_comando\",\"arguments\":{\"comando\":\"a\",\"argumentos\":{\"x\":1}}\n"
            "{\"tool\":\"ejecutar_comando\",\"arguments\":{\"comando\":\"b\",\"argumentos\":{}}}\n```");
        CHECK(partes.size() == 2 && llm::ToolCallSanitizer::block(partes[0]).ok() &&
                  llm::ToolCallSanitizer::block(partes[0]).args.value("comando", "") == "a" &&
                  llm::ToolCallSanitizer::block(partes[1]).args.value("comando", "") == "b",
              "parser: varias llamadas por línea en un bloque");
        // Un JSON con objetos en líneas propias (lista de tareas) no se parte.
        const auto lista = llm::PromptToolParser::llamadasSinCerco(
            "{\"tool\":\"lanzar_subagentes\",\"arguments\":{\"tareas\":[\n{\"titulo\":\"a\"},\n{\"titulo\":\"b\"}]}}");
        CHECK(lista.size() == 1, "parser: objetos de una lista no se toman como llamadas");
        CHECK(llm::sinMarcasDeSalida("Creé el Cubo.\n\n[FIN DE LA SALIDA]\n") == "Creé el Cubo." &&
                  llm::sinMarcasDeSalida("[SALIDA DE TUS HERRAMIENTAS — x]\nListo") == "Listo",
              "respuesta: sin las marcas copiadas del mensaje de resultados");
        CHECK(llm::sinMarcasDeSalida("Creé Enemigo.java.\n\nRESULTADO DE scene.object.create:\n{\"id\":3}\n\nListo.") ==
                  "Creé Enemigo.java.\n\n\nListo.",
              "respuesta: sin el resultado copiado");
    }

    // 4c. Protección de archivos: no se reemplaza uno existente sin permiso.
    {
        harness->setCorreccionesDelAgente(true);
        const nlohmann::json crear = {{"project", "Pdef"}, {"path", "Datos/notas.txt"}, {"file", true}, {"content", "original"}};
        CHECK(harness->ejecutarTexto("project.src.create", crear).respuesta.correcta, "protección: crea un archivo nuevo");
        auto pisar = crear;
        pisar["content"] = "otro";
        const auto r = harness->ejecutarTexto("project.src.create", pisar);
        CHECK(!r.respuesta.correcta && r.respuesta.codigoError == "file_exists" &&
                  r.respuesta.mensajeError.find("sobrescribir") != std::string::npos,
              "protección: rechaza reemplazar sin sobrescribir");
        const auto leer = [] {
            std::ifstream f(std::filesystem::path(ProjectPaths::directorioSrc("Pdef")) / "Datos/notas.txt");
            return std::string(std::istreambuf_iterator<char>(f), {});
        };
        CHECK(leer().find("original") != std::string::npos, "protección: el archivo queda como estaba");
        auto agregar = crear;
        agregar["content"] = "original\n  nuevo método";
        CHECK(harness->ejecutarTexto("project.src.create", agregar).respuesta.correcta &&
                  leer().find("nuevo método") != std::string::npos,
              "protección: conservar todas las líneas y agregar no necesita sobrescribir");
        pisar["sobrescribir"] = true;
        CHECK(harness->ejecutarTexto("project.src.create", pisar).respuesta.correcta && leer().find("otro") != std::string::npos,
              "protección: con sobrescribir lo reemplaza");
        const auto malScript = harness->ejecutarTexto(
            "project.src.create", {{"project", "Pdef"}, {"path", "Scripts/Bola.java"}, {"file", true},
                                   {"content", "using UnityEngine; public class Bola : MonoBehaviour { void Update() {} }"}});
        CHECK(!malScript.respuesta.correcta && malScript.respuesta.codigoError == "invalid_script" &&
                  malScript.respuesta.mensajeError.find("public class Bola implements Comportamiento") != std::string::npos,
              "scripts: el agente no escribe un script de otro motor; el error trae la plantilla del motor");
        // "src/" delante: se quita (si no, crearía src/src/...).
        const auto conSrc = harness->ejecutarTexto(
            "project.src.create", {{"project", "Pdef"}, {"path", "src/Scripts/C.java"}, {"file", true}, {"content", "class C {}"}});
        CHECK(conSrc.respuesta.correcta && conSrc.respuesta.resultado.value("path", "") == "Scripts/C.java",
              "correcciones: ruta sin \"src/\" delante");
        const auto sinExt = harness->ejecutarTexto(
            "project.src.create", {{"project", "Pdef"}, {"path", "Scripts/Enemigo"}, {"file", true}, {"content", "class E {}"}});
        CHECK(!sinExt.respuesta.correcta && sinExt.respuesta.codigoError == "missing_extension" &&
                  sinExt.respuesta.mensajeError.find("\"Scripts/Enemigo.java\"") != std::string::npos,
              "correcciones: archivo con código sin extensión, con la ruta sugerida");
        const auto conNombre = harness->ejecutarTexto(
            "project.src.create",
            {{"project", "Pdef"}, {"path", "Scripts/"}, {"name", "E.java"}, {"file", true}, {"content", "class E {}"}});
        CHECK(conNombre.respuesta.correcta && conNombre.respuesta.resultado.value("path", "") == "Scripts/E.java",
              "correcciones: name + carpeta → ruta del archivo");
        CHECK(harness->ejecutarTexto("project.src.create",
                                     {{"project", "Pdef"}, {"path", "Scripts/D.java"}, {"file", true}, {"content", nullptr}})
                  .respuesta.correcta,
              "correcciones: un argumento en null cuenta como ausente");
        const auto boolTexto = harness->ejecutarTexto(
            "project.src.create", {{"project", "Pdef"}, {"path", "Datos/b.txt"}, {"file", "true"}, {"content", "x"}});
        CHECK(boolTexto.respuesta.correcta && boolTexto.respuesta.resultado.value("type", "") == "file",
              "correcciones: \"true\" como texto en un argumento booleano");
        harness->setProyectoPorDefecto("Pdef");
        CHECK(harness->ejecutarTexto("scene.list", {{"project", "<proyecto>"}}).respuesta.correcta,
              "correcciones: el marcador <proyecto> usa el proyecto de trabajo");
        harness->setProyectoPorDefecto("");
        harness->setCorreccionesDelAgente(false);
        pisar["content"] = "sin protección";
        pisar["sobrescribir"] = true;
        CHECK(harness->ejecutarTexto("project.src.create", pisar).respuesta.correcta,
              "protección: desactivada, sobrescribir explícito reemplaza");
    }

    // 5. Guías convertidas en llamadas y documentación de sus comandos.
    std::vector<std::string> comandos;
    const std::string g = con::guiaEjecutable(
        "1. scene.object.create {\"project\":P,\"name\":\"X\"}\n2. scene.object.addcomponent {\"project\":P,\"id\":ID,\"componentType\":\"RigidBody\"}.",
        {"scene.object.create"}, &comandos);
    CHECK(g.find("1. {\"tool\":\"scene.object.create\",\"arguments\":{\"project\":\"<proyecto>\",\"name\":\"X\"}}") != std::string::npos,
          "guías: comando con herramienta propia (" + g + ")");
    CHECK(g.find("{\"tool\":\"ejecutar_comando\",\"arguments\":{\"comando\":\"scene.object.addcomponent\",\"argumentos\":{\"project\":\"<proyecto>\",\"id\":<id>,") != std::string::npos,
          "guías: comando sin herramienta, vía ejecutar_comando, con marcadores");
    CHECK(comandos == (std::vector<std::string>{"scene.object.create", "scene.object.addcomponent"}), "guías: comandos nombrados");
    std::vector<std::string> usados;
    const auto ctxFisica = con::BaseConocimiento::global()->contextoParaPedido(
        "crea un objeto llamado Cubo en la escena y ponle física", {"scene.object.create"}, 4, &usados);
    CHECK(std::find(usados.begin(), usados.end(), "scene.object.addcomponent") != usados.end() &&
              ctxFisica.find("## scene.object.addcomponent") != std::string::npos,
          "guías: la documentación del comando de la guía entra al contexto");
}

}  // namespace pruebas_agente
