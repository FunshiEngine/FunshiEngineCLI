cmake_minimum_required(VERSION 3.18)

project(FunshiEngineCLI VERSION 0.6.11 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# El motor se construye desde el submódulo y no desde un build suelto de otro
# checkout: las cabeceras que compila la CLI y la biblioteca que enlaza tienen
# que salir del MISMO commit. Si divergen, los structs que cruzan la frontera
# (por ejemplo ConfigPersistence::Proyecto, que se devuelve por valor) tienen
# layouts distintos y el proceso se corrompe al liberar la memoria.
# BUILD_RUNTIME=ON construye solo la biblioteca del motor: la CLI no necesita
# el ejecutable del editor ni las pruebas headless del motor (esas viven en su
# propio repo).
set(BUILD_ENGINE ON CACHE BOOL "" FORCE)
set(BUILD_FUNSHI_CLI OFF CACHE BOOL "" FORCE)
set(BUILD_RUNTIME ON CACHE BOOL "" FORCE)
# El motor activa ASan/UBSan en cualquier build con GCC/Clang. Con el GCC de
# MSYS2 esos runtimes no linkean, así que aquí se desactivan.
set(ENABLE_ASAN OFF CACHE BOOL "" FORCE)

# FunshiEngineAssets v0.2.0 (pixel art + puente IA + terrenos):
# se carga antes del motor (que ya tiene `if(NOT TARGET funshi_assets)`) usando
# el repo hermano en desarrollo o FetchContent al commit publicado en CI.
option(FUNSHI_CLI_PREFER_SIBLING_ASSETS "Priorizar ../FunshiEngineAssets en desarrollo multi-repo" ON)
set(FUNSHI_ASSETS_BUNDLE_MINIZ OFF CACHE BOOL "" FORCE)
set(FUNSHI_ASSETS_BUNDLE_STB_IMPL OFF CACHE BOOL "" FORCE)
set(FUNSHI_ASSETS_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(FUNSHI_ASSETS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FUNSHI_ASSETS_ENABLE_AI ON CACHE BOOL "" FORCE)
if(FUNSHI_CLI_PREFER_SIBLING_ASSETS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../FunshiEngineAssets/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../FunshiEngineAssets"
                     "${CMAKE_CURRENT_BINARY_DIR}/_deps/funshi_assets-sibling"
                     EXCLUDE_FROM_ALL)
    message(STATUS "FunshiEngineAssets: se prioriza el repositorio hermano ../FunshiEngineAssets")
else()
    include(FetchContent)
    FetchContent_Declare(funshi_assets
        GIT_REPOSITORY https://github.com/FunshiEngine/FunshiEngineAssets.git
        GIT_TAG dd7acdee12e45f9a2a7409c515f1c23df66bd0a0
    )
    FetchContent_MakeAvailable(funshi_assets)
    message(STATUS "FunshiEngineAssets: cargado via FetchContent (dd7acde)")
endif()

set(FUNSHI_ENGINE_SOURCE_DIR "" CACHE PATH
    "Raiz de un checkout local de FunshiEngineOpenGL (vacio: usar submodulo/descargar)")
if(FUNSHI_ENGINE_SOURCE_DIR AND EXISTS "${FUNSHI_ENGINE_SOURCE_DIR}/FunshiEngineGL/CMakeLists.txt")
    add_subdirectory("${FUNSHI_ENGINE_SOURCE_DIR}/FunshiEngineGL"
                     "${CMAKE_CURRENT_BINARY_DIR}/_deps/funshi_engine-local"
                     EXCLUDE_FROM_ALL)
    message(STATUS "FunshiEngineOpenGL: usando checkout local ${FUNSHI_ENGINE_SOURCE_DIR}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extern/FunshiEngine/FunshiEngineGL/CMakeLists.txt")
    add_subdirectory(extern/FunshiEngine/FunshiEngineGL EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    # El CMakeLists.txt del motor no esta en la raiz del repositorio sino en
    # FunshiEngineGL/: sin SOURCE_SUBDIR no se definia ningun target del motor
    # y el enlace fallaba (-lfunshi_engine) en cualquier build sin el checkout
    # local de extern/FunshiEngine.
    FetchContent_Declare(funshi_engine
        GIT_REPOSITORY https://github.com/FunshiEngine/FunshiEngineOpenGL.git
        GIT_TAG develop
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR FunshiEngineGL
    )
    FetchContent_MakeAvailable(funshi_engine)
endif()

# Enlazamos funshi_miniz y funshi_stb que aporta FunshiEngineGL para evitar simbolos duplicados.
if(TARGET funshi_assets)
    if(TARGET funshi_miniz)
        target_link_libraries(funshi_assets PUBLIC funshi_miniz)
    endif()
    if(TARGET funshi_stb)
        target_link_libraries(funshi_assets PUBLIC funshi_stb)
    endif()
endif()

# Generadores e inspectores de assets (imagenes, texturas PBR, skybox, mallas,
# sonidos, musica y terrenos): llegan a traves del submodulo del motor
# (extern/FunshiEngine/FunshiEngineGL/External/FunshiEngineAssets) para que
# motor y CLI compartan exactamente el mismo commit. Se mantiene un respaldo
# defensivo si el motor no definio el target funshi_assets.
if(TARGET funshi_assets)
    message(STATUS "FunshiEngineAssets: se usa la copia que trae el motor")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../FunshiEngineAssets/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../FunshiEngineAssets"
                     "${CMAKE_CURRENT_BINARY_DIR}/_deps/funshi_assets-build"
                     EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(funshi_assets
        GIT_REPOSITORY https://github.com/FunshiEngine/FunshiEngineAssets.git
        GIT_TAG 56a948521e325220dc0d84068d49073696b12a6f
    )
    FetchContent_MakeAvailable(funshi_assets)
endif()

find_package(Bullet QUIET)
if(Bullet_FOUND)
    include_directories(${BULLET_INCLUDE_DIRS})
else()
    if(EXISTS "/mingw64/include/bullet")
        include_directories("/mingw64/include/bullet")
    endif()
endif()

find_package(OpenSSL REQUIRED)
find_package(OpenGL REQUIRED)
find_package(GLFW3 QUIET)
find_package(assimp QUIET)

# libcurl para el gateway LLM (requerido: libcurl4-openssl-dev o libcurl4-gnutls-dev)
find_package(CURL REQUIRED)
if(NOT CURL_FOUND)
    message(FATAL_ERROR "libcurl development package not found. Install: sudo apt-get install libcurl4-openssl-dev")
endif()

# FTXUI: librería TUI (C++17, MIT) para la interfaz interactiva de terminal.
# Tag fijo para builds reproducibles; solo se construyen los targets que la
# CLI consume.
include(FetchContent)
FetchContent_Declare(ftxui
    GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
    GIT_TAG v7.0.3
)
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(ftxui)

# glslang (Khronos; BSD-3, con partes MIT/Apache-2.0 y el analizador generado
# GPL-3 con la excepcion de Bison): valida GLSL en asset.shader.validate sin
# GPU. Va compilado dentro de la CLI, asi el Hub no tiene que instalar nada.
# Solo la biblioteca: sin binarios, pruebas, HLSL ni optimizador SPIR-V.
FetchContent_Declare(glslang
    GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
    GIT_TAG d1af4663be4afac702c852479b233a93272165b9 # 16.7.0
)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glslang)

add_library(funshi_cli_core STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Nucleo/Respuesta.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Nucleo/Registro.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Nucleo/CatalogoComandos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Nucleo/LineaComando.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Nucleo/NucleoCLI.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Validacion/ValidacionArgs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Proyectos/ResolucionProyectos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Proyectos/CarpetaDatos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Escena/ContextoEscena.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Escena/SerializacionEscena.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Escena/ParametrosEfecto.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosProyecto.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosRendimiento.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosDatos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosMotor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosControlEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosDiagnosticosTail.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Proyectos/LanzarMotor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosAgente.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscena.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaCanvas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaCanvasGrupo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenasProyecto.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaComun.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaTransform.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaCatalogo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaCamara.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaJerarquia.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaClonar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaComponentes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaLotes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaObjeto.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaScripts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaHistorial.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaInspeccion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaRender.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaRender3D.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaEstadisticas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaTilemap.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosEscenaUI.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Escena/ComandosPrefabs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosAssets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosShaders.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosBorrado.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosAssetsVista.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosPixelArt.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Mallas/ComandosMallas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosBatch.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Mallas/MallaObj.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Mallas/ThumbnailMalla.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosExportar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosAndroid.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosPapelera.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosScripts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosInputActions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosConfig.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosDiagnosticos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Archivos/ComandosArchivos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/Archivos/ComandosArchivosGestion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Comandos/ComandosComun.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/InterfazTui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Terminal/EntradaRespaldo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/AplicacionTui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Nucleo/AyudaComandos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/AplicacionTui_Chat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/AplicacionTui_ChatPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/AplicacionTui_Sesiones.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/AplicacionTui_Subagentes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/AplicacionTui_Documentos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/AplicacionTui_EnCurso.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/ModeloChat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/MonitorChat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/MonitorSesion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Chat/FormatoChat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/AplicacionTui_Comandos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Configuracion/AplicacionTui_Configuracion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Configuracion/AplicacionTui_SelectorColor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Configuracion/SelectorColor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Terminal/PreferenciasTui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/AplicacionTui_Core.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/ModelosHF/AplicacionTui_ModelosHF.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/ModelosHF/AplicacionTui_ModelosHF_Logic.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/ModelosHF/AplicacionTui_ModelosHF_Locales.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/ModelosHF/AplicacionTui_ModelosHF_Panel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/AplicacionTui_Nav.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/AplicacionTui_Raton.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/AplicacionTui_Portapapeles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Vistas/AplicacionTui_Render.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Vistas/AplicacionTui_RenderAyuda.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Vistas/AplicacionTui_Toast.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Terminal/TerminalStty.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Tui/Terminal/UtilTui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Auditoria.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Harness.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Silvy.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/ChatInteractivo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Config/LlmConfig.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Config/LlmConfig_Json.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Cliente/LlmGateway.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Cliente/LlmGateway_Stream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/ToolRegistry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Herramientas/EngineToolFactory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/AgentLoop.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/AgentLoop_Herramientas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/AgentLoop_Continuidad.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/PlanTrabajo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/AgentLoop_Aclaraciones.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/SeparadorPensamiento.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/ToolCallSanitizer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Bucle/PromptToolParser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Config/LlmTypes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/HuggingFace/HfApi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/HuggingFace/HfApi_Parseo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/HuggingFace/HfApi_Consultas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/HuggingFace/HfApi_Descarga.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/LocalInference.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/LocalInference_Descarga.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/LocalInference_Servidor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/ArchivoModeloGguf.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Cliente/HttpDescarga.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/LlamaBinarios.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/LlamaBinarios_Release.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Local/RegistroServidor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Util/Clipboard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Util/LogCrash.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Util/Metricas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Silvy_Llm.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/IndiceBm25.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/BaseConocimiento.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/GuiasAgente.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/Lenguajes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/GuiaScripts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/GuiaJuegos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Conocimiento/GuiasEjecutables.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Documentos/ExtractorTexto.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Documentos/ExtractorTexto_Pdf.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Documentos/AlmacenVectores.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Documentos/Embeddings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Documentos/BaseDocumentos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Documentos/HerramientaDocumentos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Herramientas/HerramientasConocimiento.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Herramientas/PerfilesHerramientas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Herramientas/EsquemasHerramientas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Tareas/TareaAgente.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM/Cliente/AsignadorTuneles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Subagentes/PlantillasAgente.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Subagentes/GestorSubagentes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Subagentes/HerramientaSubagentes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/Sesiones/SesionChat.cpp
)

# Raíz del motor: submódulo directo o checkout obtenido por FetchContent.
if(FUNSHI_ENGINE_SOURCE_DIR AND EXISTS "${FUNSHI_ENGINE_SOURCE_DIR}/FunshiEngineGL/CMakeLists.txt")
    set(FUNSHI_ENGINE_ROOT "${FUNSHI_ENGINE_SOURCE_DIR}")
elseif(DEFINED funshi_engine_SOURCE_DIR)
    set(FUNSHI_ENGINE_ROOT "${funshi_engine_SOURCE_DIR}")
else()
    set(FUNSHI_ENGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/extern/FunshiEngine")
endif()

target_include_directories(funshi_cli_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Agente/LLM
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Util
    ${FUNSHI_ENGINE_ROOT}/FunshiEngineGL/src
    ${FUNSHI_ENGINE_ROOT}/FunshiEngineGL/External
    ${ftxui_SOURCE_DIR}/src
)

# Windows: windows.h (que entra por curl y por las APIs de procesos) define
# macros como ERROR, RGB, min y max que chocan con enums y con FTXUI. La CLI no
# usa GDI, asi que se excluye; los sockets del sondeo de puertos son de Winsock.
if(WIN32)
    target_compile_definitions(funshi_cli_core PUBLIC NOGDI NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(funshi_cli_core PUBLIC ws2_32)
endif()

# Version de la CLI: sale de project(... VERSION) y va en una cabecera generada
# (FUNSHI_VERSION en VersionCLI.h), no en una definicion de compilacion: una
# definicion entra en la linea de todos los archivos y cada cambio de version
# recompilaba la CLI entera. configure_file no reescribe la cabecera si no cambio.
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/VersionCLI.h.in"
               "${CMAKE_CURRENT_BINARY_DIR}/generado/VersionCLI.h" @ONLY)
target_include_directories(funshi_cli_core PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/generado")
# Guardia: un archivo que usa FUNSHI_VERSION sin incluir la cabecera caeria en
# silencio a su valor de reserva ("0.0.0").
file(GLOB_RECURSE _cli_fuentes_version
     "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
     "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
foreach(_fuente IN LISTS _cli_fuentes_version)
    # Uso en codigo: la macro sin "/" antes en la linea (excluye comentarios).
    file(STRINGS "${_fuente}" _usa REGEX "^[^/]*FUNSHI_VERSION([^_A-Za-z0-9]|$)")
    if(_usa)
        file(STRINGS "${_fuente}" _incluye REGEX "#include \"VersionCLI.h\"")
        if(NOT _incluye)
            message(FATAL_ERROR "${_fuente} usa FUNSHI_VERSION sin #include \"VersionCLI.h\"")
        endif()
    endif()
endforeach()
if(EXISTS "${FUNSHI_ENGINE_ROOT}/FunshiEngineGL/src/Configuracion/Proyecto/RegistroProyectos.cpp")
    target_compile_definitions(funshi_cli_core PUBLIC FUNSHI_CLI_TIENE_REGISTRO_PROYECTOS=1)
endif()

target_link_libraries(funshi_cli_core PUBLIC
    funshi_project_core
    funshi_diagnostics_core
    ftxui::screen
    ftxui::dom
    ftxui::component
    ${CURL_LIBRARIES}
    ${OPENSSL_SSL_LIBRARIES}
    ${OPENSSL_CRYPTO_LIBRARIES}
)

# El motor llega como target `funshi_engine` que construye el submódulo: es
# la única forma de que las cabeceras y la biblioteca sean del mismo commit.
target_link_libraries(funshi_cli_core PUBLIC funshi_engine)
# glslang: asset.shader.validate.
target_link_libraries(funshi_cli_core PRIVATE glslang::glslang glslang::glslang-default-resource-limits)
# miniz (del submódulo): codifica los PNG que genera asset.create.
target_link_libraries(funshi_cli_core PUBLIC funshi_miniz)
# Generadores de assets provenientes de FunshiEngineAssets.
target_link_libraries(funshi_cli_core PUBLIC FunshiEngine::Assets)

if(GLFW3_FOUND)
    target_link_libraries(funshi_cli_core PUBLIC glfw)
endif()
target_link_libraries(funshi_cli_core PUBLIC OpenGL::GL)

target_link_libraries(funshi_cli_core PUBLIC
    BulletDynamics
    BulletCollision
    LinearMath
)
if(assimp_FOUND)
    target_link_libraries(funshi_cli_core PUBLIC assimp::assimp)
else()
    target_link_libraries(funshi_cli_core PUBLIC assimp)
endif()

# El ejecutable es solo main.cpp: todo lo demás vive en funshi_cli_core, que
# también enlazan las pruebas del agente (agente-tests).
add_executable(FunshiCLI ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
target_link_libraries(FunshiCLI PRIVATE funshi_cli_core)

# En Windows con MinGW (MSYS2), las DLL de runtime no llegan al directorio de
# salida por si solas: las del compilador (libstdc++, gcc, pthread) y las de las
# bibliotecas instaladas con pacman (curl, OpenSSL, assimp, glfw, bullet y las
# que ellas cargan) viven en el bin del compilador. Sin ellas el .exe solo
# arranca desde la terminal de MSYS2. Despues de cada compilacion,
# cmake/CopiarDependenciasMinGW.cmake lee los imports del ejecutable, sigue las
# dependencias de cada DLL y copia junto al .exe las que encuentra en ese bin
# (antes habia una lista fija que no traia curl ni OpenSSL).
set(FUNSHI_SCRIPT_DLL_MINGW ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopiarDependenciasMinGW.cmake)
function(funshi_copiar_dll_mingw objetivo)
    if(NOT (WIN32 AND MINGW))
        return()
    endif()
    get_filename_component(bin_compilador "${CMAKE_CXX_COMPILER}" DIRECTORY)
    add_custom_command(TARGET ${objetivo} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
                -DEJECUTABLE=$<TARGET_FILE:${objetivo}>
                -DDESTINO=$<TARGET_FILE_DIR:${objetivo}>
                -DDIRECTORIOS=${bin_compilador}
                -DOBJDUMP=${CMAKE_OBJDUMP}
                -P ${FUNSHI_SCRIPT_DLL_MINGW}
        COMMENT "Copiando las DLL de MinGW junto a ${objetivo}"
        VERBATIM)
endfunction()
funshi_copiar_dll_mingw(FunshiCLI)

enable_testing()
add_executable(cli-tests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/CliTests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliComun.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliBasicas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliAisladas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliBorrado.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliDiagnosticos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliAssets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliLotes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliInspeccion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCli3D.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliControlEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliMallas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliCarpetaDatos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliDatos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliEscenaMotor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliTilemap.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliProductividad.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/PruebasCliMultiEscenaCanvas.cpp
)
# TempPruebas.h puede vivir en tests/ o en .local/tests/ según el checkout del motor.
set(FUNSHI_ENGINE_TESTS_DIR "${FUNSHI_ENGINE_ROOT}/tests")
if(NOT EXISTS "${FUNSHI_ENGINE_TESTS_DIR}/TempPruebas.h" AND EXISTS "${FUNSHI_ENGINE_ROOT}/.local/tests/TempPruebas.h")
    set(FUNSHI_ENGINE_TESTS_DIR "${FUNSHI_ENGINE_ROOT}/.local/tests")
endif()

# Socket UDP del motor (sin dependencias): el editor falso de editor.*.
target_sources(cli-tests PRIVATE ${FUNSHI_ENGINE_ROOT}/FunshiEngineGL/src/Red/SocketUdp.cpp)
if(WIN32)
    target_link_libraries(cli-tests PRIVATE ws2_32)
endif()
target_include_directories(cli-tests PRIVATE
    ${FUNSHI_ENGINE_ROOT}/FunshiEngineGL
    ${FUNSHI_ENGINE_ROOT}/FunshiEngineGL/src
    # JSON vendoriado del motor: el test parsea las respuestas del CLI.
    ${FUNSHI_ENGINE_ROOT}/FunshiEngineGL/External
    ${FUNSHI_ENGINE_TESTS_DIR}
)
add_test(NAME cli-tests COMMAND cli-tests)
set_tests_properties(cli-tests PROPERTIES TIMEOUT 180)
funshi_copiar_dll_mingw(cli-tests)

# Pruebas del agente sin modelo real: RAG, herramientas, subagentes y
# sesiones, con un gateway falso que sigue un guion.
add_executable(agente-tests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/AgenteTests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasConocimiento.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasSubagentes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasSesiones.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasMonitor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasPreferencias.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasUsoComandos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasDocumentos.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasTareas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasTuneles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasChat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/agente/PruebasContinuidad.cpp
)
target_link_libraries(agente-tests PRIVATE funshi_cli_core)
add_test(NAME agente-tests COMMAND agente-tests)
set_tests_properties(agente-tests PROPERTIES TIMEOUT 180)
funshi_copiar_dll_mingw(agente-tests)
