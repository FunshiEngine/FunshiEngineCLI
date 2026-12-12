/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#include "Agente/Conocimiento/GuiaJuegos.h"

namespace funshi::agente::conocimiento {

const char* scriptPaletaPong() {
    return R"FUNSHI(#include "Behaviour/IScriptBehaviour.h"

#include <string>

// Paleta: sube y baja con dos teclas, sin salirse de la pantalla.
class FUNSHI_NOMBRE_CLASE : public IScriptBehaviour {
public:
    std::string teclaArriba = "W";
    std::string teclaAbajo = "S";
    float velocidad = 8.0f;
    float limite = 4.0f;

    REFLECT_INICIO(FUNSHI_NOMBRE_CLASE)
        REFLECT_CAMPO(teclaArriba)
        REFLECT_CAMPO(teclaAbajo)
        REFLECT_CAMPO(velocidad)
        REFLECT_CAMPO(limite)
    REFLECT_FIN

    void onStart(GameObject* owner) override { (void)owner; }
    void onUpdate(GameObject* owner, float deltaTime) override {
        if (!api || !servicios) return;
        float y = api->posicionY(owner);
        if (servicios->teclaSostiene(teclaArriba.c_str())) y += velocidad * deltaTime;
        if (servicios->teclaSostiene(teclaAbajo.c_str())) y -= velocidad * deltaTime;
        if (y > limite) y = limite;
        if (y < -limite) y = -limite;
        api->fijarPosicion(owner, api->posicionX(owner), y, 0.0f);
    }
    void onStop(GameObject* owner) override { (void)owner; }

    std::vector<::ReflejoScripts::DefCampo>
    camposReflejados() const override { return reflexion(); }
};

extern "C" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(
    const MotorScript::ApiScriptGameObject* api) {
    (void)api;
    return new FUNSHI_NOMBRE_CLASE();
}
)FUNSHI";
}

const char* scriptPelotaPong() {
    return R"FUNSHI(#include "Behaviour/IScriptBehaviour.h"

#include <cmath>
#include <string>

// Pelota: avanza, rebota arriba/abajo y en las paletas, y suma puntos.
class FUNSHI_NOMBRE_CLASE : public IScriptBehaviour {
public:
    float velocidad = 6.0f;
    float limiteX = 8.5f;
    float limiteY = 4.8f;
    float radio = 0.2f;
    float mitadAnchoPaleta = 0.15f;
    float mitadAltoPaleta = 1.0f;
    std::string sonidoRebote = "";
    int puntosIzq = 0;
    int puntosDer = 0;

    REFLECT_INICIO(FUNSHI_NOMBRE_CLASE)
        REFLECT_CAMPO(velocidad)
        REFLECT_CAMPO(limiteX)
        REFLECT_CAMPO(limiteY)
        REFLECT_CAMPO(sonidoRebote)
    REFLECT_FIN

    void onStart(GameObject* owner) override { sacar(owner, 1.0f); }
    void onUpdate(GameObject* owner, float deltaTime) override {
        if (!api || !servicios) return;
        float x = api->posicionX(owner) + vx * deltaTime;
        float y = api->posicionY(owner) + vy * deltaTime;
        if (y > limiteY) { y = limiteY; vy = -std::fabs(vy); rebote(); }
        if (y < -limiteY) { y = -limiteY; vy = std::fabs(vy); rebote(); }
        golpear(servicios->objetoPorNombre("PaletaIzq"), x, y, -1.0f);
        golpear(servicios->objetoPorNombre("PaletaDer"), x, y, 1.0f);
        if (x > limiteX) { ++puntosIzq; marcador(); sacar(owner, -1.0f); return; }
        if (x < -limiteX) { ++puntosDer; marcador(); sacar(owner, 1.0f); return; }
        api->fijarPosicion(owner, x, y, 0.0f);
    }
    void onStop(GameObject* owner) override { (void)owner; }

    std::vector<::ReflejoScripts::DefCampo>
    camposReflejados() const override { return reflexion(); }

private:
    float vx = 0.0f;
    float vy = 0.0f;

    void sacar(GameObject* owner, float direccion) {
        vx = velocidad * direccion;
        vy = velocidad * 0.5f;
        if (api) api->fijarPosicion(owner, 0.0f, 0.0f, 0.0f);
    }
    // lado: -1 paleta izquierda, 1 derecha. Solo rebota si la pelota va hacia ella.
    void golpear(void* paleta, float x, float& y, float lado) {
        if (!paleta || vx * lado <= 0.0f) return;
        const float px = api->posicionX(paleta), py = api->posicionY(paleta);
        if (std::fabs(x - px) < mitadAnchoPaleta + radio && std::fabs(y - py) < mitadAltoPaleta + radio) {
            vx = -vx * 1.05f;
            vy += (y - py) * 2.0f;
            rebote();
        }
    }
    void rebote() {
        if (servicios && !sonidoRebote.empty()) servicios->reproducirSonido(sonidoRebote.c_str(), 1.0f, false);
    }
    void marcador() {
        const std::string texto = "Izquierda " + std::to_string(puntosIzq) + " - " + std::to_string(puntosDer) + " Derecha";
        if (api) api->imprimirConsola(texto.c_str());
    }
};

extern "C" FUNSHI_COMPORTAMIENTO_EXPORT IScriptBehaviour* FUNSHI_CREAR_COMPORTAMIENTO(
    const MotorScript::ApiScriptGameObject* api) {
    (void)api;
    return new FUNSHI_NOMBRE_CLASE();
}
)FUNSHI";
}

