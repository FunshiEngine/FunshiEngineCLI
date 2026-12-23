/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
// cli-tests: comandos de escena por conjuntos (crear varios objetos con sus
// componentes, agregar y quitar varios componentes a varios objetos).
#include "PruebasCli.h"

#include <set>

namespace pruebas_cli {

namespace {

int contarTipo(const nlohmann::json& respuesta, const std::string& tipo)
{
    int n = 0;
    for (const auto& c : respuesta["result"]["object"].value("components", nlohmann::json::array())) {
        // Los colliders se ven con su clase (CubeCollider, EsfereCollider).
        const std::string nombre = c.value("typeName", "");
        n += nombre.size() >= tipo.size() && nombre.compare(nombre.size() - tipo.size(), tipo.size(), tipo) == 0;
    }
    return n;
}

}  // namespace

void probarLotes(const EntornoAislado& env)
{
    int rc = 0;
    const std::string P = "Lotes";
    env.ejecutar("lt-proyecto", solicitudJson("project.create", {{"name", P}, {"dimension", 2}}), rc);

    // Un objeto armado de una vez.
    const auto uno = env.ejecutar("lt-crear-uno", solicitudJson("scene.object.create", {
        {"project", P}, {"name", "Nave"}, {"position", {0, -4, 0}},
        {"components", {{{"componentType", "SpriteRenderer"}, {"tint", {0, 1, 0, 1}}, {"size", {1, 0.5}}}}}}), rc);
    const int idNave = uno["result"].value("id", 0);
    auto nave = env.ejecutar("lt-get-nave", solicitudJson("scene.object.get", {{"project", P}, {"id", idNave}}), rc);
    CHECK(rc == 0 && idNave > 0 && nave["result"]["object"]["transform"]["position"][1] == -4.0 &&
              contarTipo(nave, "SpriteRenderer") == 1,
          "scene.object.create: con position y components queda armado");

    // Varios objetos de una vez, uno con un componente inválido.
    const auto varios = env.ejecutar("lt-crear-varios", solicitudJson("scene.objects.create", {
        {"project", P},
        {"objects", {{{"name", "A1"}, {"position", {-1, 3, 0}}, {"components", {{{"componentType", "SpriteRenderer"}}}}},
                     {{"name", "A2"}, {"position", {1, 3, 0}}, {"components", {{{"componentType", "Inexistente"}}}}},
                     {{"position", {0, 0, 0}}}}}}), rc);
    const auto objs = varios["result"].value("objects", nlohmann::json::array());
    CHECK(rc == 0 && objs.size() == 3 && varios["result"].value("applied", 0) == 2 &&
              varios["result"].value("failed", 0) == 1 && objs[2].contains("error"),
          "scene.objects.create: crea los válidos e informa el que no tiene nombre");
    CHECK(objs.size() == 3 && objs[1]["components"][0].contains("error"),
          "scene.objects.create: el componente que falla queda en la entrada de su objeto");
    const int a1 = objs.size() == 3 ? objs[0].value("id", 0) : 0;
    const int a2 = objs.size() == 3 ? objs[1].value("id", 0) : 0;

    // Varios componentes a varios objetos.
    const auto agregar = env.ejecutar("lt-agregar", solicitudJson("scene.object.addcomponents", {
        {"project", P}, {"ids", {a1, a2}},
        {"components", {{{"componentType", "Collider"}, {"value", {{"tipo", "cubo"}, {"radio", 0.5}}}},
                        {{"componentType", "SpriteRenderer"}, {"size", {0.6, 0.4}}}}}}), rc);
    auto obj2 = env.ejecutar("lt-get-a2", solicitudJson("scene.object.get", {{"project", P}, {"id", a2}}), rc);
    CHECK(agregar["result"].value("applied", 0) == 4 && agregar["result"].value("failed", -1) == 0 &&
              contarTipo(obj2, "Collider") == 1 && contarTipo(obj2, "SpriteRenderer") == 1,
          "scene.object.addcomponents: los mismos componentes a varios objetos (sprite actualizado, no duplicado)");

    // Quitar varios tipos de varios objetos, con un objeto inexistente.
    const auto quitar = env.ejecutar("lt-quitar", solicitudJson("scene.object.removecomponents", {
        {"project", P}, {"ids", {a1, a2, 999}}, {"componentTypes", {"Collider", "SpriteRenderer"}}}), rc);
    obj2 = env.ejecutar("lt-get-a2-2", solicitudJson("scene.object.get", {{"project", P}, {"id", a2}}), rc);
    CHECK(quitar["result"].value("applied", 0) == 4 && quitar["result"].value("failed", 0) == 2 &&
              contarTipo(obj2, "Collider") == 0 && contarTipo(obj2, "SpriteRenderer") == 0,
          "scene.object.removecomponents: quita de todos e informa el objeto que no existe");

    // Todo falla → error.
    const auto nada = env.ejecutar("lt-nada", solicitudJson("scene.object.removecomponents", {
        {"project", P}, {"id", a2}, {"componentTypes", {"Collider"}}}), rc);
    CHECK(rc != 0 && !esRespuestaOk(nada), "scene.object.removecomponents: si nada se aplica, es un error");
    const auto sinIds = env.ejecutar("lt-sin-ids", solicitudJson("scene.object.addcomponents", {
        {"project", P}, {"components", {{{"componentType", "SpriteRenderer"}}}}}), rc);
    CHECK(rc == 2 && codigoError(sinIds) == "invalid_request", "scene.object.addcomponents: sin id ni ids -> uso");

    // Argumentos de lote en el comando individual: se atienden como lote.
    const auto cruzado = env.ejecutar("lt-cruzado", solicitudJson("scene.object.create", {
        {"project", P}, {"objects", {{{"name", "C1"}}, {{"name", "C2"}}}}}), rc);
    CHECK(rc == 0 && cruzado["result"].value("applied", 0) == 2, "scene.object.create con objects: crea el lote");
    const auto cruzado2 = env.ejecutar("lt-cruzado-2", solicitudJson("scene.object.addcomponent", {
        {"project", P}, {"id", idNave}, {"components", {{{"componentType", "Collider"}}}}}), rc);
    CHECK(rc == 0 && cruzado2["result"].value("applied", 0) == 1, "scene.object.addcomponent con components: agrega el lote");

    // Nombres de objetos en ids.
    const auto porNombre = env.ejecutar("lt-por-nombre", solicitudJson("scene.object.addcomponents", {
        {"project", P}, {"ids", {"A1", "NoHay"}}, {"components", {{{"componentType", "SpriteRenderer"}}}}}), rc);
    CHECK(rc == 0 && porNombre["result"].value("applied", 0) == 1 && porNombre["result"].value("failed", 0) == 1 &&
              porNombre["result"]["results"][0].value("id", 0) == a1,
          "scene.object.addcomponents: acepta nombres de objetos en ids");

    // La ruta del script en componentType (sin extensión): es un Script.
    env.ejecutar("lt-src", solicitudJson("project.src.create", {{"project", P}, {"path", "Scripts/Nave.cpp"},
                                                              {"file", true}, {"content", "// nave\n"}}), rc);
    const auto ruta = env.ejecutar("lt-script-ruta", solicitudJson("scene.object.addcomponent", {
        {"project", P}, {"id", idNave}, {"componentType", "Scripts/Nave"}}), rc);
    CHECK(rc == 0 && ruta["result"].value("componentType", "") == "Script",
          "scene.object.addcomponent: la ruta de un script en componentType agrega el Script");

    // project.export: validaciones (la exportación real compila durante minutos).
    const auto plat = env.ejecutar("lt-export-plat", solicitudJson("project.export", {{"project", P}, {"platform", "amiga"}}), rc);
    CHECK(rc == 2 && codigoError(plat) == "invalid_request", "project.export: plataforma no disponible -> uso");
    const auto nom = env.ejecutar("lt-export-nom", solicitudJson("project.export", {{"project", P}, {"name", "../x"}}), rc);
    CHECK(rc == 2 && codigoError(nom) == "invalid_request", "project.export: nombre de carpeta inválido -> uso");
    const auto sinProy = env.ejecutar("lt-export-proy", solicitudJson("project.export", {{"project", "NoExiste"}}), rc);
    CHECK(rc == 3 && codigoError(sinProy) == "invalid_project", "project.export: proyecto inexistente");

    // command.schema: esquema legible por máquina de la ayuda de comandos.
    const auto esquemaUno = env.ejecutar("lt-esquema-uno",
                                         solicitudJson("command.schema", {{"command", "asset.mesh.info"}}), rc);
    CHECK(rc == 0 && esRespuestaOk(esquemaUno) &&
              esquemaUno["result"].value("command", "") == "asset.mesh.info" &&
              esquemaUno["result"].value("usesProject", false) == true,
          "command.schema: devuelve el esquema de un comando");
    CHECK(esquemaUno["result"]["args"].is_array() && !esquemaUno["result"]["args"].empty() &&
              esquemaUno["result"]["args"][0].value("name", "") == "path" &&
              esquemaUno["result"]["args"][0].value("required", false) == true,
          "command.schema: incluye nombre, tipo y obligatoriedad de los argumentos");
    const auto esquemaTodos = env.ejecutar("lt-esquema-todos", solicitudJson("command.schema"), rc);
    CHECK(rc == 0 && esRespuestaOk(esquemaTodos) &&
              esquemaTodos["result"].value("count", 0) > 0 &&
              esquemaTodos["result"]["commands"].is_array(),
          "command.schema: sin command devuelve todos los comandos");
    const auto esquemaNo = env.ejecutar("lt-esquema-no",
                                        solicitudJson("command.schema", {{"command", "no.existe"}}), rc);
    CHECK(rc == 2 && codigoError(esquemaNo) == "unknown_command",
          "command.schema: comando desconocido -> uso");

    // batch con session:true: la escena se carga y se guarda una sola vez.
    const auto nombresRaiz = [&](const char* etiqueta) {
        std::set<std::string> nombres;
        const auto r = env.ejecutar(etiqueta, solicitudJson("scene.objects", {{"project", P}}), rc);
        for (const auto& o : r["result"].value("root", nlohmann::json::array()))
            nombres.insert(o.value("name", ""));
        return nombres;
    };
    const auto sesion = env.ejecutar("lt-sesion", solicitudJson("batch", {
        {"project", P}, {"session", true},
        {"requests", {{{"command", "scene.object.create"}, {"args", {{"name", "S1"}}}},
                      {{"command", "scene.object.create"}, {"args", {{"name", "S2"}}}},
                      {{"command", "scene.object.findbyname"}, {"args", {{"name", "S1"}}}}}}}), rc);
    CHECK(rc == 0 && sesion["result"].value("failed", -1) == 0 &&
              sesion["result"]["session"].value("savedScenes", 0) == 1 &&
              sesion["result"]["results"][2].value("ok", false),
          "batch session: crea, consulta en memoria y guarda la escena una vez: " + sesion.dump());
    const int idS1 = sesion["result"]["results"][0]["result"].value("id", 0);
    const auto sesionMover = env.ejecutar("lt-sesion-mover", solicitudJson("batch", {
        {"project", P}, {"session", true},
        {"requests", {{{"command", "scene.object.settransform"},
                       {"args", {{"id", idS1}, {"position", {7, 8, 0}}}}},
                      {{"command", "scene.object.get"}, {"args", {{"id", idS1}}}}}}}), rc);
    CHECK(sesionMover["result"]["results"][1]["result"]["object"]["transform"]["position"][0] == 7.0,
          "batch session: el get del mismo lote ve el cambio en memoria");
    const auto s1 = env.ejecutar("lt-sesion-get", solicitudJson("scene.object.get", {{"project", P}, {"id", idS1}}), rc);
    auto raiz = nombresRaiz("lt-sesion-raiz");
    CHECK(raiz.count("S1") && raiz.count("S2") &&
              s1["result"]["object"]["transform"]["position"][0] == 7.0,
          "batch session: lo hecho en el lote queda guardado en disco");

    // Un error en sesión descarta lo no guardado; un comando fuera de la sesión
    // en el medio guarda lo anterior antes de ejecutarse.
    const auto sesionError = env.ejecutar("lt-sesion-error", solicitudJson("batch", {
        {"project", P}, {"session", true},
        {"requests", {{{"command", "scene.object.create"}, {"args", {{"name", "S3"}}}},
                      {{"command", "project.list"}},
                      {{"command", "scene.object.create"}, {"args", {{"name", "S4"}}}},
                      {{"command", "scene.object.settransform"},
                       {"args", {{"id", 999999}, {"position", {0, 0, 0}}}}},
                      {{"command", "scene.object.create"}, {"args", {{"name", "S5"}}}}}}}), rc);
    const int rcSesionError = rc;
    raiz = nombresRaiz("lt-sesion-raiz2");
    CHECK(rcSesionError != 0 && sesionError["result"].value("stopped", false) &&
              sesionError["result"]["results"].size() == 4 &&
              sesionError["result"]["session"].value("savedScenes", 0) == 1 &&
              sesionError["result"]["session"].value("discardedScenes", 0) == 1,
          "batch session: se detiene en el error y descarta la escena pendiente: " + sesionError.dump());
    CHECK(raiz.count("S3") && !raiz.count("S4") && !raiz.count("S5"),
          "batch session: S3 (antes de project.list) queda; S4 se descarta y S5 no se ejecuta");
    const auto sesionTipo = env.ejecutar("lt-sesion-tipo", solicitudJson("batch", {
        {"project", P}, {"session", "si"}, {"requests", {{{"command", "scene.objects"}}}}}), rc);
    CHECK(rc == 2 && codigoError(sesionTipo) == "invalid_request", "batch session: debe ser booleano");
}

}  // namespace pruebas_cli
