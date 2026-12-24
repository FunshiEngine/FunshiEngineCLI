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
#ifndef FUNSHI_COMANDOS_ESCENA_H
#define FUNSHI_COMANDOS_ESCENA_H

#include <nlohmann/json.hpp>

#include "Nucleo/Respuesta.h"

namespace funshi {

// scene.list: lista las escenas (archivos .db/.txt) del proyecto.
ResultadoComando escenaListar(const nlohmann::json& argumentos);

// scene.objects: carga la escena y devuelve la jerarquía completa.
ResultadoComando escenaObjetos(const nlohmann::json& argumentos);

// scene.stats: objetos, mallas unicas, triangulos, materiales, luces, cuerpos
// y grupos de objetos que se podrian instanciar.
ResultadoComando escenaEstadisticas(const nlohmann::json& argumentos);

// scene.object.get: carga la escena y busca un objeto por id o tag.
ResultadoComando escenaObjetoObtener(const nlohmann::json& argumentos);

// scene.object.getglobalpos: devuelve la posicion global/world de un objeto.
ResultadoComando escenaObjetoPosicionGlobal(const nlohmann::json& argumentos);

// scene.object.settransform: establece el transform local (posicion, rotacion, escala).
ResultadoComando escenaObjetoSetTransform(const nlohmann::json& argumentos);

// scene.object.setcomponent: establece un campo de un componente del objeto.
ResultadoComando escenaObjetoSetComponente(const nlohmann::json& argumentos);

// scene.hierarchy: alias de scene.objects; carga y devuelve la jerarquía.
ResultadoComando escenaJerarquia(const nlohmann::json& argumentos);

// scene.save: guarda la escena actual en disco (serializa el registro completo).
ResultadoComando escenaGuardar(const nlohmann::json& argumentos);

// scene.object.setparent: asigna un objeto como hijo de otro (parentId=0 = root).
ResultadoComando escenaObjetoSetPadre(const nlohmann::json& argumentos);

// scene.object.addcomponent: agrega un componente nuevo al objeto.
// componentType: "Script" | "Model" | "Color" | "AudioSource" | "Collider" | "RigidBody"
ResultadoComando escenaObjetoAddComponente(const nlohmann::json& argumentos);

// scene.object.create: crea un nuevo GameObject en la escena (padre,
// transform y componentes opcionales).
ResultadoComando escenaObjetoCrear(const nlohmann::json& argumentos);

// Por conjuntos: cargan y guardan la escena una vez para todo el lote.
// scene.objects.create: varios objetos, cada uno como en scene.object.create.
ResultadoComando escenaObjetosCrear(const nlohmann::json& argumentos);
// scene.object.addcomponents: varios componentes a uno o varios objetos.
ResultadoComando escenaObjetoAgregarComponentes(const nlohmann::json& argumentos);
// scene.object.removecomponents: quita varios tipos de componente de uno o varios objetos.
ResultadoComando escenaObjetoQuitarComponentes(const nlohmann::json& argumentos);

// scene.object.clone: clona un objeto existente con sus componentes.
ResultadoComando escenaObjetoClonar(const nlohmann::json& argumentos);

// scene.object.copy_to_scene: copia un objeto o subarbol completo entre escenas.
ResultadoComando escenaObjetoCopiarAEscena(const nlohmann::json& argumentos);

// scene.object.removecomponent: quita un componente de un objeto.
ResultadoComando escenaObjetoQuitarComponente(const nlohmann::json& argumentos);

// scene.object.unparent: desvincula un objeto de su padre (lo vuelve raíz).
ResultadoComando escenaObjetoDesvincularPadre(const nlohmann::json& argumentos);

// scene.object.settag: cambia la etiqueta (tag) de un objeto.
ResultadoComando escenaObjetoSetTag(const nlohmann::json& argumentos);

// scene.object.setactive: activa o desactiva un objeto.
ResultadoComando escenaObjetoSetActivo(const nlohmann::json& argumentos);

// scene.object.components: lista los componentes de un objeto con sus tipos y campos.
ResultadoComando escenaObjetoComponentes(const nlohmann::json& argumentos);

// scene.object.findbytag: busca objetos por etiqueta.
ResultadoComando escenaObjetoBuscarPorTag(const nlohmann::json& argumentos);

// scene.object.findbyname: busca objetos por nombre.
ResultadoComando escenaObjetoBuscarPorNombre(const nlohmann::json& argumentos);

// scene.object.getglobaltransform: devuelve el transform global (posición,
// rotación y escala) de un objeto, compuesto con la jerarquía de padres.
ResultadoComando escenaObjetoGetGlobalTransform(const nlohmann::json& argumentos);

// scene.script.compile: compila y carga el script de un objeto (o todos los
// scripts del proyecto si no se especifica id).
ResultadoComando escenaScriptCompilar(const nlohmann::json& argumentos);

// scene.script.reload: fuerza recompilar y recargar el script de un objeto.
ResultadoComando escenaScriptRecargar(const nlohmann::json& argumentos);

// scene.undo: deshace la última operación registrada en el historial de la escena.
ResultadoComando escenaUndo(const nlohmann::json& argumentos);

// scene.redo: rehace la última operación deshecha de la escena.
ResultadoComando escenaRedo(const nlohmann::json& argumentos);

// scene.autosave: guarda todos los objetos marcados como dirty y los limpia.
ResultadoComando escenaAutoSave(const nlohmann::json& argumentos);

// scene.object.setfield: establece un campo reflejado de un componente Script
// del objeto, buscandolo por nombre.
ResultadoComando escenaObjetoSetField(const nlohmann::json& argumentos);

// scene.material.apply: aplica un material/paquete PBR en lote a objetos por
// ids, tag o namePrefix, con cálculo automático opcional de uvScale por tamaño.
ResultadoComando escenaMaterialAplicar(const nlohmann::json& argumentos);

// Tilemap: inspección y edición de capas/celdas. layer acepta el índice
// (0-based) o el nombre de la capa.
ResultadoComando escenaTilemapInfo(const nlohmann::json& argumentos);
ResultadoComando escenaTilemapCapaAgregar(const nlohmann::json& argumentos);
ResultadoComando escenaTilemapCapaQuitar(const nlohmann::json& argumentos);
ResultadoComando escenaTilemapCapaEditar(const nlohmann::json& argumentos);
ResultadoComando escenaTilemapPintar(const nlohmann::json& argumentos);
ResultadoComando escenaTilemapLeerTile(const nlohmann::json& argumentos);

// Interfaz nativa (UIComponent) y unificada (InterfazGrafica: Nativa/Web/Kotlin).
ResultadoComando escenaUiListar(const nlohmann::json& argumentos);
ResultadoComando escenaUiWidgetSet(const nlohmann::json& argumentos);
ResultadoComando escenaUiWidgetQuitar(const nlohmann::json& argumentos);
ResultadoComando escenaUiGrupoSet(const nlohmann::json& argumentos);
ResultadoComando escenaUiLayout(const nlohmann::json& argumentos);
ResultadoComando escenaUiCapaAgregar(const nlohmann::json& argumentos);
ResultadoComando escenaUiCapaEditar(const nlohmann::json& argumentos);
ResultadoComando escenaUiCapaQuitar(const nlohmann::json& argumentos);
ResultadoComando escenaUiAuditar(const nlohmann::json& argumentos);

}  // namespace funshi

#endif  // FUNSHI_COMANDOS_ESCENA_H