std::string documentoJuego2D() {
    return
        "Un juego 2D se arma en un proyecto de dimensión 2 (project.create {\"name\":\"MiJuego\",\"dimension\":2}).\n"
        "- Cámara: el motor agrega una cámara ortográfica en (0,0,40) mirando al plano XY. Se ve de x=-8.8 a 8.8 "
        "y de y=-5 a 5 (centro 0,0). Pon todo en z=0, dentro de esos límites.\n"
        "- Forma visible: SpriteRenderer. Sin imagen dibuja un rectángulo del color \"tint\" [r,g,b,a] y del tamaño "
        "\"size\" [ancho,alto] en unidades del mundo: scene.object.addcomponent {\"project\":P,\"id\":ID,"
        "\"componentType\":\"SpriteRenderer\",\"tint\":[1,1,1,1],\"size\":[0.3,2]}. Con imagen: \"value\":RUTA_PNG.\n"
        "- Imágenes y sonidos simples: asset.create {\"project\":P,\"path\":\"Texturas/bola.png\",\"shape\":\"circle\","
        "\"width\":32,\"color\":\"blanco\"} o {\"path\":\"Sonidos/golpe.wav\",\"frequency\":600,\"duration\":0.1}. "
        "asset.info {\"project\":P,\"path\":RUTA} te muestra cómo es un asset (colores y una vista en letras) y quién lo usa.\n"
        "- Lógica: un script C++ por comportamiento (guía «Scripts del motor»). En onUpdate: api->posicionX(owner)/"
        "posicionY(owner), api->fijarPosicion(owner, x, y, 0), servicios->teclaSostiene(\"W\") (también \"UP\", "
        "\"DOWN\", \"SPACE\"), servicios->objetoPorNombre(\"Nombre\") para leer la posición de otro objeto. "
        "Los choques simples se calculan comparando posiciones (distancia en x y en y menor que la suma de las "
        "mitades de los tamaños).\n"
        "- Puntaje y mensajes: api->imprimirConsola(\"texto\") los muestra en la consola del motor.\n"
        "- Orden de trabajo: objetos y sprites → scripts (project.src.create) → script.compile → Script en cada "
        "objeto (scene.object.addcomponent con \"value\":\"Scripts/Nombre.cpp\") → campos (scene.object.setfield) "
        "→ scene.save. Para jugar, el usuario abre el proyecto en el motor y pulsa Play.\n"
        "- Menos llamadas: scene.object.create acepta \"position\" y \"components\" (cada uno como en addcomponent) "
        "y deja el objeto armado; scene.objects.create {\"project\":P,\"objects\":[{\"name\":\"Alien1\",\"position\":[-4,3,0],"
        "\"components\":[{\"componentType\":\"SpriteRenderer\",\"tint\":[0,1,0,1],\"size\":[0.6,0.4]}]},...]} crea muchos "
        "de una vez (una fila de enemigos); scene.object.addcomponents {\"project\":P,\"ids\":[...],\"components\":[...]} "
        "agrega los mismos componentes (por ejemplo el Script) a varios objetos; scene.object.removecomponents quita varios.\n"
        "- Objetos durante el juego (disparos, explosiones): servicios->clonarObjeto(original, nullptr) copia un objeto "
        "de la escena (por ejemplo una bala modelo fuera de la pantalla) y servicios->destruirObjeto(objeto) lo borra. "
        "Un script puede guardar estado compartido entre todos los objetos que lo usan con un campo static.\n"
        "- Para un objeto igual a otro: scene.object.clone {\"project\":P,\"id\":ID,\"name\":\"Nuevo\"} (copia "
        "sprite y scripts; luego cambia su posición).\n"
        "- Efectos, animaciones y HUD en runtime (API v16): usa EmisorParticulas + api->emisorEmitirRafaga(o, N) "
        "para explosiones/chispas (billboarding 3D automático); Animador2D + api->animador2DFijarRango / "
        "spriteFijarFlipX / spriteFijarTinte para spritesheets; AnimadorTransform (.anim.json) y AnimadorEsqueletico "
        "(skinning GPU con Assimp) para animaciones 3D; un Canvas con elementos hijos (scene.ui.create) + interfazNativaEstablecerTexto/TamanoWidget/"
        "ColorWidget/PosicionWidget para marcadores y barras de vida; y servicios->fijarCursorBloqueado(true) + "
        "botonMousePresionado(0) + fijarCamaraActiva(cam) para juegos 3D FPS/TPS.\n";
}

