/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// Continuidad del bucle: plan de trabajo, avisos para seguir (respuesta vacía,
// anuncio sin herramienta, plan pendiente), llamadas repetidas, reintentos,
// tope de rondas y compactación de resultados viejos.
#include "PruebasAgente.h"

#include "Agente/Conocimiento/BaseConocimiento.h"
#include "Agente/LLM/Bucle/AgentLoop.h"
#include "Agente/LLM/Bucle/PlanTrabajo.h"

#include <memory>
#include <string>
#include <vector>

namespace pruebas_agente {

namespace {

bool contiene(const std::string& texto, const std::string& parte) { return texto.find(parte) != std::string::npos; }

// Herramienta que cuenta cuántas veces se ejecutó.
class Contador : public llm::Tool {
public:
    explicit Contador(std::string nombre) : nombre_(std::move(nombre)) {}
    llm::ToolSpec spec() const override {
        return llm::ToolSpec{nombre_, "cuenta", R"({"type":"object","properties":{"n":{"type":"integer"}}})"};
    }
    llm::ToolResult execute(const nlohmann::json&, const llm::ToolContext&) override {
        ++veces;
        return llm::ToolResult::ok("hecho " + std::to_string(veces));
    }
    int veces = 0;

private:
    std::string nombre_;
};

// Último mensaje de rol user de una llamada (donde llegan avisos y resultados).
std::string ultimoUsuario(const LlamadaVista& v) {
    for (auto it = v.mensajes.rbegin(); it != v.mensajes.rend(); ++it) {
        if (it->role == "user") return it->content;
    }
    return {};
}

llm::LlmChunk llamada(const std::string& herramienta, const std::string& args) {
    return llm::LlmChunk::makeText("```tool_call\n{\"tool\":\"" + herramienta + "\",\"arguments\":" + args + "}\n```");
}

}  // namespace

void probarContinuidad() {
    // --- Plan de trabajo -----------------------------------------------------
    {
        llm::PlanTrabajo plan;
        plan.fijar({"Crear paletas", "  ", "- Script de la pelota"});
        CHECK(plan.pasos().size() == 2 && plan.pasos()[1].texto == "Script de la pelota" && plan.pendientes() == 2,
              "plan: fija pasos sin vacíos ni viñetas");
        CHECK(plan.marcarHecho(1) && !plan.marcarHecho(3) && plan.pendientes() == 1,
              "plan: marca por número y rechaza uno inexistente");
        CHECK(contiene(plan.texto(), "1. [x] Crear paletas") && contiene(plan.estadoCorto(), "Plan: 1/2") &&
                  contiene(plan.estadoCorto(), "Siguiente: 2. Script de la pelota"),
              "plan: texto y estado corto con el siguiente paso");
        auto compartido = std::make_shared<llm::PlanTrabajo>();
        llm::PlanTrabajoTool tool(compartido);
        const auto r1 = tool.execute({{"pasos", {"A", "B"}}}, {});
        const auto r2 = tool.execute({{"hecho", "1"}}, {});
        const auto r3 = tool.execute({{"hecho", 9}}, {});
        const auto r4 = tool.execute(nlohmann::json::object(), {});
        const auto rTexto = llm::PlanTrabajoTool(std::make_shared<llm::PlanTrabajo>())
                                .execute({{"pasos", "[\"Nave\", \"Aliens\", \"Disparos\"]"}}, {});
        CHECK(rTexto.ok() && contiene(rTexto.text, "3. [ ] Disparos"), "plan_trabajo: lista escrita como texto JSON");
        CHECK(r1.ok() && r2.ok() && contiene(r2.text, "1. [x] A") && contiene(r3.text, "No existe el paso 9") &&
                  !r4.ok(),
              "plan_trabajo: fija, marca (también \"1\"), avisa paso inexistente y exige argumentos");
    }

    // Plan fijado: "pasos" junto a "hecho" no lo reemplaza.
    {
        auto plan = std::make_shared<llm::PlanTrabajo>();
        llm::PlanTrabajoTool tool(plan);
        tool.execute({{"pasos", {"Uno", "Dos", "Tres"}}}, {});
        const auto r = tool.execute({{"pasos", {"Dos", "Tres"}}, {"hecho", 1}}, {});
        CHECK(r.ok() && plan->pasos().size() == 3 && plan->pasos()[0].hecho && contiene(r.text, "Conservé el plan"),
              "plan_trabajo: con plan fijado, pasos + hecho solo marca");
    }

    // --- Utilidades ------------------------------------------------------------
    CHECK(llm::detalle::pareceAnuncio("Creé el proyecto. Ahora voy a crear las paletas.") &&
              llm::detalle::pareceAnuncio("Listo. A continuación agregaré el script") &&
              !llm::detalle::pareceAnuncio("Creé las paletas y la pelota.") &&
              !llm::detalle::pareceAnuncio("¿Voy a crear también el marcador?") && !llm::detalle::pareceAnuncio(""),
          "anuncio: reconoce \"voy a\"/\"a continuación\" y no un resumen ni una pregunta");
    CHECK(llm::detalle::pidePermisoParaSeguir("Creé la nave. ¿Te gustaría continuar con eso?") &&
              llm::detalle::pidePermisoParaSeguir("¿Quieres que siga con los aliens?") &&
              !llm::detalle::pidePermisoParaSeguir("¿Cuál de los dos proyectos uso?"),
          "permiso: reconoce \"¿continúo?\" y no una pregunta de verdad");
    CHECK(llm::detalle::dejaTrabajoPendiente("No se pudo agregar el script. Necesitamos los scripts correctos.") &&
              !llm::detalle::dejaTrabajoPendiente("Creé la nave, los aliens y sus scripts; todo compila."),
          "pendiente: reconoce \"necesitamos…\" y no un cierre completo");
    CHECK(llm::detalle::pareceLlamadaRota("{\"comando\":\"asset.create\",\"argumentos\":{\"color\":[1,0,0,1]\"}") &&
              !llm::detalle::pareceLlamadaRota("Creé la nave."),
          "llamada rota: reconoce el comienzo de una llamada en el texto");
    CHECK(llm::detalle::sinLineasRepetidas("Hola\nHola\n\nHola\nChau") == "Hola\n\nChau",
          "repeticiones: quita las líneas iguales a la anterior");
    CHECK(llm::detalle::sinLineasRepetidas("A\n\n\n\n\nB") == "A\n\nB", "repeticiones: como mucho una línea en blanco seguida");
    CHECK(llm::detalle::esCreacion("scene.object.create") && llm::detalle::esCreacion("scene.object.addcomponent") &&
              llm::detalle::esCreacion("asset.create") && !llm::detalle::esCreacion("scene.object.settransform"),
          "repeticiones: comandos que crean");
    CHECK(llm::detalle::comandoEfectivo("ejecutar_comando", {{"comando", "scene.save"}}) == "scene.save" &&
              llm::detalle::firmaLlamada("x", {{"b", 1}, {"a", 2}}) == llm::detalle::firmaLlamada("x", {{"a", 2}, {"b", 1}}),
          "repeticiones: comando de ejecutar_comando y firma sin orden de claves");
    {
        std::vector<llm::ChatMessage> m = {llm::ChatMessage::user("pedido"),
                                           llm::ChatMessage::tool("1", std::string(2000, 'a'), "t"),
                                           llm::ChatMessage::user(std::string(llm::kInicioSalida) + std::string(2000, 'b')),
                                           llm::ChatMessage::tool("2", std::string(2000, 'c'), "t")};
        llm::detalle::compactarResultados(m, 1, 900);
        CHECK(m[0].content == "pedido" && m[1].content.size() < 900 && contiene(m[1].content, "resultado resumido") &&
                  contiene(m[2].content, llm::kFinSalida) && m[3].content.size() == 2000,
              "compactación: achica los resultados viejos y conserva los últimos");
        const std::string antes = m[1].content;
        llm::detalle::compactarResultados(m, 1, 900);
        CHECK(m[1].content == antes, "compactación: no vuelve a achicar lo ya achicado");
    }

    // --- Bucle: respuesta vacía → aviso y sigue --------------------------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                if (reg->llamadas.size() == 1) return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("  ")};
                return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Creé el objeto.")};
            },
            reg);
        llm::AgentLoop bucle(g, std::make_shared<llm::ToolRegistry>(), false, 1000);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("crea un objeto")};
        const auto r = bucle.run(msgs);
        CHECK(reg->llamadas.size() == 2 && r.text == "Creé el objeto." &&
                  contiene(ultimoUsuario(reg->llamadas[1]), "llegó vacía"),
              "bucle: respuesta vacía recibe un aviso y el turno sigue (" + r.text + ")");
    }

    // --- Bucle: anuncio sin herramienta → aviso, llama y termina ---------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto contador = std::make_shared<Contador>("contar");
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(contador);
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                switch (reg->llamadas.size()) {
                    case 1: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Ahora voy a contar.")};
                    case 2: return std::vector<llm::LlmChunk>{llamada("contar", "{}")};
                    default: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Conté una vez.")};
                }
            },
            reg);
        llm::AgentLoop bucle(g, registro, false, 1000);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("cuenta")};
        const auto r = bucle.run(msgs);
        CHECK(contador->veces == 1 && contiene(ultimoUsuario(reg->llamadas[1]), "no llamaste ninguna herramienta") &&
                  contiene(r.text, "Conté una vez."),
              "bucle: un anuncio sin herramienta recibe un aviso y el modelo la llama");
    }

    // --- Bucle: plan pendiente → no termina hasta completarlo ----------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto plan = std::make_shared<llm::PlanTrabajo>();
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(std::make_shared<llm::PlanTrabajoTool>(plan));
        registro->add(std::make_shared<Contador>("contar"));
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                switch (reg->llamadas.size()) {
                    case 1: return std::vector<llm::LlmChunk>{llamada("plan_trabajo", R"({"pasos":["uno","dos"]})")};
                    case 2: return std::vector<llm::LlmChunk>{llamada("contar", R"({"n":1})")};
                    case 3: return std::vector<llm::LlmChunk>{llamada("plan_trabajo", R"({"hecho":1})")};
                    case 4: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Terminé.")};
                    case 5: return std::vector<llm::LlmChunk>{llamada("contar", R"({"n":2})")};
                    case 6: return std::vector<llm::LlmChunk>{llamada("plan_trabajo", R"({"hecho":2})")};
                    default: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Hice los dos pasos.")};
                }
            },
            reg);
        llm::AgentLoop bucle(g, registro, false, 1000);
        bucle.setMaxIterations(20);
        bucle.setPlan(plan);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("haz dos cosas")};
        const auto r = bucle.run(msgs);
        CHECK(reg->llamadas.size() == 7 && plan->pendientes() == 0 && contiene(r.text, "Hice los dos pasos."),
              "bucle: con el plan pendiente el turno no termina (" + std::to_string(reg->llamadas.size()) + " llamadas)");
        CHECK(reg->llamadas.size() >= 5 && contiene(ultimoUsuario(reg->llamadas[4]), "2. [ ] dos"),
              "bucle: el aviso del plan lista lo que falta");
        CHECK(reg->llamadas.size() >= 3 && contiene(ultimoUsuario(reg->llamadas[2]), "Plan: 0/2 hechos"),
              "bucle: cada resultado lleva el estado del plan");
    }

    // --- Bucle: marcar un paso sin haber hecho nada --------------------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto plan = std::make_shared<llm::PlanTrabajo>();
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(std::make_shared<llm::PlanTrabajoTool>(plan));
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                switch (reg->llamadas.size()) {
                    case 1: return std::vector<llm::LlmChunk>{llamada("plan_trabajo", R"({"pasos":["uno"]})")};
                    case 2: return std::vector<llm::LlmChunk>{llamada("plan_trabajo", R"({"hecho":1})")};
                    case 3: return std::vector<llm::LlmChunk>{llamada("plan_trabajo", R"({"hecho":2})")};
                    default: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("¿Sigo?")};
                }
            },
            reg);
        llm::AgentLoop bucle(g, registro, false, 1000);
        bucle.setPlan(plan);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("haz algo")};
        bucle.run(msgs);
        CHECK(plan->pendientes() == 1 && reg->llamadas.size() >= 3 &&
                  contiene(ultimoUsuario(reg->llamadas[2]), "No marqué el paso"),
              "bucle: no deja marcar un paso si no salió bien ninguna herramienta desde la última marca");
        CHECK(reg->llamadas.size() >= 4 && contiene(ultimoUsuario(reg->llamadas[3]), "no está disponible hasta que hagas el paso"),
              "bucle: tras una marca rechazada, plan_trabajo queda en pausa hasta que otra herramienta salga bien");
    }

    // --- Bucle: llamadas repetidas ---------------------------------------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto contador = std::make_shared<Contador>("contar");
        auto creador = std::make_shared<Contador>("cosa.create");
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(contador);
        registro->add(creador);
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                switch (reg->llamadas.size()) {
                    case 1: return std::vector<llm::LlmChunk>{llamada("contar", R"({"n":1})")};
                    case 2: return std::vector<llm::LlmChunk>{llamada("contar", R"({"n":1})")};  // igual, seguida
                    case 3: return std::vector<llm::LlmChunk>{llamada("cosa.create", R"({"n":1})")};
                    case 4: return std::vector<llm::LlmChunk>{llamada("contar", R"({"n":2})")};
                    case 5: return std::vector<llm::LlmChunk>{llamada("cosa.create", R"({"n":1})")};  // crearía otra
                    default: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Listo.")};
                }
            },
            reg);
        llm::AgentLoop bucle(g, registro, false, 1000);
        bucle.setMaxIterations(10);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("cuenta")};
        bucle.run(msgs);
        CHECK(contador->veces == 2 && creador->veces == 1 &&
                  contiene(ultimoUsuario(reg->llamadas[2]), "No la ejecuté"),
              "bucle: no repite una llamada seguida ni una creación igual");
    }

    // --- Bucle: fallos de comandos distintos no se suman ----------------------
    {
        class Falla : public llm::Tool {
        public:
            llm::ToolSpec spec() const override { return {"ejecutar_comando", "falla", R"({"type":"object"})"}; }
            llm::ToolResult execute(const nlohmann::json&, const llm::ToolContext&) override {
                ++veces;
                return llm::ToolResult::error("mal");
            }
            int veces = 0;
        };
        auto falla = std::make_shared<Falla>();
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(falla);
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                const char* comandos[] = {"a.uno", "b.dos", "c.tres", "d.cuatro"};
                if (reg->llamadas.size() <= 4) {
                    return std::vector<llm::LlmChunk>{llamada("ejecutar_comando", std::string("{\"comando\":\"") +
                                                                                      comandos[reg->llamadas.size() - 1] + "\"}")};
                }
                return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("No pude.")};
            },
            reg);
        llm::AgentLoop bucle(g, registro, false, 1000);
        bucle.setMaxIterations(10);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("prueba")};
        const auto r = bucle.run(msgs);
        CHECK(falla->veces == 4 && !contiene(r.text, "Se detuvo"),
              "bucle: los fallos se cuentan por comando, no por ejecutar_comando");
    }
    {
        // Muchas llamadas iguales que fallan en una sola respuesta: tras el
        // tercer fallo el resto no se ejecuta.
        class Falla : public llm::Tool {
        public:
            llm::ToolSpec spec() const override { return {"rompe", "falla", R"({"type":"object"})"}; }
            llm::ToolResult execute(const nlohmann::json&, const llm::ToolContext&) override {
                ++veces;
                return llm::ToolResult::error("mal");
            }
            int veces = 0;
        };
        auto falla = std::make_shared<Falla>();
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(falla);
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto g = std::make_shared<GatewayGuion>(
            [](const LlamadaVista&) {
                std::vector<llm::LlmChunk> v;
                for (int i = 0; i < 10; ++i) v.push_back(llm::LlmChunk::makeToolCall("c" + std::to_string(i), "rompe", "{\"n\":" + std::to_string(i) + "}"));
                return v;
            },
            reg);
        llm::AgentLoop bucle(g, registro, true, 1000);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("prueba")};
        const auto r = bucle.run(msgs);
        CHECK(falla->veces == 3 && contiene(r.text, "Se detuvo") && reg->llamadas.size() == 1,
              "bucle: tras el corte, el resto de las llamadas de la ronda no se ejecuta (" + std::to_string(falla->veces) + ")");
    }

    // --- Bucle: llamada nativa mal formada → vuelve al modelo ----------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto contador = std::make_shared<Contador>("contar");
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(contador);
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                switch (reg->llamadas.size()) {
                    case 1: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeToolCall("c1", "contar", "esto no es json")};
                    case 2: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeToolCall("c2", "contar", "{\"n\":1}")};
                    default: return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Conté.")};
                }
            },
            reg);
        llm::AgentLoop bucle(g, registro, true, 1000);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("cuenta")};
        const auto r = bucle.run(msgs);
        CHECK(contador->veces == 1 && reg->llamadas.size() == 3 && contiene(ultimoUsuario(reg->llamadas[1]), "no se pudo leer") &&
                  r.text == "Conté.",
              "bucle: una llamada nativa mal formada vuelve al modelo y el turno sigue (" + r.text + ")");
    }

    // --- Bucle: con tools nativas, la llamada escrita como JSON en el texto ----
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto contador = std::make_shared<Contador>("contar");
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(contador);
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                if (reg->llamadas.size() == 1) {
                    return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("{\"tool\":\"contar\",\"arguments\":{\"n\":1}}")};
                }
                return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Conté.")};
            },
            reg);
        llm::AgentLoop bucle(g, registro, true, 1000);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("cuenta")};
        const auto r = bucle.run(msgs);
        CHECK(contador->veces == 1 && contiene(r.text, "Conté.") && !contiene(r.text, "\"tool\""),
              "bucle: con tools nativas, una llamada escrita como JSON en el texto se ejecuta y no queda en la respuesta (" +
                  r.text + ")");
    }

    {
        // Texto real de Phi-4-mini: bloque ```json con la llamada y sin la última llave.
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto contador = std::make_shared<Contador>("contar");
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(contador);
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                if (reg->llamadas.size() == 1) {
                    return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText(
                        "Aquí va la llamada:\n```json\n{\n  \"tool\": \"contar\",\n  \"arguments\": {\n    \"n\": 1\n  }\n```\nEsto cuenta.")};
                }
                return std::vector<llm::LlmChunk>{llm::LlmChunk::makeText("Conté.")};
            },
            reg);
        llm::AgentLoop bucle(g, registro, true, 1000);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("cuenta")};
        bucle.run(msgs);
        CHECK(contador->veces == 1, "bucle: llamada en un bloque ```json sin la última llave se ejecuta");
        CHECK(llm::detalle::pareceLlamadaRota("```json\n{\n  \"comando\": \"x\""), "llamada rota: con espacios y saltos de línea");
        const auto real = llm::ToolCallSanitizer::block(
            "\n{\n  \"comando\": \"scene.objects.create\",\n  \"argumentos\": {\n    \"project\": \"InvPhi5\",\n"
            "    \"objects\": [\n      {\n        \"name\": \"playerShip\",\n        \"components\": []\n      }\n    ]\n  }\n");
        CHECK(real.ok() && real.name == "ejecutar_comando" && real.args.value("comando", "") == "scene.objects.create",
              "sanitizador: el bloque ```json real de Phi-4-mini (sin la última llave)");
    }
    {
        // Texto real de Phi-4-mini: la llamada de ejecutar_comando con una llave de más.
        const std::string texto =
            R"({"comando":"scene.object.create","argumentos":{"project":"InvPhi","objects":[{"name":"Nave","position":[0, -4, 0],"components":[{"componentType":"SpriteRenderer","size":[3, 1]}]}]}}})";
        bool reconocida = false;
        for (const auto& b : llm::PromptToolParser::llamadasSinCerco(texto)) {
            const auto sc = llm::ToolCallSanitizer::block(b);
            reconocida = reconocida || (sc.ok() && sc.name == "ejecutar_comando" &&
                                        sc.args.value("comando", "") == "scene.object.create");
        }
        CHECK(reconocida, "sanitizador: la llamada de Phi-4-mini escrita en el texto (con una llave de más)");
    }

    // --- Bucle: error reintentable → se repite la ronda -------------------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) -> std::vector<llm::LlmChunk> {
                if (reg->llamadas.size() == 1) {
                    throw llm::LlmException(llm::LlmException::Code::TIMEOUT, "sin respuesta", true);
                }
                return {llm::LlmChunk::makeText("Respondo ahora.")};
            },
            reg);
        llm::AgentLoop bucle(g, std::make_shared<llm::ToolRegistry>(), false, 1000);
        bucle.setEsperaReintentoMs(0);
        std::vector<std::string> estados;
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("hola")};
        const auto r = bucle.run(msgs, [&](const llm::AgentEvent& e) {
            if (e.type == llm::AgentEvent::Type::Estado) estados.push_back(e.delta);
        });
        bool avisoReintento = false;
        for (const auto& e : estados) avisoReintento = avisoReintento || contiene(e, "reintento 1 de");
        CHECK(reg->llamadas.size() == 2 && r.text == "Respondo ahora." && avisoReintento,
              "bucle: un error reintentable repite la ronda (" + r.text + ")");
    }

    // --- Bucle: tope de rondas con trabajo en curso ------------------------------
    {
        auto reg = std::make_shared<GatewayGuion::Registro>();
        auto registro = std::make_shared<llm::ToolRegistry>();
        registro->add(std::make_shared<Contador>("contar"));
        auto g = std::make_shared<GatewayGuion>(
            [reg](const LlamadaVista&) {
                return std::vector<llm::LlmChunk>{llamada("contar", "{\"n\":" + std::to_string(reg->llamadas.size()) + "}")};
            },
            reg);
        llm::AgentLoop bucle(g, registro, false, 1000);
        bucle.setMaxIterations(3);
        std::vector<llm::ChatMessage> msgs = {llm::ChatMessage::user("cuenta sin parar")};
        const auto r = bucle.run(msgs);
        CHECK(reg->llamadas.size() == 3 && contiene(r.text, "máximo de 3 rondas") && contiene(r.text, "Pídeme que siga"),
              "bucle: al agotar las rondas dice dónde quedó");
    }

    // --- Conocimiento: guías de juegos ----------------------------------------
    {
        const funshi::agente::conocimiento::BaseConocimiento base;
        const auto pong = base.buscar("hazme un pong", 3);
        const auto juego = base.buscar("quiero hacer un juego 2d con sprites y puntaje", 3);
        CHECK(!pong.empty() && pong.front().documento->id == "guia.juego-pong",
              "conocimiento: \"pong\" trae la guía del Pong");
        CHECK(!juego.empty() && juego.front().documento->id == "guia.juego-2d",
              "conocimiento: un juego 2D trae la guía de juegos 2D");
        CHECK(!pong.empty() && contiene(pong.front().documento->contenido, "FUNSHI_CREAR_COMPORTAMIENTO") &&
                  contiene(pong.front().documento->contenido, "PaletaDer"),
              "conocimiento: la guía del Pong trae los scripts completos");
    }
}

}  // namespace pruebas_agente
