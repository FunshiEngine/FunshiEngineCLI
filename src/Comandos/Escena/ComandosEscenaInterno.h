/*
    FunshiEngineCLI - CLI de automatización del motor FunshiEngineGL
    Copyright 2026 Gianfranco Ivan Enrique
    SPDX-License-Identifier: Apache-2.0
*/
#ifndef FUNSHI_COMANDOS_ESCENA_INTERNO_H
#define FUNSHI_COMANDOS_ESCENA_INTERNO_H

// Utilidades compartidas entre los ComandosEscena*.cpp (definidas en
// ComandosEscenaComun.cpp). No es API pública: no incluir fuera de Comandos/.

#include <nlohmann/json.hpp>

#include <string>

#include "Escena/ContextoEscena.h"
#include "Comandos/ComandosComun.h"
#include "Nucleo/Respuesta.h"

class Component;
class GameObject;

namespace funshi {

// Nombre legible del tipo de un componente ("Transform", "Script", ...).
std::string tipoComponenteNombre(Component* comp);

// Escribe en el SpriteRenderer del objeto la region UV del fotograma vigente
// del Animador2D. La usa addcomponent/setcomponent para que un animador
// pausado muestre ya su fotograma (onUpdate no avanza si esta pausado) y
// scene.simulate tras cada paso. Si el objeto no tiene sprite o animador no
// hace nada.
void sincronizarAnimador2D(GameObject* obj);

// Historial de undo/redo en <proyecto>/Memory/undo_history.json.
std::string rutaHistorialUndo(const std::string& nombreProyecto);
bool cargarHistorial(const std::string& ruta, nlohmann::json& historial);
bool guardarHistorial(const std::string& ruta, const nlohmann::json& historial);
void registrarOperacionUndo(const std::string& nombreProyecto,
                            const std::string& tipo,
                            int idObjeto,
                            const nlohmann::json& antes,
                            const nlohmann::json& despues);

// Ruta de un asset para un componente (Script, Model, sprite, clip...): la
// relativa a src/ (también con "src/" o "src<Proyecto>/" delante, como la
// muestra script.list) se resuelve dentro de src/ del proyecto; una absoluta
// queda igual. Al guardar, el motor la vuelve a relativizar.
std::string rutaAssetDeComponente(const std::string& valor, const std::string& nombreProyecto);

// Agrega al objeto el componente que describen `argumentos` (componentType y
// los argumentos de ese tipo, como en scene.object.addcomponent), o actualiza
// el que ya tiene si es de los que van uno por objeto. No guarda la escena.
// Éxito: {componentType, added, updated}.
ResultadoComando agregarComponenteAObjeto(GameObject* obj, nlohmann::json argumentos,
                                          const std::string& nombreProyecto);
// Quita del objeto el primer componente del tipo. No guarda la escena.
ResultadoComando quitarComponenteDeObjeto(GameObject* obj, const std::string& componentType);
// Crea un objeto en la escena cargada según `def` ({name, parentId?,
// position?, rotation?, scale?, components?}). No guarda la escena.
// Éxito: {id, name, parentId, created, components:[...]} — si algún
// componente falla, el objeto queda creado y el fallo va en su entrada.
ResultadoComando crearObjetoEnEscena(ContextoEscena& contexto, const nlohmann::json& def,
                                     const std::string& nombreProyecto);

// Guarda la escena con la convención de rutas del motor.
void guardarEscena(ContextoEscena& contexto, const std::string& nombreProyecto);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_INTERNO_H
