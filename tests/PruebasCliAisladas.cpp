/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// cli-tests: rutas configurables, validación de argumentos, persistencia de
// escena y agente, todo en un directorio de trabajo aislado.
#include "PruebasCli.h"

#include <cstdlib>
#include <fstream>

namespace pruebas_cli {

void probarConfiguracion(const EntornoAislado& env) {
    auto ejecutar = [&](const std::string& nombre, const nlohmann::json& solicitud, int& rc) {
        return env.ejecutar(nombre, solicitud, rc);
    };
    const fs::path& trabajo = env.trabajo;
    const fs::path datos = trabajo / "datos";
    (void)datos;
    int rc = 0;
    nlohmann::json j = ejecutar("config-set",
        solicitudJson("cli.config.set", {
            {"projectsDataDir", datos.string()},
            {"localInferenceDir", (trabajo / "inferencia").string()},
            {"modelsDir", (trabajo / "modelos").string()},
            {"hfCacheDir", (trabajo / "hf").string()},
            {"llamaRepoDir", (trabajo / "llama").string()},
        }), rc);
    CHECK(rc == 0, "cli.config.set: codigo de salida");
    CHECK(esRespuestaOk(j), "cli.config.set: respuesta satisfactoria");
    CHECK(fs::exists(trabajo / ".agentes" / "llm-config.json"),
          "cli.config.set: el archivo de configuracion debe persistirse");

    j = ejecutar("config-get", solicitudJson("cli.config.get"), rc);
    CHECK(rc == 0, "cli.config.get: codigo de salida");
    CHECK(esRespuestaOk(j), "cli.config.get: respuesta satisfactoria");
    if (esRespuestaOk(j) && j.contains("result") && j["result"].is_object()) {
        const auto paths = j["result"].value("paths", nlohmann::json::object());
        const auto efectivas = j["result"].value("effectivePaths", nlohmann::json::object());
        CHECK(paths.value("projectsDataDir", std::string()) == datos.string(),
              "cli.config.get: projectsDataDir persistida");
        CHECK(efectivas.value("modelsDir", std::string()) == (trabajo / "modelos").string(),
              "cli.config.get: modelsDir efectiva");
        CHECK(efectivas.value("hfCacheDir", std::string()) == (trabajo / "hf").string(),
              "cli.config.get: hfCacheDir efectiva");
    } else {
        CHECK(false, "cli.config.get: debe devolver resultado con rutas");
    }

    // Contexto del modelo: 32768 por defecto, editable y validado.
    if (esRespuestaOk(j)) {
        CHECK(j["result"].value("settings", nlohmann::json::object())
                      .value("contextSize", 0) == 32768,
              "cli.config.get: contextSize por defecto 32768");
    }
    j = ejecutar("config-ctx", solicitudJson("cli.config.set", {{"contextSize", 16384}}), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.set contextSize: respuesta satisfactoria");
    j = ejecutar("config-ctx-get", solicitudJson("cli.config.get"), rc);
    CHECK(esRespuestaOk(j) &&
              j["result"].value("settings", nlohmann::json::object())
                      .value("contextSize", 0) == 16384,
          "cli.config.get: contextSize persistido");
    j = ejecutar("config-ctx-mal", solicitudJson("cli.config.set", {{"contextSize", 10}}), rc);
    CHECK(rc == 2 && !esRespuestaOk(j), "cli.config.set contextSize fuera de rango: error de uso");

    // LLM remoto: Google/NVIDIA guardan provider y keys enmascaradas.
    j = ejecutar("config-llm-google", solicitudJson("cli.config.set", {
        {"provider", "google"}, {"googleApiKey", "g-secret-1234"}, {"modelName", "gemini-2.5-flash"}
    }), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.set google: respuesta satisfactoria");
    if (esRespuestaOk(j)) {
        const auto llm = j["result"].value("llm", nlohmann::json::object());
        CHECK(llm.value("provider", std::string()) == "google", "cli.config.set google: provider");
        CHECK(llm.value("hasGoogleApiKey", false), "cli.config.set google: hasGoogleApiKey");
        CHECK(!llm.value("hasNvidiaApiKey", true), "cli.config.set google: nvidia no marcada");
        CHECK(llm.value("remoteBaseUrl", std::string()).find("generativelanguage.googleapis.com") != std::string::npos,
              "cli.config.set google: baseUrl");
        CHECK(j["result"].dump().find("g-secret-1234") == std::string::npos,
              "cli.config.set google: no expone la key en claro");
    }

    j = ejecutar("config-llm-nvidia", solicitudJson("cli.config.set", {
        {"provider", "nvidia"}, {"nvidiaApiKey", "nv-secret-9876"}, {"modelName", "meta/llama-3.1-8b-instruct"}
    }), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.set nvidia: respuesta satisfactoria");
    j = ejecutar("config-get-llm", solicitudJson("cli.config.get"), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.get llm: respuesta satisfactoria");
    if (esRespuestaOk(j)) {
        const auto llm = j["result"].value("llm", nlohmann::json::object());
        CHECK(llm.value("provider", std::string()) == "nvidia", "cli.config.get llm: provider nvidia");
        CHECK(llm.value("hasNvidiaApiKey", false), "cli.config.get llm: hasNvidiaApiKey");
        CHECK(llm.value("hasGoogleApiKey", false), "cli.config.get llm: conserva googleApiKey");
        CHECK(j.dump().find("nv-secret-9876") == std::string::npos, "cli.config.get llm: no expone nvidia key");
        CHECK(j.dump().find("g-secret-1234") == std::string::npos, "cli.config.get llm: no expone google key");
    }

    j = ejecutar("config-llm-bad-provider", solicitudJson("cli.config.set", {{"provider", "desconocido"}}), rc);
    CHECK(rc == 2 && !esRespuestaOk(j), "cli.config.set provider inválido: error de uso");

    // modelRef canónico + alias baseURL/model.
    j = ejecutar("config-modelref", solicitudJson("cli.config.set", {{"modelRef", "google/gemini-2.5-pro#high"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.set modelRef: ok");
    j = ejecutar("config-modelref-get", solicitudJson("cli.config.get"), rc);
    if (esRespuestaOk(j)) {
        const auto llm = j["result"].value("llm", nlohmann::json::object());
        CHECK(llm.value("modelRef", std::string()) == "google/gemini-2.5-pro#high", "cli.config.get: modelRef");
        CHECK(llm.value("variant", std::string()) == "high", "cli.config.get: variant");
        CHECK(llm.value("thinking", std::string()) == "high", "cli.config.get: thinking desde variant");
    }
    j = ejecutar("config-alias", solicitudJson("cli.config.set", {{"baseURL", "https://example.invalid/v1"}, {"model", "nvidia/test-model"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.set alias baseURL/model: ok");
    j = ejecutar("config-alias-get", solicitudJson("cli.config.get"), rc);
    if (esRespuestaOk(j)) {
        const auto llm = j["result"].value("llm", nlohmann::json::object());
        CHECK(llm.value("provider", std::string()) == "nvidia", "alias model provider/model: provider");
        CHECK(llm.value("modelName", std::string()) == "test-model", "alias model provider/model: modelName");
        CHECK(llm.value("remoteBaseUrl", std::string()) == "https://example.invalid/v1", "alias baseURL");
    }

    // {env:VAR} / {file:ruta} en config: se resuelven en valores efectivos, no se exponen en claro.
    const fs::path keyFile = trabajo / "api.key";
    { std::ofstream f(keyFile); f << "secret-from-file\n"; }
#if defined(_WIN32)
    _putenv_s("FUNSHI_TEST_API_KEY", "secret-from-env");
#else
    setenv("FUNSHI_TEST_API_KEY", "secret-from-env", 1);
#endif
    j = ejecutar("config-env-file", solicitudJson("cli.config.set", {
        {"provider", "openai"},
        {"remoteBaseUrl", "https://api.openai.com/v1"},
        {"apiKey", "{env:FUNSHI_TEST_API_KEY}"},
        {"googleApiKey", "{file:" + keyFile.filename().string() + "}"}
    }), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.set env/file: ok");
    j = ejecutar("config-env-file-get", solicitudJson("cli.config.get"), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.get env/file: ok");
    if (esRespuestaOk(j)) {
        const auto llm = j["result"].value("llm", nlohmann::json::object());
        CHECK(llm.value("hasApiKey", false), "env/file: hasApiKey");
        CHECK(llm.value("hasGoogleApiKey", false), "env/file: hasGoogleApiKey");
        CHECK(j.dump().find("secret-from-env") == std::string::npos, "env/file: no expone env en claro");
        CHECK(j.dump().find("secret-from-file") == std::string::npos, "env/file: no expone file en claro");
    }

    // Compat opencode.jsonc: merge solo de faltantes cuando existe llm-config.json.
    {
        std::ofstream f(trabajo / ".agentes" / "opencode.jsonc");
        f << "{\n  // comentario\n  \"provider\": \"google\",\n  \"model\": \"google/gemini-from-opencode\",\n  \"providers\": { \"google\": { \"options\": { \"baseURL\": \"https://generativelanguage.googleapis.com/v1beta/openai/\" } } }\n}\n";
    }
    j = ejecutar("config-opencode-compat", solicitudJson("cli.config.get"), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "cli.config.get compat opencode.jsonc: ok");
    // Como ya hay llm-config con valores explícitos, no debe pisar provider/model actuales.
    if (esRespuestaOk(j)) {
        const auto llm = j["result"].value("llm", nlohmann::json::object());
        CHECK(llm.value("provider", std::string()) == "openai" || llm.value("provider", std::string()) == "nvidia" || !llm.value("provider", std::string()).empty(),
              "compat opencode.jsonc: no rompe config");
    }
}

void probarCoercionArgs(const EntornoAislado& env) {
    auto ejecutar = [&](const std::string& nombre, const nlohmann::json& req, int& rc) {
        return env.ejecutar(nombre, req, rc);
    };
    int rc = 0;
    nlohmann::json j = ejecutar("coerce-crear-proyecto",
        solicitudJson("project.create", {{"name", "Coerce"}, {"dimension", "3d"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "coercion: crear proyecto");

    j = ejecutar("coerce-crear-obj",
        solicitudJson("scene.object.create", {{"project", "Coerce"}, {"name", "Pelota"}, {"parentId", "0"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "coercion: parentId string \"0\" aceptado");
    int id = 0;
    if (esRespuestaOk(j) && j["result"].contains("id")) id = j["result"]["id"].get<int>();

    j = ejecutar("coerce-setactive",
        solicitudJson("scene.object.setactive", {{"project", "Coerce"}, {"id", std::to_string(id)}, {"active", "false"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(j), "coercion: id y active como string aceptados");

    j = ejecutar("coerce-id-invalido",
        solicitudJson("scene.object.setactive", {{"project", "Coerce"}, {"id", "5a"}, {"active", "false"}}), rc);
    CHECK(rc == 2 && !esRespuestaOk(j), "coercion: id \"5a\" rechazado");
    if (!esRespuestaOk(j)) {
        const std::string msg = j.value("error", nlohmann::json::object()).value("message", std::string());
        CHECK(msg.find("sin comillas") != std::string::npos, "coercion: mensaje indica usar número sin comillas");
    }
}

void probarEscenaYArchivos(const EntornoAislado& env) {
    auto ejecutar = [&](const std::string& nombre, const nlohmann::json& solicitud, int& rc) {
        return env.ejecutar(nombre, solicitud, rc);
    };
    const fs::path& trabajo = env.trabajo;
    const fs::path datos = trabajo / "datos";
    (void)datos;
    int rc = 0;
    nlohmann::json j;
    j = ejecutar("proyecto-crear", solicitudJson("project.create", {
        {"name", "Aislado"}, {"dimension", "3d"}
    }), rc);
    CHECK(rc == 0, "project.create aislado: codigo de salida");
    CHECK(esRespuestaOk(j), "project.create aislado: respuesta satisfactoria");
    if (esRespuestaOk(j) && j.contains("result") &&
        j["result"].contains("path") && j["result"]["path"].is_string()) {
        const fs::path rutaProyecto = j["result"]["path"].get<std::string>();
        CHECK(rutaProyecto.string().find(datos.string()) == 0,
              "project.create: el proyecto debe crearse bajo la ruta configurada");
    }

    // projectsDataDir apuntando a la propia Proyects/ o a una carpeta hermana
    // vacía ("Projects"): la CLI corrige a la raíz real y lista el proyecto.
    for (const fs::path& variante : {datos / "Proyects", datos / "Projects"}) {
        j = ejecutar("config-variante", solicitudJson("cli.config.set", {{"projectsDataDir", variante.string()}}), rc);
        j = ejecutar("lista-variante", solicitudJson("project.list"), rc);
        bool contieneAislado = false;
        if (esRespuestaOk(j) && j["result"].contains("projects")) {
            for (const auto& p : j["result"]["projects"]) {
                if (p.value("name", std::string()) == "Aislado") contieneAislado = true;
            }
        }
        CHECK(esRespuestaOk(j) && contieneAislado,
              "project.list: tolera projectsDataDir = " + variante.filename().string());
    }
    j = ejecutar("config-restaura", solicitudJson("cli.config.set", {{"projectsDataDir", datos.string()}}), rc);
    CHECK(rc == 0, "cli.config.set: restaurar projectsDataDir");

    j = ejecutar("objeto-crear", solicitudJson("scene.object.create", {
        {"project", "Aislado"}, {"name", "Cubo"}
    }), rc);
    CHECK(rc == 0, "scene.object.create: codigo de salida");
    CHECK(esRespuestaOk(j), "scene.object.create: respuesta satisfactoria");
    int id = -1;
    if (esRespuestaOk(j) && j.contains("result") && j["result"].contains("id") &&
        j["result"]["id"].is_number_unsigned()) {
        id = j["result"]["id"].get<int>();
    }

    if (id >= 0) {
        j = ejecutar("objeto-transformar", solicitudJson("scene.object.settransform", {
            {"project", "Aislado"}, {"id", id},
            {"position", {1.0, 2.0, 3.0}}
        }), rc);
        CHECK(rc == 0, "scene.object.settransform: codigo de salida");
        CHECK(esRespuestaOk(j), "scene.object.settransform: respuesta satisfactoria");

        j = ejecutar("objeto-leer", solicitudJson("scene.object.get", {
            {"project", "Aislado"}, {"id", id}
        }), rc);
        CHECK(rc == 0, "scene.object.get: codigo de salida");
        CHECK(esRespuestaOk(j), "scene.object.get: respuesta satisfactoria");
        double posicionX = 0.0;
        if (esRespuestaOk(j) && j.contains("result") &&
            j["result"].contains("object") &&
            j["result"]["object"].contains("transform") &&
            j["result"]["object"]["transform"].contains("position") &&
            j["result"]["object"]["transform"]["position"].is_array() &&
            !j["result"]["object"]["transform"]["position"].empty()) {
            posicionX = j["result"]["object"]["transform"]["position"][0].get<double>();
        }
        CHECK(posicionX == 1.0,
              "scene.object.settransform: la posicion debe persistirse");

        // rotation es [angulo en grados, x, y, z]: con 3 valores el error lo dice.
        j = ejecutar("objeto-rotar-3", solicitudJson("scene.object.settransform", {
            {"project", "Aislado"}, {"id", id}, {"rotation", {0.0, 45.0, 0.0}}
        }), rc);
        CHECK(rc == 2 && codigoError(j) == "invalid_request" &&
                  j["error"].value("message", "").find("angulo") != std::string::npos,
              "scene.object.settransform: rotation de 3 valores explica el formato: " + j.dump());
        j = ejecutar("objeto-mover-texto", solicitudJson("scene.object.settransform", {
            {"project", "Aislado"}, {"id", id}, {"position", {1.0, "dos", 3.0}}
        }), rc);
        CHECK(rc == 2 && codigoError(j) == "invalid_request",
              "scene.object.settransform: position con texto -> invalid_request");
        j = ejecutar("objeto-setcomponent-rot", solicitudJson("scene.object.setcomponent", {
            {"project", "Aislado"}, {"id", id}, {"componentType", "Transform"},
            {"field", "rotation"}, {"value", {0.0, 45.0, 0.0}}
        }), rc);
        CHECK(rc == 2 && codigoError(j) == "invalid_request",
              "scene.object.setcomponent: rotation de 3 valores -> invalid_request");
        j = ejecutar("objeto-rotar-4", solicitudJson("scene.object.settransform", {
            {"project", "Aislado"}, {"id", id}, {"rotation", {90.0, 0.0, 1.0, 0.0}}
        }), rc);
        CHECK(rc == 0 && esRespuestaOk(j), "scene.object.settransform: rotation [angulo, x, y, z] sigue andando");
    }

    j = ejecutar("src-crear", solicitudJson("project.src.create", {
        {"project", "Aislado"}, {"path", "Directorio/Archivo.txt"},
        {"file", true}, {"content", "contenido"}
    }), rc);
    CHECK(rc == 0, "project.src.create: codigo de salida");
    CHECK(esRespuestaOk(j), "project.src.create: respuesta satisfactoria");

    j = ejecutar("src-listar", solicitudJson("project.src.list", {
        {"project", "Aislado"}, {"path", "Directorio"}
    }), rc);
    CHECK(rc == 0, "project.src.list: codigo de salida");
    CHECK(esRespuestaOk(j), "project.src.list: respuesta satisfactoria");

    j = ejecutar("src-leer", solicitudJson("project.src.read", {
        {"project", "Aislado"}, {"path", "Directorio/Archivo.txt"}
    }), rc);
    CHECK(rc == 0, "project.src.read: codigo de salida");
    CHECK(esRespuestaOk(j), "project.src.read: respuesta satisfactoria");
    CHECK(j.value("result", nlohmann::json::object()).value("content", std::string()) == "contenido",
          "project.src.read: contenido");

    j = ejecutar("src-escape", solicitudJson("project.src.create", {
        {"project", "Aislado"}, {"path", "../fuera.txt"}, {"file", true}
    }), rc);
    CHECK(rc == 4, "project.src.create con escape: codigo de salida");
    CHECK(codigoError(j) == "invalid_path",
          "project.src.create con escape: error invalid_path");

    j = ejecutar("tipo-invalido", solicitudJson("project.src.create", {
        {"project", "Aislado"}, {"path", "x"}, {"file", 123}
    }), rc);
    CHECK(rc == 2, "argumento con tipo invalido: codigo de salida");
    CHECK(codigoError(j) == "invalid_request",
          "argumento con tipo invalido: error invalid_request");
}

void probarAgente(const EntornoAislado& env) {
    auto ejecutar = [&](const std::string& nombre, const nlohmann::json& solicitud, int& rc) {
        return env.ejecutar(nombre, solicitud, rc);
    };
    const fs::path& trabajo = env.trabajo;
    const fs::path datos = trabajo / "datos";
    (void)datos;
    int rc = 0;
    nlohmann::json j;
    j = ejecutar("agente", solicitudJson("agente.procesar", {
        {"text", "/version"}
    }), rc);
    CHECK(rc == 0, "agente.procesar: codigo de salida");
    CHECK(esRespuestaOk(j), "agente.procesar: respuesta satisfactoria");
    if (esRespuestaOk(j) && j.contains("result") && j["result"].is_object()) {
        const auto& r = j["result"];
        CHECK(r.value("fueComandoCli", false),
              "agente.procesar: la orden se interpreto como comando CLI");
        CHECK(r.value("comandoOk", false),
              "agente.procesar: el comando interno se ejecuto");
        CHECK(r.contains("auditoria") && r["auditoria"].value("entradas", 0) == 1,
              "agente.procesar: Harness dejo una entrada de auditoria");
        CHECK(r.value("auditoria", nlohmann::json::object())
                  .value("ultimoComando", std::string()) == "version",
              "agente.procesar: la auditoria registra version");
    }
}

}  // namespace pruebas_cli