std::string documentoPong() {
    std::string s =
        "Pong para dos jugadores: paleta izquierda con W/S, derecha con flechas, una pelota que rebota y un "
        "marcador en la consola. Los nombres PaletaIzq, PaletaDer y Pelota importan: el script de la pelota "
        "busca las paletas por nombre.\n"
        "1. plan_trabajo {\"pasos\":[\"Objetos y sprites\",\"Script Paleta.cpp\",\"Script Pelota.cpp\","
        "\"Compilar y asignar scripts\",\"Teclas de la paleta derecha\",\"Guardar y avisar\"]}\n"
        "2. Objetos (el proyecto debe ser 2D):\n"
        "   scene.object.create {\"project\":P,\"name\":\"PaletaIzq\"} → ID_IZQ;\n"
        "   scene.object.addcomponent {\"project\":P,\"id\":ID_IZQ,\"componentType\":\"SpriteRenderer\",\"tint\":[1,1,1,1],\"size\":[0.3,2]};\n"
        "   scene.object.settransform {\"project\":P,\"id\":ID_IZQ,\"position\":[-7.5,0,0]};\n"
        "   scene.object.create {\"project\":P,\"name\":\"Pelota\"} → ID_PELOTA; asset.create {\"project\":P,"
        "\"path\":\"Texturas/pelota.png\",\"shape\":\"circle\",\"width\":32,\"color\":\"blanco\"};\n"
        "   scene.object.addcomponent {\"project\":P,\"id\":ID_PELOTA,\"componentType\":\"SpriteRenderer\",\"value\":\"Texturas/pelota.png\",\"size\":[0.4,0.4]}.\n"
        "3. project.src.create {\"project\":P,\"path\":\"Scripts/Paleta.cpp\",\"file\":true,\"content\":CODIGO_PALETA} "
        "con el código de Paleta.cpp de abajo, tal cual.\n"
        "4. project.src.create {\"project\":P,\"path\":\"Scripts/Pelota.cpp\",\"file\":true,\"content\":CODIGO_PELOTA} "
        "con el código de Pelota.cpp de abajo, tal cual.\n"
        "5. script.compile {\"project\":P}; si algo falla, lee el error y corrige con project.src.write.\n"
        "6. scene.object.addcomponent {\"project\":P,\"id\":ID_IZQ,\"componentType\":\"Script\",\"value\":\"Scripts/Paleta.cpp\"}; "
        "scene.object.addcomponent {\"project\":P,\"id\":ID_PELOTA,\"componentType\":\"Script\",\"value\":\"Scripts/Pelota.cpp\"}.\n"
        "7. Paleta derecha como copia de la izquierda: scene.object.clone {\"project\":P,\"id\":ID_IZQ,\"name\":\"PaletaDer\"} → ID_DER; "
        "scene.object.settransform {\"project\":P,\"id\":ID_DER,\"position\":[7.5,0,0]}; "
        "scene.object.setfield {\"project\":P,\"id\":ID_DER,\"field\":\"teclaArriba\",\"value\":{\"v\":\"UP\"}}; "
        "scene.object.setfield {\"project\":P,\"id\":ID_DER,\"field\":\"teclaAbajo\",\"value\":{\"v\":\"DOWN\"}}.\n"
        "8. (Opcional) sonido de rebote: asset.create {\"project\":P,\"path\":\"Sonidos/rebote.wav\",\"wave\":\"square\","
        "\"frequency\":660,\"duration\":0.08}; scene.object.setfield {\"project\":P,\"id\":ID_PELOTA,"
        "\"field\":\"sonidoRebote\",\"value\":{\"v\":\"Sonidos/rebote.wav\"}}.\n"
        "9. scene.save {\"project\":P}. Dile al usuario: abre el proyecto en el motor y pulsa Play; W/S mueve la "
        "izquierda, flecha arriba/abajo la derecha; el marcador sale en la consola.\n\n";
    s += "Paleta.cpp:\n```cpp\n" + std::string(scriptPaletaPong()) + "```\n";
    s += "Pelota.cpp:\n```cpp\n" + std::string(scriptPelotaPong()) + "```\n";
    return s;
}

}  // namespace funshi::agente::conocimiento
