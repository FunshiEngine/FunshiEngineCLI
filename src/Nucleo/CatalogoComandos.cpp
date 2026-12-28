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
#include "Nucleo/CatalogoComandos.h"

#include <unordered_map>

namespace funshi {

namespace {

// Tabla única de texto -> comando. Cada entrada agrega su caso al enum y su
// entrada en todosLosComandos(); el compilador avisa si falta alguno.
const std::unordered_map<std::string, ComandoCLI>& mapaComandos() {
    static const std::unordered_map<std::string, ComandoCLI> mapa = {
        {"help", ComandoCLI::Ayuda},
        {"version", ComandoCLI::Version},
        {"project.create", ComandoCLI::ProyectoCrear},
        {"project.list", ComandoCLI::ProyectoListar},
        {"project.config.get", ComandoCLI::ProyectoConfigLeer},
        {"project.src.create", ComandoCLI::ProyectoSrcCrear},
        {"project.src.list", ComandoCLI::ProyectoSrcListar},
        {"project.src.read", ComandoCLI::ProyectoSrcLeer},
        {"project.src.write", ComandoCLI::ProyectoSrcEscribir},
        {"project.src.write_batch", ComandoCLI::ProyectoSrcEscribirLote},
        {"scripts.create", ComandoCLI::ProyectoSrcEscribirLote},
        {"project.src.patch", ComandoCLI::ProyectoSrcParchear},
        {"project.src.delete", ComandoCLI::ProyectoSrcBorrar},
        {"project.src.rename", ComandoCLI::ProyectoSrcRenombrar},
        {"project.save.get", ComandoCLI::ProyectoSaveLeer},
        {"project.performance.get", ComandoCLI::ProyectoRendimientoLeer},
        {"project.performance.set", ComandoCLI::ProyectoRendimientoEscribir},
        {"project.save.set", ComandoCLI::ProyectoSaveEscribir},
        {"project.save.clear", ComandoCLI::ProyectoSaveLimpiar},
        {"project.dir.import", ComandoCLI::ProyectoDirImportar},
        {"project.sync", ComandoCLI::ProyectoSincronizar},
        {"project.copy_build", ComandoCLI::ProyectoSincronizar},
        {"project.fs.create", ComandoCLI::ProyectoFsCrear},
        {"file.create", ComandoCLI::ArchivoCrear},
        {"scene.list", ComandoCLI::EscenaListar},
        {"scene.objects", ComandoCLI::EscenaObjetos},
        {"scene.stats", ComandoCLI::EscenaEstadisticas},
        {"scene.object.get", ComandoCLI::EscenaObjetoObtener},
        {"scene.object.getglobalpos", ComandoCLI::EscenaObjetoPosicionGlobal},
        {"scene.object.settransform", ComandoCLI::EscenaObjetoSetTransform},
        {"scene.object.setcomponent", ComandoCLI::EscenaObjetoSetComponente},
        {"scene.hierarchy", ComandoCLI::EscenaJerarquia},
        {"scene.save", ComandoCLI::EscenaGuardar},
        {"scene.object.setparent", ComandoCLI::EscenaObjetoSetPadre},
        {"scene.object.addcomponent", ComandoCLI::EscenaObjetoAddComponente},
        {"scene.object.create", ComandoCLI::EscenaObjetoCrear},
        {"scene.objects.create", ComandoCLI::EscenaObjetosCrear},
        {"scene.object.addcomponents", ComandoCLI::EscenaObjetoAgregarComponentes},
        {"scene.object.removecomponents", ComandoCLI::EscenaObjetoQuitarComponentes},
        {"scene.object.clone", ComandoCLI::EscenaObjetoClonar},
        {"scene.object.copy_to_scene", ComandoCLI::EscenaObjetoCopiarAEscena},
        {"scene.object.removecomponent", ComandoCLI::EscenaObjetoQuitarComponente},
        {"scene.object.unparent", ComandoCLI::EscenaObjetoDesvincularPadre},
        {"scene.object.settag", ComandoCLI::EscenaObjetoSetTag},
        {"scene.object.setactive", ComandoCLI::EscenaObjetoSetActivo},
        {"scene.object.components", ComandoCLI::EscenaObjetoComponentes},
        {"scene.object.findbytag", ComandoCLI::EscenaObjetoBuscarPorTag},
        {"scene.object.findbyname", ComandoCLI::EscenaObjetoBuscarPorNombre},
        {"scene.object.getglobaltransform", ComandoCLI::EscenaObjetoGetGlobalTransform},
        {"scene.viewport", ComandoCLI::EscenaViewport},
        {"scene.bounds", ComandoCLI::EscenaBounds},
        {"scene.bounds3d", ComandoCLI::EscenaBounds3D},
        {"scene.physics.audit", ComandoCLI::EscenaFisicaAuditar},
        {"scene.overlap.audit", ComandoCLI::EscenaSolapamientoAuditar},
        {"scene.level.audit", ComandoCLI::EscenaNivelAuditar},
        {"scene.collider.autofit", ComandoCLI::EscenaColliderAutofit},
        {"scene.render", ComandoCLI::EscenaRender},
        {"scene.render3d", ComandoCLI::EscenaRender3D},
        {"scene.simulate", ComandoCLI::EscenaSimular},
        {"scene.material.apply", ComandoCLI::EscenaMaterialAplicar},
        {"scene.tilemap.info", ComandoCLI::EscenaTilemapInfo},
        {"scene.tilemap.layer.add", ComandoCLI::EscenaTilemapCapaAgregar},
        {"scene.tilemap.layer.remove", ComandoCLI::EscenaTilemapCapaQuitar},
        {"scene.tilemap.layer.set", ComandoCLI::EscenaTilemapCapaEditar},
        {"scene.tilemap.paint", ComandoCLI::EscenaTilemapPintar},
        {"scene.tilemap.tile.get", ComandoCLI::EscenaTilemapLeerTile},
        {"scene.ui.list", ComandoCLI::EscenaUiListar},
        {"scene.ui.widget.set", ComandoCLI::EscenaUiWidgetSet},
        {"scene.ui.widget.remove", ComandoCLI::EscenaUiWidgetQuitar},
        {"scene.ui.group.set", ComandoCLI::EscenaUiGrupoSet},
        {"scene.ui.layout", ComandoCLI::EscenaUiLayout},
        {"scene.ui.layer.add", ComandoCLI::EscenaUiCapaAgregar},
        {"scene.ui.layer.set", ComandoCLI::EscenaUiCapaEditar},
        {"scene.ui.layer.remove", ComandoCLI::EscenaUiCapaQuitar},
        {"asset.import", ComandoCLI::AssetImportar},
        {"asset.list", ComandoCLI::AssetListar},
        {"asset.delete", ComandoCLI::AssetBorrar},
        {"asset.info", ComandoCLI::AssetInfo},
        {"asset.audio.info", ComandoCLI::AssetAudioInfo},
        {"asset.create", ComandoCLI::AssetCrear},
        {"asset.material.create", ComandoCLI::AssetMaterialCrear},
        {"asset.skybox.create", ComandoCLI::AssetSkyboxCrear},
        {"asset.mesh.create", ComandoCLI::AssetMallaCrear},
        {"asset.mesh.info", ComandoCLI::AssetMeshInfo},
        {"asset.mesh.animations", ComandoCLI::AssetMeshAnimations},
        {"asset.mesh.optimize", ComandoCLI::AssetMeshOptimize},
        {"asset.mesh.export", ComandoCLI::AssetMeshExport},
        {"asset.thumbnail", ComandoCLI::AssetThumbnail},
        {"asset.orphans", ComandoCLI::AssetOrphans},
        {"asset.music.create", ComandoCLI::AssetMusicaCrear},
        {"assets.create", ComandoCLI::AssetsCrearLote},
        {"batch", ComandoCLI::Batch},
        {"prefab.create", ComandoCLI::PrefabCrear},
        {"prefabs.create", ComandoCLI::PrefabsCrear},
        {"prefab.instantiate", ComandoCLI::PrefabInstanciar},
        {"prefab.list", ComandoCLI::PrefabListar},
        {"project.export", ComandoCLI::ProyectoExportar},
        {"script.delete", ComandoCLI::ScriptBorrar},
        {"scene.object.delete", ComandoCLI::EscenaObjetoBorrar},
        {"scene.objects.delete", ComandoCLI::EscenaObjetosBorrar},
        {"trash.list", ComandoCLI::PapeleraListar},
        {"trash.restore", ComandoCLI::PapeleraRestaurar},
        {"trash.empty", ComandoCLI::PapeleraVaciar},
        {"asset.validar", ComandoCLI::AssetValidar},
        {"asset.extensions", ComandoCLI::AssetListarExtensiones},
        {"asset.sprite.slice", ComandoCLI::AssetSpriteSlice},
        {"asset.tileset.validate", ComandoCLI::AssetTilesetValidar},
        {"asset.shader.validate", ComandoCLI::AssetShaderValidar},
        {"script.list", ComandoCLI::ScriptListar},
        {"script.compile", ComandoCLI::ScriptCompilar},
        {"script.compile_all", ComandoCLI::ScriptCompilar},
        {"scene.script.compile", ComandoCLI::EscenaScriptCompilar},
        {"scene.script.reload", ComandoCLI::EscenaScriptRecargar},
        {"scene.undo", ComandoCLI::EscenaUndo},
        {"scene.redo", ComandoCLI::EscenaRedo},
        {"scene.autosave", ComandoCLI::EscenaAutoSave},
        {"scene.object.setfield", ComandoCLI::EscenaObjetoSetField},
        {"diagnostics.list", ComandoCLI::DiagnosticoListar},
        {"diagnostics.clear", ComandoCLI::DiagnosticoLimpiar},
        {"data.paths", ComandoCLI::DatosRutas},
        {"data.list", ComandoCLI::DatosListar},
        {"data.copy", ComandoCLI::DatosCopiar},
        {"component.schema", ComandoCLI::ComponenteEsquema},
        {"command.schema", ComandoCLI::ComandoEsquema},
        {"project.config.set", ComandoCLI::ProyectoConfigEscribir},
        {"scene.camera.setActive", ComandoCLI::EscenaCamaraActivar},
        {"engine.launch", ComandoCLI::MotorLanzar},
        {"editor.status", ComandoCLI::EditorEstado},
        {"editor.play", ComandoCLI::EditorPlay},
        {"editor.debug", ComandoCLI::EditorDepurar},
        {"editor.pause", ComandoCLI::EditorPausar},
        {"editor.resume", ComandoCLI::EditorReanudar},
        {"editor.stop", ComandoCLI::EditorDetener},
        {"editor.reset", ComandoCLI::EditorReiniciar},
        {"editor.step", ComandoCLI::EditorAvanzar},
        {"editor.keys", ComandoCLI::EditorTeclas},
        {"editor.mouse", ComandoCLI::EditorMouse},
        {"editor.screenshot", ComandoCLI::EditorCaptura},
        {"editor.console", ComandoCLI::EditorConsola},
        {"editor.stats", ComandoCLI::EditorEstadisticas},
        {"diagnostics.tail", ComandoCLI::DiagnosticoUltimas},
        {"cli.config.get", ComandoCLI::CliConfigLeer},
        {"cli.config.set", ComandoCLI::CliConfigEscribir},
        {"cli.models.list", ComandoCLI::CliModelosListar},
        {"agente.procesar", ComandoCLI::AgenteProcesar},
        {"input.actions.list", ComandoCLI::InputAccionesListar},
        {"input.action.set", ComandoCLI::InputAccionSet},
        {"input.action.remove", ComandoCLI::InputAccionEliminar},
        {"input.binding.add", ComandoCLI::InputBindingAgregar},
        {"input.binding.remove", ComandoCLI::InputBindingEliminar},
        {"input.preset.apply", ComandoCLI::InputPresetAplicar},
        {"toolchain.status", ComandoCLI::ToolchainEstado},
        {"toolchain.install", ComandoCLI::ToolchainInstalar},
        {"android.devices", ComandoCLI::AndroidDispositivos},
        {"android.deploy", ComandoCLI::AndroidDesplegar},
        {"android.logcat", ComandoCLI::AndroidLogcat},
        {"android.screenshot", ComandoCLI::AndroidCaptura},
        {"export.inspect", ComandoCLI::ExportarInspeccionar},
        {"asset.pixel.render", ComandoCLI::AssetPixelRender},
        {"asset.pixel.quantize", ComandoCLI::AssetPixelQuantize},
        {"asset.pixel.palette", ComandoCLI::AssetPixelPalette},
        {"asset.pixel.tileset", ComandoCLI::AssetPixelTileset},
        {"asset.pixel.generate", ComandoCLI::AssetPixelGenerate},
        {"asset.terrain.generate", ComandoCLI::AssetTerrainGenerate},
        {"asset.terrain.info", ComandoCLI::AssetTerrainInfo},
        {"asset.terrain.resize", ComandoCLI::AssetTerrainResize},
        {"scenes.list", ComandoCLI::EscenasProyectoListar},
        {"scenes.create", ComandoCLI::EscenasProyectoCrear},
        {"scenes.delete", ComandoCLI::EscenasProyectoEliminar},
        {"scenes.rename", ComandoCLI::EscenasProyectoRenombrar},
        {"scenes.set_initial", ComandoCLI::EscenasProyectoFijarInicial},
        {"scenes.validate", ComandoCLI::EscenasProyectoValidar},
        {"scenes.duplicate", ComandoCLI::EscenasProyectoDuplicar},
        {"scene.canvas.tree", ComandoCLI::EscenaCanvasArbol},
        {"scene.canvas.element.add", ComandoCLI::EscenaCanvasElementoAgregar},
        {"scene.canvas.element.set", ComandoCLI::EscenaCanvasElementoConfigurar},
        {"scene.ui.audit", ComandoCLI::EscenaUiAuditar},
        {"asset.audio.audit", ComandoCLI::AssetAudioAudit},
        {"script.cache.clear", ComandoCLI::ScriptCacheLimpiar},
        {"logs.tail", ComandoCLI::LogsUltimas},
    };
    return mapa;
}

}  // namespace

ComandoCLI comandoDesdeTexto(const std::string& texto) {
    const auto& mapa = mapaComandos();
    const auto encontrado = mapa.find(texto);
    return encontrado != mapa.end() ? encontrado->second : ComandoCLI::Desconocido;
}

std::string textoDesdeComando(ComandoCLI comando) {
    switch (comando) {
        case ComandoCLI::Ayuda: return "help";
        case ComandoCLI::Version: return "version";
        case ComandoCLI::ProyectoCrear: return "project.create";
        case ComandoCLI::ProyectoListar: return "project.list";
        case ComandoCLI::ProyectoConfigLeer: return "project.config.get";
        case ComandoCLI::ProyectoSrcCrear: return "project.src.create";
        case ComandoCLI::ProyectoSrcListar: return "project.src.list";
        case ComandoCLI::ProyectoSrcLeer: return "project.src.read";
        case ComandoCLI::ProyectoSrcEscribir: return "project.src.write";
        case ComandoCLI::ProyectoSrcEscribirLote: return "project.src.write_batch";
        case ComandoCLI::ProyectoSrcParchear: return "project.src.patch";
        case ComandoCLI::ProyectoSrcBorrar: return "project.src.delete";
        case ComandoCLI::ProyectoSrcRenombrar: return "project.src.rename";
        case ComandoCLI::ProyectoSaveLeer: return "project.save.get";
        case ComandoCLI::ProyectoRendimientoLeer: return "project.performance.get";
        case ComandoCLI::ProyectoRendimientoEscribir: return "project.performance.set";
        case ComandoCLI::ProyectoSaveEscribir: return "project.save.set";
        case ComandoCLI::ProyectoSaveLimpiar: return "project.save.clear";
        case ComandoCLI::ProyectoDirImportar: return "project.dir.import";
        case ComandoCLI::ProyectoSincronizar: return "project.sync";
        case ComandoCLI::ProyectoFsCrear: return "project.fs.create";
        case ComandoCLI::ArchivoCrear: return "file.create";
        case ComandoCLI::EscenaListar: return "scene.list";
        case ComandoCLI::EscenaObjetos: return "scene.objects";
        case ComandoCLI::EscenaObjetoObtener: return "scene.object.get";
        case ComandoCLI::EscenaObjetoPosicionGlobal: return "scene.object.getglobalpos";
        case ComandoCLI::EscenaObjetoSetTransform: return "scene.object.settransform";
        case ComandoCLI::EscenaObjetoSetComponente: return "scene.object.setcomponent";
        case ComandoCLI::EscenaJerarquia: return "scene.hierarchy";
        case ComandoCLI::EscenaGuardar: return "scene.save";
        case ComandoCLI::EscenaObjetoSetPadre: return "scene.object.setparent";
        case ComandoCLI::EscenaObjetoAddComponente: return "scene.object.addcomponent";
        case ComandoCLI::EscenaObjetoCrear: return "scene.object.create";
        case ComandoCLI::EscenaObjetosCrear: return "scene.objects.create";
        case ComandoCLI::EscenaObjetoAgregarComponentes: return "scene.object.addcomponents";
        case ComandoCLI::EscenaObjetoQuitarComponentes: return "scene.object.removecomponents";
        case ComandoCLI::EscenaObjetoClonar: return "scene.object.clone";
        case ComandoCLI::EscenaObjetoCopiarAEscena: return "scene.object.copy_to_scene";
        case ComandoCLI::EscenaObjetoQuitarComponente: return "scene.object.removecomponent";
        case ComandoCLI::EscenaObjetoDesvincularPadre: return "scene.object.unparent";
        case ComandoCLI::EscenaObjetoSetTag: return "scene.object.settag";
        case ComandoCLI::EscenaObjetoSetActivo: return "scene.object.setactive";
        case ComandoCLI::EscenaObjetoComponentes: return "scene.object.components";
        case ComandoCLI::EscenaObjetoBuscarPorTag: return "scene.object.findbytag";
        case ComandoCLI::EscenaObjetoBuscarPorNombre: return "scene.object.findbyname";
        case ComandoCLI::EscenaObjetoGetGlobalTransform: return "scene.object.getglobaltransform";
        case ComandoCLI::EscenaViewport: return "scene.viewport";
        case ComandoCLI::EscenaBounds: return "scene.bounds";
        case ComandoCLI::EscenaBounds3D: return "scene.bounds3d";
        case ComandoCLI::EscenaFisicaAuditar: return "scene.physics.audit";
        case ComandoCLI::EscenaSolapamientoAuditar: return "scene.overlap.audit";
        case ComandoCLI::EscenaNivelAuditar: return "scene.level.audit";
        case ComandoCLI::EscenaColliderAutofit: return "scene.collider.autofit";
        case ComandoCLI::EscenaRender: return "scene.render";
        case ComandoCLI::EscenaRender3D: return "scene.render3d";
        case ComandoCLI::EscenaSimular: return "scene.simulate";
        case ComandoCLI::EscenaMaterialAplicar: return "scene.material.apply";
        case ComandoCLI::EscenaTilemapInfo: return "scene.tilemap.info";
        case ComandoCLI::EscenaTilemapCapaAgregar: return "scene.tilemap.layer.add";
        case ComandoCLI::EscenaTilemapCapaQuitar: return "scene.tilemap.layer.remove";
        case ComandoCLI::EscenaTilemapCapaEditar: return "scene.tilemap.layer.set";
        case ComandoCLI::EscenaTilemapPintar: return "scene.tilemap.paint";
        case ComandoCLI::EscenaTilemapLeerTile: return "scene.tilemap.tile.get";
        case ComandoCLI::EscenaUiListar: return "scene.ui.list";
        case ComandoCLI::EscenaUiWidgetSet: return "scene.ui.widget.set";
        case ComandoCLI::EscenaUiWidgetQuitar: return "scene.ui.widget.remove";
        case ComandoCLI::EscenaUiGrupoSet: return "scene.ui.group.set";
        case ComandoCLI::EscenaUiLayout: return "scene.ui.layout";
        case ComandoCLI::EscenaUiCapaAgregar: return "scene.ui.layer.add";
        case ComandoCLI::EscenaUiCapaEditar: return "scene.ui.layer.set";
        case ComandoCLI::EscenaUiCapaQuitar: return "scene.ui.layer.remove";
        case ComandoCLI::AssetImportar: return "asset.import";
        case ComandoCLI::AssetListar: return "asset.list";
        case ComandoCLI::AssetBorrar: return "asset.delete";
        case ComandoCLI::AssetInfo: return "asset.info";
        case ComandoCLI::AssetAudioInfo: return "asset.audio.info";
        case ComandoCLI::AssetCrear: return "asset.create";
        case ComandoCLI::AssetMaterialCrear: return "asset.material.create";
        case ComandoCLI::AssetSkyboxCrear: return "asset.skybox.create";
        case ComandoCLI::AssetMallaCrear: return "asset.mesh.create";
        case ComandoCLI::AssetMeshInfo: return "asset.mesh.info";
        case ComandoCLI::AssetMeshAnimations: return "asset.mesh.animations";
        case ComandoCLI::AssetMeshOptimize: return "asset.mesh.optimize";
        case ComandoCLI::AssetMeshExport: return "asset.mesh.export";
        case ComandoCLI::AssetThumbnail: return "asset.thumbnail";
        case ComandoCLI::AssetOrphans: return "asset.orphans";
        case ComandoCLI::AssetMusicaCrear: return "asset.music.create";
        case ComandoCLI::AssetsCrearLote: return "assets.create";
        case ComandoCLI::Batch: return "batch";
        case ComandoCLI::PrefabCrear: return "prefab.create";
        case ComandoCLI::PrefabsCrear: return "prefabs.create";
        case ComandoCLI::PrefabInstanciar: return "prefab.instantiate";
        case ComandoCLI::PrefabListar: return "prefab.list";
        case ComandoCLI::ProyectoExportar: return "project.export";
        case ComandoCLI::ScriptBorrar: return "script.delete";
        case ComandoCLI::EscenaObjetoBorrar: return "scene.object.delete";
        case ComandoCLI::EscenaObjetosBorrar: return "scene.objects.delete";
        case ComandoCLI::PapeleraListar: return "trash.list";
        case ComandoCLI::PapeleraRestaurar: return "trash.restore";
        case ComandoCLI::PapeleraVaciar: return "trash.empty";
        case ComandoCLI::AssetValidar: return "asset.validar";
        case ComandoCLI::AssetListarExtensiones: return "asset.extensions";
        case ComandoCLI::AssetSpriteSlice: return "asset.sprite.slice";
        case ComandoCLI::AssetTilesetValidar: return "asset.tileset.validate";
        case ComandoCLI::AssetShaderValidar: return "asset.shader.validate";
        case ComandoCLI::ScriptListar: return "script.list";
        case ComandoCLI::ScriptCompilar: return "script.compile";
        case ComandoCLI::EscenaScriptCompilar: return "scene.script.compile";
        case ComandoCLI::EscenaScriptRecargar: return "scene.script.reload";
        case ComandoCLI::EscenaUndo: return "scene.undo";
        case ComandoCLI::EscenaRedo: return "scene.redo";
        case ComandoCLI::EscenaAutoSave: return "scene.autosave";
        case ComandoCLI::EscenaObjetoSetField: return "scene.object.setfield";
        case ComandoCLI::DiagnosticoListar: return "diagnostics.list";
        case ComandoCLI::DiagnosticoLimpiar: return "diagnostics.clear";
        case ComandoCLI::DatosRutas: return "data.paths";
        case ComandoCLI::DatosListar: return "data.list";
        case ComandoCLI::DatosCopiar: return "data.copy";
        case ComandoCLI::ComponenteEsquema: return "component.schema";
        case ComandoCLI::ComandoEsquema: return "command.schema";
        case ComandoCLI::ProyectoConfigEscribir: return "project.config.set";
        case ComandoCLI::EscenaCamaraActivar: return "scene.camera.setActive";
        case ComandoCLI::MotorLanzar: return "engine.launch";
        case ComandoCLI::EditorEstado: return "editor.status";
        case ComandoCLI::EditorPlay: return "editor.play";
        case ComandoCLI::EditorDepurar: return "editor.debug";
        case ComandoCLI::EditorPausar: return "editor.pause";
        case ComandoCLI::EditorReanudar: return "editor.resume";
        case ComandoCLI::EditorDetener: return "editor.stop";
        case ComandoCLI::EditorReiniciar: return "editor.reset";
        case ComandoCLI::EditorAvanzar: return "editor.step";
        case ComandoCLI::EditorTeclas: return "editor.keys";
        case ComandoCLI::EditorMouse: return "editor.mouse";
        case ComandoCLI::EditorCaptura: return "editor.screenshot";
        case ComandoCLI::EditorConsola: return "editor.console";
        case ComandoCLI::EditorEstadisticas: return "editor.stats";
        case ComandoCLI::EscenaEstadisticas: return "scene.stats";
        case ComandoCLI::DiagnosticoUltimas: return "diagnostics.tail";
        case ComandoCLI::CliConfigLeer: return "cli.config.get";
        case ComandoCLI::CliConfigEscribir: return "cli.config.set";
        case ComandoCLI::CliModelosListar: return "cli.models.list";
        case ComandoCLI::AgenteProcesar: return "agente.procesar";
        case ComandoCLI::InputAccionesListar: return "input.actions.list";
        case ComandoCLI::InputAccionSet: return "input.action.set";
        case ComandoCLI::InputAccionEliminar: return "input.action.remove";
        case ComandoCLI::InputBindingAgregar: return "input.binding.add";
        case ComandoCLI::InputBindingEliminar: return "input.binding.remove";
        case ComandoCLI::InputPresetAplicar: return "input.preset.apply";
        case ComandoCLI::ToolchainEstado: return "toolchain.status";
        case ComandoCLI::ToolchainInstalar: return "toolchain.install";
        case ComandoCLI::AndroidDispositivos: return "android.devices";
        case ComandoCLI::AndroidDesplegar: return "android.deploy";
        case ComandoCLI::AndroidLogcat: return "android.logcat";
        case ComandoCLI::AndroidCaptura: return "android.screenshot";
        case ComandoCLI::ExportarInspeccionar: return "export.inspect";
        case ComandoCLI::AssetPixelRender: return "asset.pixel.render";
        case ComandoCLI::AssetPixelQuantize: return "asset.pixel.quantize";
        case ComandoCLI::AssetPixelPalette: return "asset.pixel.palette";
        case ComandoCLI::AssetPixelTileset: return "asset.pixel.tileset";
        case ComandoCLI::AssetPixelGenerate: return "asset.pixel.generate";
        case ComandoCLI::AssetTerrainGenerate: return "asset.terrain.generate";
        case ComandoCLI::AssetTerrainInfo: return "asset.terrain.info";
        case ComandoCLI::AssetTerrainResize: return "asset.terrain.resize";
        case ComandoCLI::EscenasProyectoListar: return "scenes.list";
        case ComandoCLI::EscenasProyectoCrear: return "scenes.create";
        case ComandoCLI::EscenasProyectoEliminar: return "scenes.delete";
        case ComandoCLI::EscenasProyectoRenombrar: return "scenes.rename";
        case ComandoCLI::EscenasProyectoFijarInicial: return "scenes.set_initial";
        case ComandoCLI::EscenasProyectoValidar: return "scenes.validate";
        case ComandoCLI::EscenasProyectoDuplicar: return "scenes.duplicate";
        case ComandoCLI::EscenaCanvasArbol: return "scene.canvas.tree";
        case ComandoCLI::EscenaCanvasElementoAgregar: return "scene.canvas.element.add";
        case ComandoCLI::EscenaCanvasElementoConfigurar: return "scene.canvas.element.set";
        case ComandoCLI::EscenaUiAuditar: return "scene.ui.audit";
        case ComandoCLI::AssetAudioAudit: return "asset.audio.audit";
        case ComandoCLI::ScriptCacheLimpiar: return "script.cache.clear";
        case ComandoCLI::LogsUltimas: return "logs.tail";
        case ComandoCLI::Desconocido: return std::string();
    }
    return std::string();
}

const std::vector<ComandoCLI>& todosLosComandos() {
    static const std::vector<ComandoCLI> lista = {
        ComandoCLI::Ayuda,
        ComandoCLI::Version,
        ComandoCLI::ProyectoCrear,
        ComandoCLI::ProyectoListar,
        ComandoCLI::ProyectoConfigLeer,
        ComandoCLI::ProyectoSrcCrear,
        ComandoCLI::ProyectoSrcListar,
        ComandoCLI::ProyectoSrcLeer,
        ComandoCLI::ProyectoSrcEscribir,
        ComandoCLI::ProyectoSrcEscribirLote,
        ComandoCLI::ProyectoSrcParchear,
        ComandoCLI::ProyectoSrcBorrar,
        ComandoCLI::ProyectoSrcRenombrar,
        ComandoCLI::ProyectoSaveLeer,
        ComandoCLI::ProyectoSaveEscribir,
        ComandoCLI::ProyectoSaveLimpiar,
        ComandoCLI::ProyectoRendimientoLeer,
        ComandoCLI::ProyectoRendimientoEscribir,
        ComandoCLI::ProyectoDirImportar,
        ComandoCLI::ProyectoSincronizar,
        ComandoCLI::ProyectoFsCrear,
        ComandoCLI::ArchivoCrear,
        ComandoCLI::EscenaListar,
        ComandoCLI::EscenaObjetos,
        ComandoCLI::EscenaObjetoObtener,
        ComandoCLI::EscenaObjetoPosicionGlobal,
        ComandoCLI::EscenaObjetoSetTransform,
        ComandoCLI::EscenaObjetoSetComponente,
        ComandoCLI::EscenaJerarquia,
        ComandoCLI::EscenaGuardar,
        ComandoCLI::EscenaObjetoSetPadre,
        ComandoCLI::EscenaObjetoAddComponente,
        ComandoCLI::EscenaObjetoCrear,
        ComandoCLI::EscenaObjetosCrear,
        ComandoCLI::EscenaObjetoAgregarComponentes,
        ComandoCLI::EscenaObjetoQuitarComponentes,
        ComandoCLI::EscenaObjetoClonar,
        ComandoCLI::EscenaObjetoCopiarAEscena,
        ComandoCLI::EscenaObjetoQuitarComponente,
        ComandoCLI::EscenaObjetoDesvincularPadre,
        ComandoCLI::EscenaObjetoSetTag,
        ComandoCLI::EscenaObjetoSetActivo,
        ComandoCLI::EscenaObjetoComponentes,
        ComandoCLI::EscenaObjetoBuscarPorTag,
        ComandoCLI::EscenaObjetoBuscarPorNombre,
        ComandoCLI::EscenaObjetoGetGlobalTransform,
        ComandoCLI::EscenaViewport,
        ComandoCLI::EscenaBounds,
        ComandoCLI::EscenaBounds3D,
        ComandoCLI::EscenaFisicaAuditar,
        ComandoCLI::EscenaSolapamientoAuditar,
        ComandoCLI::EscenaNivelAuditar,
        ComandoCLI::EscenaColliderAutofit,
        ComandoCLI::EscenaRender,
        ComandoCLI::EscenaRender3D,
        ComandoCLI::EscenaSimular,
        ComandoCLI::EscenaMaterialAplicar,
        ComandoCLI::EscenaTilemapInfo,
        ComandoCLI::EscenaTilemapCapaAgregar,
        ComandoCLI::EscenaTilemapCapaQuitar,
        ComandoCLI::EscenaTilemapCapaEditar,
        ComandoCLI::EscenaTilemapPintar,
        ComandoCLI::EscenaTilemapLeerTile,
        ComandoCLI::EscenaUiListar,
        ComandoCLI::EscenaUiWidgetSet,
        ComandoCLI::EscenaUiWidgetQuitar,
        ComandoCLI::EscenaUiGrupoSet,
        ComandoCLI::EscenaUiLayout,
        ComandoCLI::EscenaUiCapaAgregar,
        ComandoCLI::EscenaUiCapaEditar,
        ComandoCLI::EscenaUiCapaQuitar,
        ComandoCLI::AssetImportar,
        ComandoCLI::AssetListar,
        ComandoCLI::AssetBorrar,
        ComandoCLI::AssetInfo,
        ComandoCLI::AssetAudioInfo,
        ComandoCLI::AssetCrear,
        ComandoCLI::AssetMaterialCrear,
        ComandoCLI::AssetSkyboxCrear,
        ComandoCLI::AssetMallaCrear,
        ComandoCLI::AssetMeshInfo,
        ComandoCLI::AssetMeshAnimations,
        ComandoCLI::AssetMeshOptimize,
        ComandoCLI::AssetMeshExport,
        ComandoCLI::AssetThumbnail,
        ComandoCLI::AssetOrphans,
        ComandoCLI::AssetMusicaCrear,
        ComandoCLI::AssetsCrearLote,
        ComandoCLI::Batch,
        ComandoCLI::PrefabCrear,
        ComandoCLI::PrefabsCrear,
        ComandoCLI::PrefabInstanciar,
        ComandoCLI::PrefabListar,
        ComandoCLI::ProyectoExportar,
        ComandoCLI::ScriptBorrar,
        ComandoCLI::EscenaObjetoBorrar,
        ComandoCLI::EscenaObjetosBorrar,
        ComandoCLI::PapeleraListar,
        ComandoCLI::PapeleraRestaurar,
        ComandoCLI::PapeleraVaciar,
        ComandoCLI::AssetValidar,
        ComandoCLI::AssetListarExtensiones,
        ComandoCLI::AssetSpriteSlice,
        ComandoCLI::AssetTilesetValidar,
        ComandoCLI::AssetShaderValidar,
        ComandoCLI::ScriptListar,
        ComandoCLI::ScriptCompilar,
        ComandoCLI::EscenaScriptCompilar,
        ComandoCLI::EscenaScriptRecargar,
        ComandoCLI::EscenaUndo,
        ComandoCLI::EscenaRedo,
        ComandoCLI::EscenaAutoSave,
        ComandoCLI::EscenaObjetoSetField,
        ComandoCLI::DiagnosticoListar,
        ComandoCLI::DiagnosticoLimpiar,
        ComandoCLI::DatosRutas,
        ComandoCLI::DatosListar,
        ComandoCLI::DatosCopiar,
        ComandoCLI::ComponenteEsquema,
        ComandoCLI::ComandoEsquema,
        ComandoCLI::ProyectoConfigEscribir,
        ComandoCLI::EscenaCamaraActivar,
        ComandoCLI::MotorLanzar,
        ComandoCLI::EditorEstado,
        ComandoCLI::EditorPlay,
        ComandoCLI::EditorDepurar,
        ComandoCLI::EditorPausar,
        ComandoCLI::EditorReanudar,
        ComandoCLI::EditorDetener,
        ComandoCLI::EditorReiniciar,
        ComandoCLI::EditorAvanzar,
        ComandoCLI::EditorTeclas,
        ComandoCLI::EditorMouse,
        ComandoCLI::EditorCaptura,
        ComandoCLI::EditorConsola,
        ComandoCLI::EditorEstadisticas,
        ComandoCLI::EscenaEstadisticas,
        ComandoCLI::DiagnosticoUltimas,
        ComandoCLI::CliConfigLeer,
        ComandoCLI::CliConfigEscribir,
        ComandoCLI::CliModelosListar,
        ComandoCLI::AgenteProcesar,
        ComandoCLI::InputAccionesListar,
        ComandoCLI::InputAccionSet,
        ComandoCLI::InputAccionEliminar,
        ComandoCLI::InputBindingAgregar,
        ComandoCLI::InputBindingEliminar,
        ComandoCLI::InputPresetAplicar,
        ComandoCLI::ToolchainEstado,
        ComandoCLI::ToolchainInstalar,
        ComandoCLI::AndroidDispositivos,
        ComandoCLI::AndroidDesplegar,
        ComandoCLI::AndroidLogcat,
        ComandoCLI::AndroidCaptura,
        ComandoCLI::ExportarInspeccionar,
        ComandoCLI::AssetPixelRender,
        ComandoCLI::AssetPixelQuantize,
        ComandoCLI::AssetPixelPalette,
        ComandoCLI::AssetPixelTileset,
        ComandoCLI::AssetPixelGenerate,
        ComandoCLI::AssetTerrainGenerate,
        ComandoCLI::AssetTerrainInfo,
        ComandoCLI::AssetTerrainResize,
        ComandoCLI::EscenasProyectoListar,
        ComandoCLI::EscenasProyectoCrear,
        ComandoCLI::EscenasProyectoEliminar,
        ComandoCLI::EscenasProyectoRenombrar,
        ComandoCLI::EscenasProyectoFijarInicial,
        ComandoCLI::EscenasProyectoValidar,
        ComandoCLI::EscenasProyectoDuplicar,
        ComandoCLI::EscenaCanvasArbol,
        ComandoCLI::EscenaCanvasElementoAgregar,
        ComandoCLI::EscenaCanvasElementoConfigurar,
        ComandoCLI::EscenaUiAuditar,
        ComandoCLI::AssetAudioAudit,
        ComandoCLI::ScriptCacheLimpiar,
        ComandoCLI::LogsUltimas,
    };
    return lista;
}

}  // namespace funshi
