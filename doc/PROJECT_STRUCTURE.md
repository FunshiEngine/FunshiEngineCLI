# Estructura del Proyecto — Funshi CLI

Funshi CLI es el front-end de línea de comandos del motor FunshiEngineGL. El
motor (y toda su API interna) vive en un repositorio aparte
([FunshiEngineOpenGL](https://github.com/FunshiEngine/FunshiEngineOpenGL)) y se
consume aquí como **submódulo** en `extern/FunshiEngine`. Este repositorio
contiene solo el front-end CLI y su núcleo de lógica reutilizable.

## Arquitectura por capas

El código está separado en capas para que una futura app de escritorio pueda
reutilizar toda la lógica sin pasar por stdin/stdout. La regla que sostiene el
diseño: **el núcleo no toca stdout ni `argv`**; esa responsabilidad es del
front-end.

```
FunshiEngineCLI/
├── CMakeLists.txt            # Build único (CLI + tests) contra el submódulo del motor
├── README.md · AGENTS.md
├── doc/                      # Documentación (ver doc/README.md)
│   ├── ARQUITECTURA.md       #   capas, módulos, flujos, decisiones
│   ├── PROJECT_STRUCTURE.md  #   este archivo
│   ├── MANUAL_DE_USO.md      #   referencia de comandos y de la TUI
│   └── uml/                  #   diagramas Mermaid (es / eng)
├── extern/FunshiEngine/      # Submódulo: motor FunshiEngineGL (trae FunshiEngineAssets anidado)
├── tests/                    # cli-tests (binario de punta a punta) y agente-tests
│   ├── CliTests.cpp          #   main
│   ├── PruebasCli.h          #   CHECK, utilidades y grupos
│   ├── PruebasCliComun.cpp   #   ejecutar el binario y leer respuestas
│   ├── PruebasCliBasicas.cpp #   help / version / id / recorrido de proyecto
│   ├── PruebasCliAisladas.cpp#   config, escena, archivos y agente en carpeta aislada
│   └── agente/               #   agente-tests: RAG, herramientas, subagentes y sesiones
│                             #   con un modelo falso (GatewayGuion)
└── src/
    ├── main.cpp              # Front-end: argv → Solicitud → stdout (o --tui / --chat)
    ├── Nucleo/               # Núcleo agnóstico del transporte
    │   ├── Solicitud.h       #   petición (comando, args, id, proyecto)
    │   ├── Respuesta.h/.cpp  #   Respuesta + código de salida (ResultadoComando)
    │   ├── CatalogoComandos.*#   enum class ComandoCLI + mapeo texto <-> enum
    │   ├── Registro.*        #   registro de errores (uso vs operacional)
    │   ├── NucleoCLI.*       #   ejecutarSolicitud(): dispatch exhaustivo por enum
    │   ├── AyudaComandos.*   #   ayuda de cada comando (TUI y base de conocimiento)
    │   └── LineaComando.*    #   sintaxis `cmd clave=valor` → argumentos JSON
    ├── Validacion/           # Validación de argumentos por tabla de requisitos
    ├── Proyectos/            # Resolución de proyectos por nombre/ruta
    ├── Escena/               # ContextoEscena (RAII) y serialización a JSON
    ├── Comandos/             # Un manejador por dominio de comando
    │   ├── ComandosComun.*   #   resolverProyectoDesdeArgs / rutaSegura
    │   ├── ComandosProyecto.*·ComandosConfig.*·ComandosAssets.*·ComandosShaders.*
    │   ├── ComandosScripts.*·ComandosDiagnosticos.*·ComandosAgente.*
    │   ├── ComandosBorrado.* #   scene.object.delete/objects.delete / script.delete / asset.list / asset.delete
    │   ├── ComandosPapelera.* #  trash.list / trash.restore / trash.empty (<proyecto>/Memory/papelera)
    │   ├── Archivos/         #   project.src.* / dir.import / fs.create / file.create
    │   └── Escena/           #   scene.* (consultas, transform, jerarquía, clonar,
    │                         #   componentes, objeto, scripts, historial + Interno.h)
    ├── Agente/               # Agente Silvy
    │   ├── Silvy.*           #   enruta: '/comando' → CLI, texto → LLM
    │   ├── Silvy_Llm.cpp     #   arma cada pedido: bucle, herramientas, RAG, subagentes
    │   ├── Harness.*         #   ejecuta solicitudes del agente y audita
    │   ├── Auditoria.*       #   registro de lo que hizo el agente
    │   ├── ChatInteractivo.* #   chat de línea (sin TUI)
    │   ├── Conocimiento/     #   RAG: IndiceBm25, BaseConocimiento, GuiasAgente,
    │   │                     #   Lenguajes (extensiones y archivos del motor),
    │   │                     #   GuiaScripts (estructura y validación de scripts)
    │   ├── Subagentes/       #   PlantillasAgente (instrucciones), GestorSubagentes,
    │   │                     #   HerramientaSubagentes (lanzar_subagentes)
    │   ├── Sesiones/         #   SesionChat + AlmacenSesiones (<config>/sesiones/)
    │   ├── Tareas/           #   TareaAgente: objetivo y cierre de cada pedido (contexto del siguiente)
    │   ├── Documentos/       #   RAG de documentos: ExtractorTexto (+_Pdf), AlmacenVectores
    │   │                     #   (FVDB), Embeddings (cliente + servidor Qwen3), BaseDocumentos,
    │   │                     #   HerramientaDocumentos (buscar_documentos)
    │   └── LLM/
    │       ├── Config/       #   LlmConfig (persistencia, rutas) · LlmTypes (mensajes, eventos)
    │       ├── Cliente/      #   LlmGateway (OpenAI-compatible + SSE) · HttpDescarga (cURL)
    │       │                 #   · AsignadorTuneles (un slot del servidor por sesión)
    │       ├── Bucle/        #   AgentLoop (+ _Herramientas, _Aclaraciones) · ToolRegistry · ToolCallSanitizer
    │       │                 #   · PromptToolParser · SeparadorPensamiento (<think>)
    │       ├── Herramientas/ #   EngineTool* (comandos del motor como tools) + fábrica,
    │       │                 #   buscar_comandos / ejecutar_comando, perfiles
    │       ├── HuggingFace/  #   HfApi (búsqueda, metadatos, descarga) · HfTypes
    │       └── Local/        #   LocalInference (modelos + llama-server) · LlamaBinarios
    │                         #   · RegistroServidor (PID) · ArchivoModeloGguf
    ├── Tui/                  # Interfaz de terminal (FTXUI)
    │   ├── InterfazTui.*     #   ejecutarTui(): ciclo de vida de la pantalla
    │   ├── AplicacionTui.h   #   componente principal (estado de toda la TUI)
    │   ├── AplicacionTui*.cpp#   Core, Nav, Comandos, Raton (selección) y Portapapeles
    │   ├── Chat/             #   sección Chat Silvy: ModeloChat (sesiones, mensajes,
    │   │                     #   subagentes) · MonitorChat/MonitorSesion (eventos →
    │   │                     #   mensajes) · FormatoChat (llamadas, código) · panel,
    │   │                     #   sesiones y vista de subagentes · EnCurso (mensajes
    │   │                     #   durante el razonamiento, editar/eliminar mensajes)
    │   ├── ModelosHF/        #   sección Modelos (descargados, búsqueda, instalación)
    │   ├── Configuracion/    #   sección Configuración (rutas, idioma, colores, documentos)
    │   │                     #   y SelectorColor (cuadro saturación/brillo + slider de tono)
    │   ├── Vistas/           #   dibujo: barras, paneles, ayuda, toast
    │   └── Terminal/         #   tema, PreferenciasTui (paleta e idioma), utilidades de
    │                         #   texto, entrada de respaldo, stty
    └── Util/                 # Clipboard (sistema + OSC 52) · Metricas (FUNSHI_PERF)
```

Convención: ningún archivo de `src/` o `tests/` supera ~350 líneas; cuando un
módulo crece se parte por responsabilidad (`Modulo_Parte.cpp`) y lo compartido
entre partes va a un `ModuloInterno.h` que no se incluye fuera del módulo.

## Flujo de una solicitud

1. **`main.cpp`** parsea `argv` (`--request`, `--request-file`, `--project`,
   `--tui`), lee el JSON de la solicitud (stdin o archivo) y construye un
   `Solicitud`. Con `--tui` en vez de solicitar JSON, llama a
   `funshi::ejecutarTui()` (`Tui/InterfazTui.cpp`).
2. Llama a **`funshi::ejecutarSolicitud(solicitud)`** (`Nucleo/NucleoCLI.cpp`).
3. El dispatcher hace un `switch` exhaustivo sobre el `enum class ComandoCLI`
   y delega al handler del dominio correspondiente (`src/Comandos/...`).
4. Cada handler valida sus argumentos (`Validacion/`), resuelve el proyecto si
   hace falta (`Proyectos/`), ejecuta la operación y devuelve un
   `ResultadoComando` (respuesta + código de salida).
5. **`main.cpp`** escribe la respuesta a stdout y devuelve el código de salida.

La TUI da los mismos pasos 2 a 4 construyendo la `Solicitud` desde su
interfaz y presentando cada `ResultadoComando` en pantalla; el camino JSON de
stdin/stdout es un front-end más sobre el mismo núcleo.

## Decisiones de diseño

- **Núcleo agnóstico del transporte.** `ejecutarSolicitud()` no imprime nada.
   El resultado viaja en un `ResultadoComando` (una `Respuesta` más el código
   de salida). Esto es lo que permite reutilizar la lógica desde una UI.
- **Catálogo cerrado de comandos.** Cada comando es un valor de
   `enum class ComandoCLI` (`Nucleo/CatalogoComandos.h`). El `switch` de
   dispatch es exhaustivo, de modo que el compilador avisa al agregar un valor
   sin cubrir. El mapa texto <-> enum vive en un solo lugar.
- **Validación por tabla.** Cada comando declara sus argumentos como una tabla
   de `RequisitoArg` (nombre, obligatoriedad, tipo) y la validación es una sola
   función. Un comando nuevo agrega su fila en vez de repetir
   `if (!argumentos.contains(...))` a mano.
- **Contexto de escena RAII.** `ContextoEscena` construye el mismo armazón que
   el editor (registro, física, eventos, assets, controlador, serializador) y lo
   destruye en orden inverso al salir. Los comandos de escena lo usan en vez de
   armar el contexto a mano, así todos comparten una sola vía de carga.
- **Política de registro centralizada.** `Nucleo/Registro.h` distingue entre
   error de uso (solo se comunica al cliente) y error operacional (también se
   registra en el historial compartido que consulta la GUI del motor).
- **La TUI consume el núcleo, no stdout.** `funshi::ejecutarTui()`
   (`Tui/InterfazTui.cpp`) construye sus `Solicitud` y presenta sus
   `ResultadoComando` sin pasar por stdin/stdout. FTXUI (v7.0.3, MIT) llega
   como dependencia con `FetchContent` y tag fijo en `CMakeLists.txt`.
   glslang (16.7.0, BSD-3 en su mayor parte) llega igual y va compilado dentro
   de la CLI para `asset.shader.validate`: el Hub no instala nada aparte.
- **La TUI se organiza en cinco piezas.** Barra superior, panel lateral de
   dominios, panel central con los datos de la sección, caja de comandos y
   barra de estado. La caja de comandos es un `ftxui::Input` que la propia
   interfaz enfoca y desenfoca (`ActiveChild()` decide cuál tiene el foco), de
   modo que el panel y la entrada nunca compiten por las teclas.
- **El comando se ejecuta de forma síncrona.** `Enter` se atiende dentro de
   `OnEvent` en vez de apoyarse en `on_enter` del input: FTXUI difiere ese
   callback a la cola de tareas, con lo que el comando se ejecutaría con el
   texto ya modificado si más teclas llegaran en el mismo lote.
- **El texto se mide en columnas, no en bytes.** `recortar()` y la línea de
   atajos usan `ftxui::string_width`, que cuenta celdas de pantalla, para que
   un texto con acentos o flechas no se corte a media palabra. La línea de
   atajos tiene tres variantes y se usa la primera que cabe en el ancho de la
   terminal.
- **La TUI lee teclas aun sin consola de Windows.** `EntradaRespaldo`
   (`Tui/Terminal/EntradaRespaldo.cpp`) clasifica la entrada con
   `clasificarEntradaTui()`: en consola nativa las teclas las lee FTXUI con la
   API de consola; en un pty de MSYS2 o Git Bash, donde esa API no está
   disponible, el módulo aplica modo crudo con `stty` y traduce los bytes con
   el parser interno de FTXUI, de modo que ambas rutas producen los mismos
   eventos. Sin terminal interactiva, la TUI no arranca y `main.cpp` responde
   `tui_terminal_unavailable` (código de salida 2).

## Relación con el motor

- **`extern/FunshiEngine`** es un submódulo apuntando al motor
  (`FunshiEngine/FunshiEngineOpenGL`, rama `develop`).
- El CMake del CLI fija `BUILD_ENGINE=ON`, `BUILD_FUNSHI_CLI=OFF`,
  `BUILD_RUNTIME=ON` y `ENABLE_ASAN=OFF` antes de `add_subdirectory`: el motor
  se compila desde el submódulo y aporta los targets `funshi_engine`,
  `funshi_project_core` y `funshi_diagnostics_core`. Con `BUILD_RUNTIME=ON`
  el motor construye solo su biblioteca: el ejecutable del editor y las
  pruebas headless del motor pertenecen a su propio repositorio.
- La CLI enlaza contra ese mismo `funshi_engine` del submódulo, de modo que
  las cabeceras con las que compila y la biblioteca que enlaza salen siempre
  del mismo commit. Enlazarlas desde builds distintos rompe el proceso: los
  structs que cruzan la frontera (por ejemplo `ConfigPersistence::Proyecto`,
  que se devuelve por valor) tienen layouts distintos y corrompen la memoria
  al liberarse.
- **`FunshiEngineAssets`** llega como submódulo anidado dentro de
  `extern/FunshiEngine/FunshiEngineGL/External/FunshiEngineAssets` y aporta la
  librería estática `FunshiEngine::Assets` (`funshi_assets`), garantizando que
  motor y CLI usen exactamente el mismo commit.
- La CLI consume la API interna del motor (proyectos, escenas, assets, scripts,
  diagnósticos). Si esa API cambia, hay que actualizar el submódulo y
  reconstruir la CLI.

## Compatibilidad multiplataforma

El CLI funciona en **Linux y Windows**, igual que el motor. Las rutas se manejan
con `std::filesystem` (separador nativo), y el código que diverge por plataforma
usa guardas `#ifdef _WIN32`. El binario se nombra `FunshiCLI.exe` en Windows y
`FunshiCLI` en Linux; los tests resuelven el nombre según la plataforma.
