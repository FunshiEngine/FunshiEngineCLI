# Manual de Uso — Funshi CLI

Funshi CLI ejecuta operaciones del motor FunshiEngineGL mediante solicitudes
JSON, sin abrir el editor gráfico. Sirve para automatizar la creación de
proyectos, la gestión de escenas y objetos, la importación de assets, la
compilación de scripts y la consulta del registro de diagnósticos.

La CLI es un front-end delgado sobre un núcleo de lógica reutilizable
(`src/Nucleo`), de modo que hoy se invoca por línea de comandos y en el
futuro una app de escritorio podrá llamar al mismo núcleo sin pasar por
stdin/stdout. Ver [PROJECT_STRUCTURE.md](PROJECT_STRUCTURE.md) para el detalle
de la arquitectura.

## Compilar

La CLI se clona con su submódulo del motor (que incluye `FunshiEngineAssets` de
forma recursiva) y se compila con CMake:

```bash
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

El ejecutable queda en `build/FunshiCLI` (Linux) o `build/FunshiCLI.exe`
(Windows).

> Nota: tanto el motor (`extern/FunshiEngine`) como la librería de generación e
> inspección de assets (`FunshiEngineAssets`, submódulo anidado del motor) se
> compilan mediante `add_subdirectory` y se enlazan estáticamente en
> `FunshiCLI`. Cabeceras y bibliotecas salen siempre de los commits fijados en
> los submódulos, así que no hace falta mantener builds aparte. Si actualizás
> los submódulos (`git submodule update --init --recursive`), reconstruí la CLI
> entera. Por defecto, los datos se comparten bajo `FUNSHI_HOME`
> (`~/.local/share/FunshiEngine` en Linux, `%LOCALAPPDATA%\FunshiEngine` en
> Windows).

> Nota (Windows): el build copia junto al ejecutable las DLLs de runtime que
> necesita al arrancar, tomadas del directorio del compilador (en MSYS2,
> `C:\msys64\mingw64\bin`): toolchain MinGW-w64 (`libstdc++-6`,
> `libgcc_s_seh-1`, `libwinpthread-1`), motor (`libassimp-6`, `glfw3`, las de
> Bullet) y dependencias de assimp (`libminizip-1`, `zlib1`, `libbz2-1`). En
> `build/` la CLI funciona así desde cualquier terminal (MINGW64, UCRT64,
> PowerShell, cmd) sin preparar el PATH. Si copiás el ejecutable a otra
> carpeta, llevate también esas DLLs: sin ellas el proceso termina en el
> arranque sin imprimir nada —en shells MSYS2 se ve `error while loading
> shared libraries: libassimp-6.dll: ...` y el exit code es `0xC0000135`.

## Ayuda, versión e invocación directa

```bash
FunshiCLI help     # texto de ayuda en prosa
FunshiCLI version  # solo la versión, una por línea
```

Ambos también existen como solicitud JSON (`{"command":"help"}` y
`{"command":"version"}`), que devuelven la respuesta estructurada.

Además de `--request` y `--request-file`, cualquier comando del catálogo puede
invocarse **directamente** con argumentos `clave=valor` (misma sintaxis que la
caja de comandos de la TUI):

```bash
FunshiCLI --project Pong scene.ui.layout name=MenuHUD width=1604 height=720
FunshiCLI --project Pong asset.audio.info path=Sonidos/rebote_paleta.wav
FunshiCLI android.devices
FunshiCLI android.logcat tags='["FunshiEngine","FunshiAudio"]' lines=40
```

## Interfaz TUI

`FunshiCLI --tui` abre una interfaz interactiva a pantalla completa que se
ajusta al tamaño de la terminal. No admite `--request` ni `--request-file`:
construye sus propias solicitudes contra el mismo núcleo que la CLI JSON.

La pantalla tiene **seis pestañas** en el panel lateral (navegables con `←`/`→`/`Tab`):

1. **Proyectos** — lista y selección de proyecto activo
2. **Escena** — objetos, jerarquía, componentes
3. **Scripts** — listado y compilación
4. **Diagnósticos** — registro de eventos del proyecto activo
5. **Chat Silvy** — agente conversacional unificado
6. **Modelos HF** — explorador nativo de Hugging Face

Cada pestaña tiene:

- **Barra superior**: versión de la CLI, directorio de trabajo y proyecto
  activo. En pestañas 5 y 6 muestra también el **estado LLM**:
  - `🟢 LOCAL: <modelo>` — servidor local corriendo (llama.cpp)
  - `🔵 REMOTE` — endpoint remoto configurado (Ollama, LM Studio, etc.)
  - (sin indicador) — modo solo CLI
- **Panel lateral**: lista de secciones + proyecto activo
- **Panel central**: datos de la sección (o chat / buscador de modelos)
- **Caja de comandos** (pie): **oculta en Chat Silvy y Modelos HF**;
  en las otras 4 pestañas permite escribir comandos del catálogo (`/project.list`, etc.)
- **Barra de estado**: desenlace de la última operación + atajos contextuales

### Teclas globales (panel lateral con foco)

| Tecla                | Acción                                   |
|----------------------|------------------------------------------|
| `↑` / `↓`            | navegar la lista de la sección actual    |
| `RePág` / `AvPág`    | recorrer la lista de una página           |
| `Inicio` / `Fin`     | ir al primer o al último elemento        |
| `←` / `→` / `Tab`    | cambiar de sección (recarga sus datos)   |
| `Enter`              | en Proyectos: fija el proyecto activo    |
| `r`                  | recargar la sección actual               |
| `/`                  | enfoca la caja de comandos (pestañas 1-4) o la caja de búsqueda/chat (pestañas 5-6) |
| `?`                  | ayuda contextual                         |
| `q` / `Esc` / `Ctrl+C` | salir de la TUI                         |

### Pestaña 5 — Chat Silvy

Agente conversacional que unifica **comandos CLI** y **lenguaje natural (LLM)**.

**Entrada**: caja de chat en el panel central (enfocada con `/`).

| Escribe | Comportamiento |
|---|---|
| `/project.list` | **CLI directo** — ejecuta el comando del catálogo al instante |
| `crear proyecto MiJuego 2d` | **LLM** — el modelo razona, elige tool `project.create` y la ejecuta |
| `listar escenas del proyecto activo` | **LLM** — encadena `scene.list` con el proyecto actual |
| `diagnosticos` | **LLM** — ejecuta `diagnostics.list` |

**Indicador de modo** (cabecera del panel central):
- `[CLI]` — sin LLM configurado, o último comando fue `/...`
- `[LOCAL: modelo]` — LLM local activo (ej. `[LOCAL: Qwen2.5-7B-Instruct-Q4_K_M.gguf]`)
- `[REMOTE]` — endpoint remoto activo

**Teclas en Chat Silvy**:
| Tecla | Acción |
|---|---|
| `/` | Enfoca la caja de chat |
| `↑` / `↓` | Historial de órdenes propias |
| `RePág` / `AvPág`, `Ctrl+↑` / `Ctrl+↓`, rueda del ratón | Recorren la conversación |
| `↑` / `↓`, `Inicio` / `Fin` (chat sin foco, tras `Esc`) | Recorren la conversación, línea a línea o hasta un extremo |
| `Enter` | Ejecuta la orden escrita |
| `Ctrl+N` | Sesión nueva |
| `Ctrl+←` / `Ctrl+→` (o `Ctrl+P` / `Ctrl+O`) | Sesión anterior / siguiente |
| `Ctrl+X` | Cancela la respuesta en curso de esta sesión |
| Clic en una acción | Muestra (o vuelve a ocultar) sus argumentos y su resultado completos |
| Clic en un subagente | Abre su vista: la tarea que recibió y todo lo que hizo |
| `Esc` | En la vista de un subagente, vuelve a la conversación; si no, al panel lateral |

#### Monitorear lo que hace Silvy

La conversación muestra, en el orden en que ocurren, todos los pasos de cada
pedido:

| Línea | Qué es |
|---|---|
| `· documentación recuperada: …` | Comandos y guías que el RAG le pasó al modelo para este pedido |
| `· ronda 2 · 3.4 s (1.er token 1.2 s) · 840 → 56 tokens` | Cada consulta al modelo: mientras espera dice «esperando al modelo»; al terminar, el tiempo y los tokens de entrada → salida |
| `Piensa …` | El razonamiento del modelo: lo que escribió antes de usar una herramienta y, en modelos que razonan (Qwen3, DeepSeek-R1…), su razonamiento interno, que no se guarda en el historial. Se muestra plegado en dos líneas («… N líneas más · clic para ver el razonamiento»): un clic lo despliega entero y otro lo vuelve a plegar |
| `Acción ⟳ / ✔ / ✘ …` | Cada herramienta o comando, con sus argumentos (en amarillo mientras corre; verde si salió bien, rojo si falló) y las primeras líneas del resultado. Con un clic se ven completos |
| `┌ Jugador.java · Java (.java) · Script Java del motor · 24 líneas` | El archivo que escribe una acción: nombre, lenguaje y extensión, cómo lo trata el motor, ruta, el **resumen** que escribió Silvy sobre su contenido, un aviso si el lenguaje no es un script que el motor ejecute (solo `.java` y `.cpp`) y el código completo (más de 60 líneas se recortan: un clic lo muestra entero) |
| `Subag. ⟳ 1/2 título · perfil … · 3 acciones` | Un subagente: su avance y la acción que está haciendo ahora; al terminar, el resultado de su informe |
| `· Cancelado`, `· Error del modelo…` | Cortes y errores |

**Escribirle mientras piensa**: si envías un mensaje mientras Silvy procesa,
aparece la fila «A: agregar a lo que está pensando · E: encolar · Esc: seguir
editando».

- `A` lo suma al pedido en curso: Silvy lo recibe en su próxima ronda, junto
  con la documentación de lo que pide (y, si estaba por terminar, hace una
  ronda más para atenderlo). Se ve como `Tú +`.
- `E` lo deja en cola: se envía solo cuando termine.
- `Esc` lo devuelve a la entrada para seguir editándolo.

Si terminó mientras elegías, se envía como un pedido nuevo.

**Editar o eliminar un mensaje tuyo**: con un clic sobre él aparece «E editar ·
D eliminar · Esc cancelar». Las dos opciones cancelan lo que Silvy esté
haciendo, borran ese mensaje y todo lo que vino después (del chat y de lo que
el modelo recuerda, incluida la tarea) y vacían la cola; al editar, el texto
queda en la entrada para corregirlo y volver a enviarlo. Lo que Silvy ya hizo
en el proyecto (objetos, archivos) no se deshace.

Mientras miras más arriba, lo que llega no mueve la vista; la cabecera avisa
«↓ más abajo» y `AvPág`, la rueda o `Fin` vuelven al final. Al enviar una
orden la vista vuelve al final.

**Vista de un subagente**: con un clic en su línea, o con `/sub N`, el panel
pasa a mostrar su trabajo: primero la **tarea** que recibió (título, perfil de
herramientas, instrucciones y contexto), después su razonamiento, sus acciones
con resultado y su informe final. Si todavía trabaja, se ve en vivo. `Esc` o
`/volver` regresan a la conversación. La vista de cada subagente se guarda con
la sesión.

| Orden | Acción |
|---|---|
| `/subs` | Lista los subagentes de esta sesión |
| `/sub N` | Abre la vista del subagente N |
| `/volver` | Regresa a la conversación |

#### Sesiones

Cada sesión es una conversación independiente con Silvy: tiene su propio
historial (el modelo solo ve el de esa sesión), su proyecto activo y sus
mensajes. Con un modelo local, cada sesión va además por su propio **túnel**
hacia el servidor (un slot de llama-server con su caché): una sesión nunca
reaprovecha lo que el modelo calculó para otra. El servidor arranca con 2
slots y las sesiones hacen **cola**: si los dos están ocupados, cede el suyo la
sesión que entró primero, y su caché se guarda en disco
(`<carpeta de modelos locales>/slots/<sesión>.bin`). Cuando vuelves a esa
sesión, su caché se lee y se borra el archivo, y la que cede ahora guarda la
suya; así, al volver, Silvy no tiene que procesar de nuevo toda la
conversación (en las pruebas, el primer token pasó de unos 23 s a 6 s). La
conversación en sí nunca se pierde: está en la sesión. Cada caché guardada
ocupa cientos de MB, así que se conservan las 4 más recientes. Las pestañas bajo la cabecera muestran las sesiones; `⟳` marca las
que están procesando. **Varias sesiones pueden trabajar a la vez**: mientras
una procesa, puedes cambiar a otra y darle otra orden.

Se guardan solas en `<carpeta de config>/sesiones/<id>.json` y vuelven al
abrir la TUI. La primera orden le pone nombre a la sesión.

Órdenes de sesión (sin punto; las que llevan punto, como `/project.list`, siguen
siendo comandos de la CLI):

| Orden | Acción |
|---|---|
| `/nueva [título]` | Abre una sesión nueva |
| `/sesiones` | Lista las sesiones (● la actual) |
| `/sesion N` | Cambia a la sesión N |
| `/renombrar título` | Cambia el título |
| `/limpiar` | Vacía la conversación de esta sesión |
| `/borrar` | Borra la sesión (pide `/borrar confirmar`) |
| `/cancelar` | Corta la respuesta en curso |
| `/ayuda` | Muestra estas órdenes |

#### Scripts del motor

La base de conocimiento trae la guía **Scripts del motor**, armada con la
plantilla del propio motor: cómo es un script Java (`public class Nombre
implements Comportamiento` con `iniciar`/`actualizar`, el objeto como `long`, la
API `Nativo.*`) y uno C++ (`IScriptBehaviour`, `onStart`/`onUpdate`, la fábrica
`FUNSHI_CREAR_COMPORTAMIENTO`), con ejemplos y los nombres de las teclas. Cuando
Silvy escribe un `.java` o un `.cpp` en `src/`, se rechaza si no tiene esa
estructura (clase con otro nombre que el archivo, `package`, `main`, código de
otro motor, o un `.cpp` sin la fábrica): el error le muestra la plantilla
correcta para que lo rehaga.

#### Tareas

Cada mensaje que le das a Silvy es una **tarea**, y ella misma la abre y la
cierra:

- **Al empezar**, con la tarea anterior a la vista, escribe en una línea lo
  que debe hacer ahora; en el chat aparece como la nota `· Tarea: …`. Así
  pedidos como «ahora ponle física» o «agrégale un método» se entienden sobre
  lo que acaba de hacer.
- **Al terminar**, escribe lo que hizo (una línea por acción, con ids y rutas)
  y un resumen de qué había que hacer y cómo quedó (`· Resumen de la tarea: …`).
  Si no lo escribe en el formato esperado, o si ninguna herramienta salió
  bien, la lista se arma con las herramientas que ejecutó (así no queda
  registrado algo que no pasó).

Lo que recibe el modelo en cada pedido, además del historial y la
documentación, es esto (markdown en texto plano, el formato que mejor
respetan los modelos chicos):

```
## Tarea anterior
Lo que hice:
- Creé el objeto Cubo (id 1) en el proyecto Demo
Resumen: Había que crear Cubo; quedó con id 1.

## Tarea actual
ahora ponle un RigidBody
Ahora: agregar un RigidBody al objeto Cubo (id 1).
```

Cada tarea suma dos llamadas cortas al modelo (el objetivo y el cierre). La
tarea anterior se guarda con la sesión y `/limpiar` la borra.

#### Pedidos grandes: plan de trabajo y continuidad

Para un pedido de muchas partes (un juego entero), Silvy primero fija un
**plan** con la herramienta `plan_trabajo` (`{"pasos": [...]}`) y marca cada
paso al terminarlo (`{"hecho": N}`). Cada resultado de herramienta le recuerda
en qué va (`Plan: 2/6 hechos. Siguiente: 3. …`), así no repite lo hecho.

El turno no se corta a mitad de camino:

- si la respuesta llega **vacía**, si solo **anuncia** lo que va a hacer
  («Ahora voy a crear…») sin llamar a la herramienta, o si el **plan tiene
  pasos pendientes**, el bucle le manda un aviso automático y sigue (hasta 4
  avisos por pedido, 2 seguidos sin ninguna herramienta en medio; una
  respuesta que termina en pregunta cierra el turno);
- un **error reintentable** del modelo (tiempo agotado, servidor ocupado)
  repite la ronda hasta 2 veces, con una espera creciente;
- una **llamada repetida** que ya salió bien (la misma herramienta con los
  mismos argumentos justo después, una tercera vez, o una creación igual) no se
  ejecuta: el modelo recibe el resultado de entonces; tres repeticiones cortan
  el pedido;
- los **resultados viejos** de herramientas se achican en el historial (quedan
  los 4 últimos completos), así el contexto no crece con salidas ya usadas, y
  las líneas que el modelo repite seguidas se quitan de su respuesta;
- el tope es de 40 rondas; si se alcanza, la respuesta dice qué faltaba del
  plan y que se le puede pedir que siga.

La base de conocimiento trae las guías **Hacer un juego 2D completo** (qué ve
la cámara 2D, sprites de color, scripts de movimiento y choques, puntaje) y
**Juego Pong completo** (objetos, los scripts `Paleta.cpp` y `Pelota.cpp` listos
para compilar, teclas y cómo probarlo). Para ver un asset Silvy usa
`asset.info` y para crear sprites o sonidos simples, `asset.create`.

#### Qué sabe Silvy de los comandos (RAG)

Antes de cada pedido, Silvy busca en su base de conocimiento los comandos y
guías relevantes y se los pasa al modelo junto con el pedido. Así el modelo
conoce el nombre exacto, los argumentos y un ejemplo de cada comando que
necesita, sin tener los 48 en el contexto. Además puede:

- **`buscar_comandos`**: buscar documentación por su cuenta;
- **`ejecutar_comando`**: usar cualquier comando del catálogo, también los que
  no tienen herramienta propia (mover objetos, agregar componentes, listar
  `src/`…). Por seguridad no puede usar `diagnostics.clear`,
  `cli.config.set` ni `agente.procesar`: esos los ejecutas tú con `/comando`.
- **Borrar, con tu permiso**: antes de `scene.object.delete`, `scene.objects.delete`, `script.delete`,
  `asset.delete`, `project.src.delete` o `trash.empty` te pregunta qué va a
  borrar (lo borrado va a la papelera y puede recuperarlo con `trash.restore`) («⚠ Silvy
  quiere borrar el objeto «Barril» (id 3) y sus hijos…  S: sí · N: no»). Hasta
  que respondas espera; `N`, `Esc` o cancelar el pedido (Ctrl+X) cuentan como
  no, y entonces no lo vuelve a intentar salvo que se lo pidas. En el chat de
  línea (`--chat`) la pregunta es por la terminal.

La base incluye la ayuda de todos los comandos y guías de varios pasos
(crear un objeto con modelo 3D, dar física, agregar un script, sonido,
jerarquía, deshacer, errores de compilación…). **Puedes agregar tu propio
conocimiento**: archivos `.md` en `<carpeta de config>/conocimiento/`. Cada
encabezado `##` es un documento (por ejemplo, las convenciones de tu juego:
«todos los enemigos llevan el tag Malo y van bajo el objeto Horda»). Se
recargan solos al cambiar.

La base trae también la guía **Lenguajes, extensiones y archivos del motor**:
los lenguajes de programación y formatos con sus extensiones, los archivos
que reconoce el motor (se arma con la clasificación del propio motor, así que
sigue sus cambios), que los scripts del motor son solo Java (`.java`) y C++
(`.cpp`), y que el motor reconoce `.fnep` como archivo de proyecto pero
todavía no crea ni abre esos archivos (un proyecto es su carpeta). Al
escribir un archivo, Silvy elige la extensión del lenguaje y agrega un
`resumen` de su contenido, que se ve en el chat y que usa en su respuesta.

Silvy no reemplaza un archivo de `src/` que ya existe salvo que lo pida
explícitamente (`"sobrescribir": true`, que usa solo si le pediste cambiar
ese archivo) o que el contenido nuevo conserve todas las líneas del anterior
(por ejemplo, al agregar un método): si se perdería algo, la llamada falla y
el archivo queda como estaba. Desde
la caja de comandos, `project.src.create` sigue reemplazando el archivo como
siempre.

#### Documentos del usuario (RAG)

Silvy puede consultar documentos tuyos: el diseño del juego, reglas,
especificaciones, apuntes. Déjalos en la carpeta de documentos,
`<carpeta de config>/documentos/` (`.agentes/documentos/`, que **no se sube a
git**; se crea sola con un `LEEME.txt`). Formatos: PDF, Word (`.docx`),
OpenDocument (`.odt`, `.odp`, `.ods`), PowerPoint (`.pptx`), Excel (`.xlsx`),
EPUB, HTML, Markdown, texto, CSV y código.

- **Se indexan solos al abrir la TUI** (en segundo plano; el avance se ve en la
  barra de estado) y con `/docs actualizar`. Solo se procesa lo nuevo o
  cambiado; lo que borras sale de la base.
- **Embeddings**: la primera vez que hay documentos se descarga
  `Qwen3-Embedding-0.6B-Q8_0.gguf` (639 MB, de `Qwen/Qwen3-Embedding-0.6B-GGUF`,
  verificado con SHA256) a la carpeta de modelos y se levanta un segundo
  `llama-server` con `--embedding` en el puerto 11500. Convive con el del
  chat y se detiene al salir de la TUI. Sin documentos no se descarga ni se
  levanta nada.
- **Base local propia**: `<carpeta de config>/documentos.fvdb`, un archivo
  binario con los fragmentos de texto (~900 caracteres, con su página) y sus
  vectores. La búsqueda compara significado (similitud coseno): «¿cuándo
  consigue el salto doble?» encuentra «las botas del viento en el nivel 2».
  Sin servidor de embeddings, la búsqueda es por palabras.
- **Cómo lo usa Silvy**: si un fragmento se parece lo suficiente al pedido, se
  le pasa junto con el pedido (nota `· documentos del usuario: diseno.pdf p.2`);
  además tiene la herramienta `buscar_documentos` y debe decir de qué archivo
  sale lo que responde.
- **PDF**: se usa `pdftotext` (poppler) si está instalado; si no, un extractor
  propio para PDFs comunes. Los PDF escaneados (imágenes) no tienen texto.

| Orden | Acción |
|---|---|
| `/docs` | Carpeta, archivos, fragmentos, modelo y última actualización |
| `/docs actualizar` | Indexa ahora |
| `/docs buscar <texto>` | Busca en los documentos y muestra los fragmentos con su archivo y página |

En `llm-config.json`: `documentosDir` (otra carpeta), `embeddingsUrl` (un
servidor de embeddings OpenAI-compatible propio, en lugar del local) y
`embeddingsModelo` (otro GGUF de embeddings).

#### Subagentes

Para pedidos con varias partes independientes, Silvy puede delegar en
**subagentes** (`lanzar_subagentes`, hasta 4 por vez). Cada subagente hace una
sola tarea con su propio contexto, solo con las herramientas de su perfil, y
devuelve un informe:

| Perfil | Puede |
|---|---|
| `lectura` | consultar (listar, obtener, buscar); no modifica nada |
| `escena` | además, modificar la escena (objetos, transform, componentes, jerarquía) |
| `archivos` | además, archivos de `src/`, vfs `fs/` e importar assets |
| `scripts` | además, crear scripts, compilar, recargar y cambiar campos |
| `completo` | todo lo que puede el agente principal |

Los subagentes no pueden volver a delegar, y Silvy delega como mucho 2 tandas
por pedido (una, y otra con los resultados de la primera); el resumen marca
`✔` completado, `◐` parcial o `✘` fallido según el informe. En el chat cada uno tiene una
línea con su avance; un clic en ella (o `/sub N`) muestra su tarea y todo su
trabajo (ver «Monitorear lo que hace Silvy»). Las reglas de cuándo
delegar están en las instrucciones de Silvy: delega partes independientes que
requieren varias herramientas o revisar mucha información; no delega una
sola acción ni pasos que dependen entre sí. Con servidor local corren de a uno
(el servidor atiende un pedido por vez); con una API remota, hasta 3 a la vez
(`subagentesParalelos` en `llm-config.json`, 0 = automático).

> Modelo recomendado: la delegación pide al modelo armar tareas autocontenidas
> en JSON. Phi-4-mini (3.8B, sin herramientas nativas) lo hace de forma poco
> confiable; con un modelo de 7B o más que admita herramientas nativas (por
> ejemplo Qwen2.5-7B-Instruct en GGUF) funciona mucho mejor.

### Pestaña 6 — Modelos HF (Hugging Face)

Explorador nativo de modelos GGUF en huggingface.co — **sin depender de FunshiEngineAI**.

La pestaña tiene dos vistas; `Tab` alterna entre ellas:

- **Descargados** (vista inicial): los GGUF que ya tienes en disco (`modelsDir`, `localInferenceDir/models` y `~/.agentes/local-inference/models`), con tamaño y carpeta. `Enter` usa el modelo directamente, sin pasar por Hugging Face.
  - `●` marca el modelo **activo**.
  - `✗ incompleto` marca un archivo truncado (una descarga cortada): se detecta leyendo la cabecera GGUF y no se puede seleccionar. Bórralo o vuelve a descargarlo.
- **Buscar en Hugging Face**: búsqueda de modelos GGUF; cada resultado muestra cuántas variantes (archivos) ofrece.

**Flujo de descarga auto-guiado**:
1. `Tab` → caja de búsqueda → escribe query (ej: `qwen2.5 gguf`, `phi-4-mini`) → `Enter`
2. Lista de modelos (ordenados por descargas, con su número de variantes) → `↑`/`↓` navegar → `Enter` selecciona
3. **Tabla de variantes** del modelo seleccionado:
   | Archivo | Tamaño (GB) | Quantization | SHA256 |
   |---|---|---|---|
   | `Qwen2.5-7B-Instruct-Q4_K_M.gguf` | 4.37 | Q4_K_M | `abc123...` |
   | `Qwen2.5-7B-Instruct-Q5_K_M.gguf` | 5.12 | Q5_K_M | `def456...` |
4. `↑`/`↓` navegar variantes (las que ya tienes muestran `✓ descargado`) → `Enter` **selecciona y lanza auto-configuración**:
   - Si el GGUF ya está en disco con el tamaño exacto publicado, **no se vuelve a descargar**
   - Si no, lo descarga con progreso real a `<archivo>.part` (se **reanuda** si se corta) y verifica SHA256 antes de reemplazar el archivo final
   - Usa el **binario oficial de `llama-server`** para tu SO/arquitectura (releases de `ggml-org/llama.cpp`), sin clonar ni compilar
   - **Levanta `llama-server`** en puerto libre (`11434` → `11435` → ...) con el contexto configurado (`contextSize`, 32K por defecto), un solo slot y reutilización de la caché de prompts
   - Si la plantilla de chat del modelo no admite herramientas nativas (p. ej. Phi-4-mini), Silvy usa automáticamente el modo de herramientas por prompt
   - **Health check** `/v1/models` hasta que responde
   - **Configura Silvy** con `LlmConfig` LOCAL (baseUrl del server, modelo, temp=0.7)
   - Guarda config en `.agentes/llm-config.json` (persistente)
5. Vuelta automática a **Chat Silvy** con indicador `[LOCAL: variante]`

**Teclas en Modelos HF**:
| Tecla | Acción |
|---|---|
| `Tab` | Alterna entre **Descargados** y **Buscar en Hugging Face** |
| `/` | Vuelve a enfocar el panel (si saliste con `Esc`) |
| `↑` / `↓` | Navegar la lista visible |
| `RePág` / `AvPág` | Scroll página |
| `Enter` | En Descargados: usa el modelo. En búsqueda: ejecuta query / selecciona modelo. En variantes: auto-config completa |
| `l` | Salta a Descargados (fuera de la caja de búsqueda) |
| `r` | Recarga la lista actual (o reintenta tras un error) |
| `Esc` | Sube un nivel (variantes → resultados → caja); en Descargados sale al panel lateral |

**Cache local**: `.agentes/hf-cache.json` (TTL 24h) — búsquedas y metadata de modelos.

### Pestaña 7 — Configuración

| Grupo | Qué se configura | Cómo |
|---|---|---|
| Rutas y modelo | Datos/proyectos, inferencia, modelos, caché de Hugging Face, `llama-server`, contexto | `Enter` prellena `cli.config.set clave="valor"` en la caja de comandos |
| Modelo remoto / API | Proveedor, URL base, modelo, thinking, power y estado de API keys (Google/NVIDIA/genérica) | `Enter` prellena `cli.config.set ...`; las keys no se muestran, solo su estado. «Listar modelos remotos» prellena `cli.models.list` |
| Interfaz | Idioma: Español, English, Português, Français, Italiano, Deutsch | `Enter` pasa al siguiente. **Por ahora solo se guarda**: los textos siguen en español |
| Colores | Cada color de la TUI: fondos (general, paneles, barras, selección, avisos), texto, texto tenue, acento, éxito, advertencia y error | Clic o `Enter` abre el **selector de color** |
| | Restablecer todos los colores | `Enter` |
| Documentos para Silvy | Carpeta, estado de la base y «Actualizar ahora» | `Enter` sobre «Actualizar» indexa en el momento |

**Selector de color**: una ventana con un cuadro (saturación de izquierda a
derecha, brillo de abajo hacia arriba) con un punto, y debajo un slider de
tono; juntos cubren todos los colores. Se usa con el ratón: presiona sobre
el cuadro o el slider y arrastra; la rueda cambia el tono. El color se aplica
en vivo a toda la TUI mientras lo mueves.

| Tecla | En el selector |
|---|---|
| Flechas | Mueven el punto |
| `[` / `]` (o `RePág`/`AvPág`) | Cambian el tono |
| `Enter` | Aplica y guarda |
| `Esc` | Cancela y devuelve el color original |
| `x` | Cierra y deja `tui.color clave=` en la caja de comandos para escribir el valor |

Cada color muestra una muestra, su valor, dónde se ve y si está «por
defecto» o «personalizado». Las órdenes `tui.color <clave>=<color>` y
`tui.idioma <código>` también se pueden escribir directamente en la caja de
comandos. Se guardan en `<carpeta de config>/tui.json` (solo los colores
cambiados) y se aplican al abrir la TUI.

### Modo Chat directo (`--chat`)

`FunshiCLI --chat` abre la TUI directamente en la pestaña **Chat Silvy** (equivalente a `--tui` + `→→→→→`).

```bash
FunshiCLI --chat
# Escribe: crear proyecto Test 2d
# Escribe: /project.list
```

## Configuración de rutas

La CLI permite consultar y modificar las rutas/directorios usados para datos/proyectos y para inferencia/modelos locales, persistiendo los cambios en `.agentes/llm-config.json` (en el directorio de trabajo):

```bash
# Ver rutas/configuración efectiva (las API keys se muestran enmascaradas)
printf '{"command":"cli.config.get","args":{}}' | FunshiCLI --request

# Modificar rutas (cadena vacía = valor por defecto)
printf '{"command":"cli.config.set","args":{"projectsDataDir":"/ruta/datos","modelsDir":"/ruta/modelos","hfCacheDir":"/ruta/cache-hf","localInferenceDir":"/ruta/inferencia"}}' | FunshiCLI --request

# Configurar Google Gemini (OpenAI-compatible)
printf '{"command":"cli.config.set","args":{"provider":"google","googleApiKey":"...","modelName":"gemini-2.5-flash"}}' | FunshiCLI --request

# Configurar NVIDIA NIM (OpenAI-compatible)
printf '{"command":"cli.config.set","args":{"provider":"nvidia","nvidiaApiKey":"...","modelName":"meta/llama-3.1-8b-instruct"}}' | FunshiCLI --request

# Listar modelos disponibles con la key configurada
printf '{"command":"cli.models.list","args":{"provider":"nvidia"}}' | FunshiCLI --request
```

Claves admitidas por `cli.config.set`: rutas (`projectsDataDir`, `localInferenceDir`, `modelsDir`, `hfCacheDir`, `llamaServerPath`, `contextSize`) y LLM remoto (`provider`, `remoteBaseUrl`/`baseURL`, `modelName`/`model`, `modelRef`, `apiKey`, `googleApiKey`, `nvidiaApiKey`, `thinking`, `power`). `modelRef` acepta `provider/model` o `provider/model#variant`. Los strings de config pueden usar `{env:VAR}` y `{file:ruta}` (útil para API keys). También se hace merge compatible de `opencode.json`/`opencode.jsonc` cuando existe, sin sobrescribir valores explícitos de `llm-config.json`. `llamaRepoDir` y `gitBin` se aceptan por compatibilidad pero ya no se usan.

`cli.config.get` devuelve además un bloque `llm` con `provider`, `remoteBaseUrl`, `modelName`, `modelRef`, `variant`, `thinking`, `power` y estado de claves (`has*ApiKey`, `apiKeyMasked`); **no expone claves en claro**. Las claves se guardan localmente en `llm-config.json`.

**Dónde se guarda la configuración** (`configPath` en `cli.config.get`), en este orden:
1. `$FUNSHI_CONFIG_DIR/llm-config.json`, si la variable está definida.
2. `.agentes/llm-config.json` en la carpeta actual **o en cualquiera de sus padres** (da igual abrir la CLI desde la raíz del repo o desde `build/`).
3. Configuración global por usuario: `~/.agentes/llm-config.json` (Linux/macOS) o `%APPDATA%\FunshiEngine\llm-config.json` (Windows).

Las rutas relativas se resuelven respecto de la carpeta que contiene `.agentes/`, no de la carpeta actual.

**Métricas de rendimiento**: con `FUNSHI_PERF=1` se registran en `metricas.jsonl` (junto a la configuración) el tiempo hasta el primer token, tokens/s, tamaño de cada petición al modelo y el tiempo de dibujo del chat.

### llama-server

Al abrir la TUI se comprueba en segundo plano la última build publicada en
`github.com/ggml-org/llama.cpp/releases` y, si difiere de la instalada, se
descarga el binario de tu plataforma en `<localInferenceDir>/llama-bin/<tag>/`
(Linux `ubuntu-x64/arm64`, macOS `x64/arm64`, Windows `win-cpu-x64/arm64`).
Sin conexión se sigue usando la versión instalada; la barra superior muestra el
estado. Para usar un binario propio, define `llamaServerPath`.

Los cambios de `projectsDataDir` (ubicación de datos/proyectos del motor) pueden requerir reiniciar la CLI para aplicarse por completo en la sesión actual.

`projectsDataDir` es la carpeta **que contiene** `Proyects/` (la raíz
`FunshiEngine-DATA`). Si apunta a la propia `Proyects/`, o a una carpeta vacía
junto a ella (por ejemplo `FunshiEngine-DATA/Projects`), la CLI usa la raíz
real: `cli.config.get` muestra en `effectivePaths` la ruta que se usa.

### De dónde sale la carpeta de datos

La CLI elige la carpeta `FunshiEngine-DATA` en este orden:

1. `--data-dir RUTA` en la línea de comandos (solo para esa ejecución).
2. `projectsDataDir` de la configuración (`cli.config.set`).
3. La variable de entorno `FUNSHI_DATA_DIR`, si estaba puesta al arrancar.
4. La carpeta del editor: al arrancar, FunshiEngineGL anota la suya en
   `ubicacion-motor.json`, dentro de la carpeta de datos por usuario
   (`%APPDATA%\FunshiEngineGL` en Windows, `~/.local/share/FunshiEngineGL` en
   Linux). Así, sin configurar nada, los proyectos de la CLI y del editor son
   los mismos (basta con abrir el editor una vez).
5. `FunshiEngine-DATA` junto al ejecutable de la CLI.

`cli.config.get` muestra en `effectivePaths` la ruta usada
(`projectsDataDir`), de dónde salió (`projectsDataDirOrigin`: `flag`, `config`,
`env`, `engine` o `executable`) y la del editor (`engineDataDir`).
`project.create` y `project.list` devuelven lo mismo en `dataRoot` y
`dataRootOrigin`. Una `projectsDataDir` de otro sistema operativo (por ejemplo
`/home/...` copiada a Windows) se rechaza en `cli.config.set` y se ignora con
aviso si ya estaba guardada.

Si la carpeta elegida por `projectsDataDir` o `FUNSHI_DATA_DIR` no tiene
proyectos y la del editor (o la del ecosistema, `FUNSHI_HOME`) sí tiene,
`project.list` y `data.paths` agregan un `warning` con las dos rutas y cómo
corregirlo. Los errores `invalid_project` dicen además qué carpeta de datos se
usó y su origen.

Para ver y mover cosas entre las dos carpetas (por ejemplo, un proyecto que
quedó en la de la CLI antes de este cambio):

```bash
printf '{"command":"data.paths"}' | FunshiCLI --request
printf '{"command":"data.list","args":{"root":"cli","path":"Proyects"}}' | FunshiCLI --request
printf '{"command":"data.copy","args":{"from":"cli","to":"engine","path":"Proyects/MiJuego"}}' | FunshiCLI --request
```

## Integración con el agente

`agente.procesar` entrega un texto a Silvy y devuelve la respuesta junto con el
rastro de Harness/Auditoria. Permite comprobar la integración CLI↔agente sin
abrir la TUI:

```bash
printf '{"command":"agente.procesar","args":{"text":"listar proyectos"}}' | FunshiCLI --request
printf '{"command":"agente.procesar","args":{"text":"/version"}}' | FunshiCLI --request
```

El texto se interpreta como comando CLI cuando empieza con `/`, cuando es una
solicitud JSON o cuando coincide con una orden en lenguaje natural soportada.
El resultado incluye `fueComandoCli`, `comandoOk`, la `respuesta` interna y un
objeto `auditoria` con el último comando registrado. Si no hay LLM configurado
y el texto no se interpreta como comando, `error` es `true` y se devuelve la
explicación en `texto`; no se intenta ninguna llamada de red.

## Ayuda y versión
| `?`                  | abrir el catálogo de comandos            |
| `q`, `Esc`, `Ctrl+C` | salir                                    |

Teclas, con el foco en la caja de comandos:

| Tecla                | Acción                                   |
|----------------------|------------------------------------------|
| `Enter`              | ejecutar el comando escrito              |
| `Esc`                | devolver el foco al panel                |
| `↑` / `↓`            | recorrer el historial de lo escrito      |
| `Ctrl+C`             | salir                                    |

El resto de las teclas se escriben en la caja: ahí `q` es una letra, no una
salida.

### Escribir comandos

La caja de comandos usa la misma sintaxis que las solicitudes JSON: el nombre
del comando y, detrás, sus argumentos en forma `nombre=valor`.

```
project.list
project.create name=MiJuego dimension=2
scene.object.get project=MiJuego id=12
```

Un valor numérico sin comillas se envía como número; entrecomillado (`"2"`, o
`'un texto con espacios'`) se envía como texto. La línea se parte en palabras
respetando las comillas, así que un valor entrecomillado puede contener
espacios. Un comando desconocido, o con argumentos que no encajan, deja su
código de error en la barra de estado sin interrumpir la sesión.

### Catálogo de comandos

`?` abre un panel con la lista completa de comandos del catálogo y un resumen
de las teclas. Cualquier tecla lo cierra.

Sin proyecto activo, las secciones Escena y Scripts piden elegir uno en
Proyectos (`Enter` sobre la fila).

### Requisitos de la terminal

En Windows, la TUI funciona en cualquier consola nativa (cmd, PowerShell,
Windows Terminal o mintty con ConPTY), donde las teclas se leen con la API de
consola. En un pty de MSYS2 o Git Bash sin ConPTY esa API no está disponible,
así que la CLI lee las teclas directamente de la entrada y aplica el modo
crudo con `stty` (que debe estar en el PATH, como en cualquier instalación de
MSYS2). En POSIX la entrada la resuelve el propio FTXUI. Además, en Windows
la TUI necesita que el ejecutable arranque con sus DLLs de runtime (ver
«Compilar»): el build las copia junto a él, de modo que desde `build/` no hay
que preparar nada; si el ejecutable se mueve a otra carpeta, hay que
llevarse las DLLs con él.

Sin una terminal interactiva —stdin redirigido desde un archivo o una
tubería, o lanzado desde un programa sin terminal— la TUI no tendría forma de
recibir teclas y se niega a arrancar:

```console
$ FunshiCLI --tui < archivo.json
{"apiVersion":2,"error":{"code":"tui_terminal_unavailable", ...}, ...}
$ echo $?
2
```

En la consola nativa el tamaño de la terminal se toma del estado de la
consola. El ratón llega solo en POSIX: FTXUI activa ahí el modo de reporte del
ratón y la terminal manda los eventos de puntero. En Windows no llega, porque
FTXUI no implementa los eventos de ratón de la consola de Windows. En la vía
sin consola de Windows tampoco: ahí el ratón queda desactivado a propósito,
porque el lector de respaldo no traduce esas secuencias.
Limitaciones de la vía sin consola de Windows: el tamaño de la terminal se
detecta una sola vez al arrancar (un cambio posterior no se refleja) y las
teclas pulsadas durante los primeros segundos de arranque pueden perderse,
porque las órdenes `stty` de la puesta en marcha corren como procesos que
heredan la entrada. Conviene esperar a que la pantalla se pinte antes de
navegar.

### Seleccionar y copiar texto con el ratón

En el panel central (listas, Chat Silvy, Modelos, ayuda) se puede copiar
cualquier texto visible. Lo resaltado es exactamente lo que se copia.

| Gesto | Selecciona |
|---|---|
| Arrastrar | Desde donde se presiona hasta donde se suelta, como en una terminal |
| Doble clic | La palabra bajo el cursor |
| Triple clic | La línea entera (sin bordes ni sangría) |

Al soltar el botón el texto va al portapapeles y un aviso arriba a la derecha
dice cuántos caracteres se copiaron y con qué método, o por qué no se pudo
copiar. Cualquier tecla quita el resaltado.

Método usado, en orden:

| Entorno | Método |
|---|---|
| Windows | API Win32 (texto Unicode: acentos correctos) |
| macOS | `pbcopy` |
| Linux con Wayland | `wl-copy` (paquete `wl-clipboard`) |
| Linux con X11 | `xclip` o `xsel` |
| Dentro de tmux | `tmux load-buffer -w` (tmux 3.2 o superior) |
| Sin ninguno (SSH, consola sin X) | **OSC 52**: la propia terminal copia |

OSC 52 funciona en la mayoría de las terminales modernas (kitty, Alacritty,
WezTerm, foot, iTerm2, Windows Terminal, GNOME Terminal 3.50+). Dentro de tmux
hace falta `set -g set-clipboard on` o `allow-passthrough on`. Como la CLI no
puede confirmar que la terminal lo aceptó, el aviso dice «Enviado a la
terminal». El límite es de unos 74 KB de texto.

## Solicitudes JSON

Cada solicitud contiene un `command` y, si el comando necesita parámetros, un
objeto `args`. La solicitud se envía por stdin o desde un archivo:

```json
{
  "command": "project.create",
  "args": {
    "name": "MiProyecto",
    "dimension": 2
  }
}
```

```bash
FunshiCLI --request < crear-proyecto.json          # por stdin
FunshiCLI --request-file crear-proyecto.json       # por archivo
```

- `--request` lee la solicitud por stdin; `--request-file ARCHIVO` la lee de un
  archivo. Hay que indicar **exactamente uno** de los dos.
- `--project NOMBRE|RUTA` fija el proyecto de la solicitud cuando `args.project`
  no viene: se inyecta como `args.project` antes de ejecutar. Acepta el nombre
  del proyecto o la ruta a su carpeta; en ambos casos se normaliza al nombre
  canónico. Ver «Selección del proyecto».
- `--data-dir RUTA` fuerza la carpeta de datos (`FunshiEngine-DATA`) para esta
  ejecución: manda sobre `projectsDataDir` de la configuración, sobre
  `FUNSHI_DATA_DIR` y sobre la carpeta que anotó el editor. Acepta rutas
  relativas (se resuelven desde la carpeta actual). Ver «De dónde sale la
  carpeta de datos».
- Si el archivo o stdin contiene un **array de solicitudes** o un objeto
  `{"requests": [...]}`, se ejecuta como un único `batch` (ver más abajo).

### Lotes (`batch`)

`batch` ejecuta varias solicitudes en el mismo proceso y comparte el proyecto
con las que no traigan `args.project`:

```json
{
  "command": "batch",
  "args": {
    "project": "MiProyecto",
    "stopOnError": false,
    "requests": [
      {"command": "asset.mesh.info", "args": {"path": "Modelos/caja.obj"}},
      {"command": "asset.thumbnail", "args": {"path": "Modelos/caja.obj"}},
      {"command": "version", "id": "v"}
    ]
  }
}
```

La respuesta trae `count`, `succeeded`, `failed`, `stopped` y `results`; cada
resultado conserva su `index`, `command`, `ok`, `exitCode` y el `id` si se envió.
El código de salida es 0 solo si todos los pedidos terminaron bien. Un archivo
que sea directamente un array de solicitudes se envuelve en `batch`
automáticamente.

#### Escena compartida (`session: true`)

Sin `session`, cada comando de escena carga la escena del disco y la vuelve a
guardar, y un lote grande tarda cada vez más (1000 `scene.object.create`:
unos 28 s). Con `"session": true` la escena se carga una sola vez, los comandos
trabajan sobre ella en memoria y se guarda una sola vez al final (el mismo lote:
alrededor de 1 s). El resultado en disco es el mismo.

- Comparten la escena los comandos que editan o consultan objetos,
  componentes, transformaciones, jerarquía, tags, `setfield`, `material.apply`,
  `scene.tilemap.*`, `scene.ui.*`, `scene.canvas.*`, `scene.camera.setActive` y
  `prefab.instantiate`.
- Cualquier otro comando (por ejemplo `scene.simulate`, `scene.render`,
  `scene.object.delete`, `scene.undo` o uno que no sea de escena) se ejecuta como
  siempre, pero antes se guarda lo pendiente para que lea el disco al día.
- Si un pedido falla, el lote se detiene y descarta los cambios de escena desde
  el último guardado (y el historial de `scene.undo` vuelve a ese punto), porque
  el comando pudo dejar la escena a medio cambiar.
- La respuesta agrega `session` con `savedScenes`, `discardedScenes` y, si no se
  pudo guardar, `saveError`.
- Un `batch` dentro de otro usa la sesión del de afuera.

### Selección del proyecto

Los comandos que trabajan sobre un proyecto lo identifican **por nombre**, en
`args.project` (por ejemplo `"project": "MiProyecto"`). Ese nombre también se
puede pasar con `--project NOMBRE` o `--project RUTA` en cualquier comando; si
la solicitud ya trae `args.project`, ese valor tiene prioridad y el flag se
ignora. El motor resuelve el nombre contra la raíz de proyectos que calcula en
cada arranque, y esa raíz no es fija: vive junto al ejecutable y, si esa carpeta
no es escribible (por ejemplo el exe en `C:\Program Files\`), cae a la carpeta
de datos del usuario (`%APPDATA%\FunshiEngineGL` o
`~/.local/share/FunshiEngineGL`). Por eso el mismo `args.project` funciona en
cualquier dispositivo e instalación: el motor ubica el nombre donde corresponda
en cada máquina.

La ruta de `--project` es una comodidad para scripts: se admite la ruta a la
carpeta del proyecto además del nombre, y la CLI la convierte al nombre canónico
antes de que cualquier comando la use.

### Forma de la respuesta

Las respuestas siempre son un objeto JSON con `ok`, `result`, `error` y
`apiVersion`. Cuando el cliente envía un `id`, la respuesta lo devuelve en eco
para correlación:

```json
{
  "apiVersion": 2,
  "error": null,
  "id": "abc123",
  "ok": true,
  "result": { "name": "MiProyecto", "path": ".../MotorGrafico/Proyects/MiProyecto", "dimension": 2 }
}
```

Cuando una operación falla, `ok` es `false`, `result` es `null` y `error`
contiene un código estable y un mensaje:

```json
{
  "apiVersion": 2,
  "error": { "code": "invalid_project", "message": "El proyecto no existe o no tiene estructura valida" },
  "ok": false,
  "result": null
}
```

El campo `apiVersion` identifica la versión de la API. Se incrementa al
agregar funcionalidad; los campos nuevos se agregan al final.

## Comandos disponibles

| `command` | Argumentos | Resultado |
|---|---|---|
| `help` | ninguno | Lista los comandos disponibles. |
| `version` | ninguno | Devuelve la versión de la CLI. |
| `batch` | `args.requests` (array de `{command, args?, id?}`), `args.project` (opcional, compartido), `args.stopOnError` (bool, default `false`), `args.session` (bool, default `false`) | Ejecuta varias solicitudes dentro del mismo proceso y devuelve `results` con `ok`, `exitCode`, `index` y `command` por pedido. `stopOnError` corta en el primer fallo. `session` carga y guarda la escena una sola vez (ver «Escena compartida»). |
| `project.create` | `args.name` (string), `args.dimension` (opcional: entero `2`/`3` o string `"2d"`/`"3d"`/`"DosD"`/`"TresD"`; default `3`) | Crea el proyecto y devuelve su nombre, ruta y dimensión. |
| `project.list` | ninguno | Lista todos los proyectos descubiertos con su dimensión y validez. |
| `project.config.get` | `args.project` (string, requerido) | Devuelve la configuración persistida del proyecto (dimensión, versión, gizmo, ventanas, cámara activa). |
| `project.performance.get` | `args.project` (string, requerido) | Interruptores de rendimiento del juego (`Memory/Rendimiento.json`, los mismos de la ventana Rendimiento del editor): `profile`, `settings` (grupos `dibujado`, `calidad`, `sombras` y `fisica`, con los valores por defecto), `exists` y `path`. |
| `project.performance.set` | `args.project` (string, requerido), `args.profile` (`bajo`, `medio`, `alto` o `personalizado`), `args.values` (objeto `{"grupo.clave": valor}` o con grupos anidados) | Aplica el perfil y después los valores; con valores el perfil queda `personalizado`, como en el editor. Una clave desconocida o de otro tipo da `invalid_request` con las claves válidas; los valores fuera de rango se acotan y se informan en `clamped`. Guarda de forma atómica y conserva las claves que no conoce. El editor lo lee al abrir el proyecto. Capas de colisión: `fisica.capas` (lista de nombres; la 0 es la de los cuerpos sin capa) y `fisica.noChocan` (pares `[a, b]` de capas que se atraviesan, por ejemplo `{"fisica.noChocan": [[1, 2]]}`); la capa de cada cuerpo es `layer` del RigidBody. |
| `project.config.set` | `args.project` (string, requerido) y una o más de `camaraActivaId` (int, objeto con cámara o `-1`; también `editor.camaraActivaId`), `ventanaCamarasAbierta`, `gizmoGlobal` (bool), `gizmoOperacion` (int >= 0), `estadoVentanas` (objeto de bool) | Cambia la configuración del editor del proyecto. Rechaza claves desconocidas y `dimension` (se decide al crear). |
| `project.src.create` | `args.project` (string), `args.path` (string, ruta relativa dentro de `src/`), `args.file` (bool, opcional), `args.content` (string, opcional) | Crea un archivo (`file: true`) o directorio dentro de `src<proyecto>/`. |
| `project.dir.import` | `args.project` (string), `args.source` (string, ruta absoluta origen), `args.path` (string, ruta relativa destino en `src/`), `args.overwrite` (bool, opcional) | Importa una carpeta completa recursivamente dentro de `src<proyecto>/`. |
| `project.fs.create` | `args.project` (string, requerido), `args.name` (string, nombre del directorio) | Crea un directorio dentro del vfs `<proyecto>/fs/`. |
| `file.create` | `args.project` (string, requerido), `args.name` (string, nombre del archivo), `args.path` (string, ruta relativa dentro de `fs/`, opcional), `args.content` (string, opcional) | Crea un archivo dentro del vfs `<proyecto>/fs/`. |
| `scene.list` | `args.project` (string, requerido) | Lista las escenas (archivos `.db`/`.txt`) del proyecto. |
| `scene.objects` | `args.project` (string, requerido) | Devuelve la jerarquía completa de objetos de la escena con sus componentes. |
| `scene.object.get` | `args.project` (string, requerido), `args.id` (int) **o** `args.tag` (string) | Obtiene un objeto específico por id o tag (búsqueda recursiva). Cada componente que el motor cataloga trae `properties` con todos sus valores, en el formato que acepta `scene.object.setcomponent`. |
| `scene.hierarchy` | `args.project` (string, requerido) | Devuelve la jerarquía completa de objetos (mismo contenido que `scene.objects`). |
| `scene.stats` | `args.project` (string, requerido) | Peso de la escena sin abrir el editor: `objects`, `activeObjects`, `models`, `uniqueMeshes`, `triangles` (los `.obj` con el lector propio y GLB, GLTF, FBX y demás formatos con Assimp, como los arma el motor; las mallas que no se pueden leer van en `meshesNotCounted`), `materials`, `lights`, `rigidBodies`, `colliders` e `instancing` (grupos de 2 o más objetos con la misma malla y material, sin esqueleto). |
| `scene.viewport` | `args.project` (string, requerido), `args.width` / `args.height` (enteros opcionales, default `1280×720`) | Límites visibles exactos de la cámara activa en mundo y píxeles (`minX`, `maxX`, `minY`, `maxY`, `pixelsPerUnit`). |
| `scene.bounds` | `args.project` (string, requerido), opcionales `id`, `width`, `height`, `onlyWarnings`, `includeInactive` | Mide tamaño efectivo en mundo, AABB global, píxeles en pantalla, ratio texel/píxel y alertas (`out_of_viewport`, `blurry_upscale`, `aspect_distortion`, `zero_scale`). En proyectos 3D es un alias de `scene.bounds3d` (AABB de modelos y colliders). |
| `scene.render` | `args.project` (string, requerido), opcionales `output` (ruta PNG), `width` (640), `height` (360), `background`, `camera` (id de un objeto con cámara o `editor`), `orthoSize` (> 0) | Renderiza la escena a un PNG por software sin abrir ventana gráfica. `camera=editor` usa la cámara activa del proyecto (desde la que mira el editor); `orthoSize` acerca o aleja la vista sin cambiar la escena guardada. |
| `scene.camera.setActive` | `args.project` (string, requerido), `args.id` (int, requerido) | Elige la cámara que usan el editor al abrir el proyecto, el juego exportado y `scene.render`. Valida que el objeto exista y tenga `CameraComponent`; `-1` vuelve a la primera cámara de la escena. |
| `component.schema` | `args.type` (string, opcional; `CameraComponent` o `Camera`) | Campos que `scene.object.setcomponent` puede cambiar: `name`, `label`, `type` (`int`, `float`, `bool`, `string`, `vec2`-`vec4`, `enum`), `allowed`, `min`, `max`, `default`. Sin `type`, todos los componentes. |
| `command.schema` | `args.command` (string, opcional) | Esquema legible por máquina de los comandos (el mismo que la ayuda de la TUI): `command`, `description`, `usesProject`, `args` (`name`, `type`, `required`, `description`) y `example`. Sin `command`, devuelve `count` y la lista completa. |
| `engine.launch` | `args.project` (string, requerido), `args.executable` (ruta, opcional), `args.dryRun` (bool, opcional) | Abre el editor en el proyecto (`--proyecto`) con la carpeta de datos de la CLI, en un proceso aparte que sigue abierto aunque la CLI termine. Sin `executable` usa el que anotó el editor al arrancar. |
| `scene.simulate` | `args.project` (string, requerido), opcionales `frames` (60), `dt`, `keys` (array de teclas), `inputsTimeline`, `includeUI`, `renderHud`, `flags`, `renderOutput`, `renderWidth`, `renderHeight` | Compila y ejecuta `onStart` + `frames` iteraciones de `onUpdate`, avanza también los componentes con estado (`Animador2D`, partículas…), captura la consola, reporta `animators` (`frame`/`totalFrames`/`playing`) y opcionalmente guarda un PNG del último frame. `inputsTimeline` son eventos `{frame, press/release/keys}` (0 = primer frame). `includeUI`/`renderHud` deciden si el PNG lleva HUD; `flags` admite `stepComponents` (default true) y `saveState` (default false; guarda la escena con el estado final). Sin `saveState` la escena no se guarda con la simulación. |
| `scene.tilemap.info` | `args.project` (string, requerido), `args.id` (int) | Describe el `Tilemap` de un objeto: tileset y validez, tamaño de tile, capas (`name`, `width`, `height`, `visible`, `collision`, `painted`) y `revision`. |
| `scene.tilemap.layer.add` | `args.project`, `args.id`, `args.width`, `args.height` (1–4096), opcionales `name`, `collision`, `visible` | Agrega una capa vacía (id 0 = celda vacía, convención Tiled) y devuelve su índice. |
| `scene.tilemap.layer.remove` | `args.project`, `args.id`, `args.layer` (índice 0-based o nombre) o `args.name` | Quita una capa. |
| `scene.tilemap.layer.set` | `args.project`, `args.id`, `args.layer`/`args.name`, opcionales `newName`, `visible`, `collision` | Renombra u oculta/muestra o marca la capa como de colisión. |
| `scene.tilemap.paint` | `args.project`, `args.id`, `args.layer`/`args.name`; una forma: `tile` (con `x`,`y`), `tiles` (`[{x,y,tile}]` o `[[x,y,tile]]`) o `layout` (`[[ids]]` desde `x`,`y`); opcionales `x`, `y` | Escribe celdas con ids del tileset (0 borra). Devuelve `painted`, `cleared` y `revision`. Las celdas fuera de la capa se omiten en lote; en una celda suelta dan error. |
| `scene.tilemap.tile.get` | `args.project`, `args.id`, `args.layer`/`args.name`, `args.x`, `args.y` | Lee el id de tile de una celda (`0` = vacía). |
| `asset.import` | `args.project` (string, requerido), `args.source` (string, requerido, ruta absoluta al archivo) | Importa un modelo/textura/audio al proyecto y devuelve su ruta relativa y tipo. |
| `asset.list` | `args.project` (string, requerido), `args.type` (string, opcional: `modelo`, `imagen`, `audio`, `prefab`, `tileset`, `particulas`, `interfaz`) | Lista los assets de `src/` con su tipo y tamaño (sin scripts). |
| `asset.delete` | `args.project` (string, requerido), `args.path` (string, ruta dentro de `src/`, como la da `asset.list`) | Borra el asset y quita de los objetos los componentes que lo usaban (en un Material solo vacía el mapa). |
| `scene.objects.create` | `args.project` (string, requerido), `args.objects` (array de `{name, parentId?, position?, rotation?, scale?, components?}`) | Crea varios objetos con su transform y sus componentes cargando y guardando la escena una sola vez. |
| `scene.object.addcomponents` | `args.project` (string, requerido), `args.id` (int) **o** `args.ids` (array<int>), `args.components` (array de `{componentType, ...}`) | Agrega los mismos componentes a uno o varios objetos. |
| `scene.object.removecomponents` | `args.project` (string, requerido), `args.id` (int) **o** `args.ids` (array<int>), `args.componentTypes` (array<string>) | Quita esos tipos de componente de uno o varios objetos. |
| `project.export` | `args.project` (string, requerido), `args.platform` (opcional: `linux`/`windows`), `args.executable` y `args.name` (opcionales, por defecto el nombre del proyecto) | Exporta el juego como el editor (bloquea hasta terminar; tarda minutos). |
| `asset.info` | `args.project` (string, requerido), `args.path` (string, ruta dentro de `src/`) | Describe el archivo en texto (imagen: medidas, colores dominantes y una vista en letras; WAV: duración, volumen y envolvente; tileset: medidas; script: lenguaje y líneas) y lista en `usedBy` los objetos que lo usan. |
| `asset.mesh.info` | `args.project` (string, requerido), `args.path` (string, `.obj` en `src/`) | Analiza la malla: vértices, triángulos, caras, componentes, bordes abiertos, aristas no-manifold, bbox, volumen, UVs/normales y advertencias (`duplicate_vertices`, `open_mesh`, `non_manifold`, `inward_normals`, etc.). |
| `asset.mesh.optimize` | `args.project` (string, requerido) y una fuente: `args.path`, `args.paths` (array) o `args.all` (bool); opcionales `weld` (true), `weldDistance` (0.0003), `removeLoose` (true), `recalcNormals` (true), `smoothAngle` (40), `removeStrayCubes` (false), `backup` (true), `dryRun` (false) | Suelda vértices, quita vértices sueltos y cubos basura, unifica el winding y regenera normales suavizadas. Devuelve antes/después y cambios por archivo; `dryRun` analiza sin escribir. |
| `asset.mesh.export` | `args.project` (string, requerido), `args.path` (string, `.obj` origen), `args.output` (`.obj` destino, default `<nombre>_export.obj`), opcionales `overwrite`, `optimize`, `scale`, `center`, `weld`, `weldDistance`, `recalcNormals`, `smoothAngle`, `removeStrayCubes` | Escribe una copia normalizada del OBJ (escala, centrado y optimización opcionales) dentro de `src/`. |
| `asset.thumbnail` | `args.project` (string, requerido), `args.path` (string, `.obj`), `args.output` (`.png`, default `Miniaturas/<nombre>.png`), opcionales `width`/`height` (16–2048, default 256), `azimuth` (35), `elevation` (22), `zoom` (1), `color`, `background`, `overwrite` | Rasteriza un modelo a PNG (vista 3/4, z-buffer y sombreado plano) sin abrir ventana gráfica. |
| `asset.orphans` | `args.project` (string, requerido) | Lista los assets de `src/` que ningún objeto, prefab ni otro asset referencia. |
| `asset.create` | `args.project` (string, requerido), `args.path` (string, `.png` o `.wav` dentro de `src/`), opcionales de imagen (`shape`, `width`, `height`, `color`, `background`) o de sonido (`wave`, `frequency`, `frequencyEnd`, `duration`, `volume`), `args.overwrite` (bool) | Genera una imagen PNG de una forma simple o un sonido WAV y devuelve la misma descripción que `asset.info`. |
| `script.delete` | `args.project` (string, requerido), `args.path` (string, ruta del `.java`/`.cpp` dentro de `src/`) | Borra el script y quita el componente Script de los objetos que lo usaban. |
| `scene.object.delete` | `args.project` (string, requerido), `args.id` (int, no 0) | Borra el objeto con sus hijos (a la papelera); `scene.undo` lo restaura (con un id nuevo) y `scene.redo` lo vuelve a borrar. |
| `scene.objects.delete` | `args.project` (string, requerido), `args.ids` (array<int>, opcional) o `args.all` (bool, opcional) | Borra varios objetos o todos (excepto raíz) en una sola operación/confirmación. Omite ids inexistentes o ya borrados como hijos. |
| `trash.list` | `args.project` (string, requerido) | Lo que hay en la papelera: id, tipo, ruta o nombre, cuándo se borró y cuántas referencias se quitaron. |
| `trash.restore` | `args.project` (string, requerido), `args.id` (int), `args.overwrite` (bool, opcional) | Devuelve la entrada a su lugar y vuelve a poner en los objetos los componentes que se le quitaron. |
| `trash.empty` | `args.project` (string, requerido), `args.id` (int, opcional) | Borra para siempre una entrada o toda la papelera. |
| `script.list` | `args.project` (string, requerido) | Lista los scripts del proyecto (`.cpp` y `.java` en `src<proyecto>/Scripts/`). |
| `script.compile` | `args.project` (string, requerido) | Compila **todos** los scripts (C++ y Java) del proyecto vía `ScriptRuntime`. |
| `diagnostics.list` | `args.project` (opcional), `args.limit` (opcional, máx 1000, default 100) | Devuelve los últimos eventos del registro de diagnósticos del proyecto (sin `project`, el global). |
| `diagnostics.clear` | `args.project` (opcional) | Borra el archivo de diagnósticos del proyecto (sin `project`, el global). |
| `diagnostics.tail` | `args.source` (`engine` default, `diagnostics`, `project`, `cli`), `args.lines` (1 a 1000, default 50), `args.project` (para `project`) | Últimas líneas del log de texto más reciente del editor (`engine`), de los diagnósticos globales del editor, de los del proyecto o de los de la carpeta de la CLI. `exists: false` si no hay archivo. |
| `data.paths` | ninguno | Carpeta de datos de la CLI (`cli.root`, `cli.origin`), la del editor (`engine.root`, `engine.executable`, `engine.found`) y si coinciden (`same`). |
| `data.list` | `args.root` (`cli`\|`engine`, default `cli`), `args.path` (relativa, opcional), `args.depth` (1 a 5, default 1) | Archivos y carpetas con `type` (`file`, `dir`, `link`), `size` y `modified`; hasta 2000 entradas (`truncated`). No sale de la carpeta de datos ni entra en enlaces. |
| `data.copy` | `args.from` y `args.to` (`cli`\|`engine`, requeridos), `args.path` (relativa, requerida), `args.dest` (relativa, opcional), `args.overwrite` (bool, default false) | Copia un archivo o una carpeta. Sin `overwrite` no pisa nada (`destination_exists`); con `overwrite` reemplaza archivos y no borra los que sobran. Rechaza `..`, rutas absolutas, copiar una carpeta dentro de sí misma y nombres de proyecto inválidos en `Proyects/`. No copia enlaces. |
| `cli.config.get` | ninguno | Devuelve rutas/configuración efectiva; incluye bloque `llm` con secretos enmascarados. |
| `cli.config.set` | `args.*` (rutas/contexto y/o `provider`, `remoteBaseUrl`, `modelName`, `modelRef`, `apiKey`, `googleApiKey`, `nvidiaApiKey`, `thinking`, `power`) | Persiste configuración y la aplica al entorno. |
| `cli.models.list` | `provider`/`remoteBaseUrl`/keys opcionales | Lista modelos consultando el endpoint OpenAI-compatible configurado. |
| `agente.procesar` | `args.text` (string, requerido) | Entrega el texto a Silvy y devuelve la respuesta interna y el rastro de auditoría. |

## Crear proyecto con dimensión

`project.create` acepta `args.dimension`:

- **Entero**: `2` (2D) o `3` (3D)
- **String**: `"2d"`, `"2D"`, `"DosD"` o `"3d"`, `"3D"`, `"TresD"`
- **Default**: `3` (3D), para retrocompatibilidad con proyectos previos al campo

Ejemplo 2D:

```json
{"command": "project.create", "args": {"name": "MiJuego2D", "dimension": 2}}
```

## Importar assets

`asset.import` detecta el tipo por extensión y copia el archivo a la
subcarpeta correspondiente dentro de `src<proyecto>/`:

| Extensión | Tipo | Destino |
|---|---|---|
| `.obj`, `.fbx`, `.gltf`, `.glb`, `.dae`, `.blend` | model | `Modelos/` |
| `.png`, `.jpg`, `.jpeg`, `.tga`, `.bmp`, `.hdr` | texture | `Texturas/` |
| `.wav`, `.ogg`, `.mp3`, `.flac` | audio | `Sonidos/` |

Ejemplo:

```json
{"command": "asset.import", "args": {"project": "MiProyecto", "source": "/tmp/modelo.fbx"}}
```

Respuesta:

```json
{"ok": true, "result": {"project": "MiProyecto", "path": "Modelos/modelo.fbx", "type": "model", "exists": true}}
```

## Exportar el juego

`project.export` hace lo mismo que **Exportar** en el editor, con su
`GameExporter`: genera el proyecto de build, compila el runtime del motor y
el juego, y copia assets y dependencias a
`<datos>/Exportaciones/<name>/`. Bloquea hasta terminar (son minutos). La
respuesta trae `outputDir`, `platform`, `executable`, `message`, `logFile`
(la traza completa) y `lastLog` (sus últimas líneas); si falla, el error
viene con el mismo detalle.

```json
{"command": "project.export", "args": {"project": "Pong", "platform": "linux"}}
```

## Crear y ver assets

`asset.create` genera assets simples sin salir de la CLI. La extensión decide
qué se crea; sin carpeta, la imagen va a `Texturas/` y el sonido a `Sonidos/`
(como en `asset.import`). No pisa un archivo existente salvo `overwrite: true`.

- **Imagen `.png`**: `shape` = `rect` (por defecto), `circle`, `triangle` o
  `frame`; `width`/`height` en píxeles (32 por defecto, máximo 1024); `color` y
  `background` como `[r,g,b,a]` entre 0 y 1 (o 0–255) o un nombre (`"blanco"`,
  `"rojo"`, `"transparente"`…). El fondo es transparente por defecto.
- **Sonido `.wav`** (PCM 16 bits mono): `wave` = `sine` (por defecto), `square`,
  `triangle`, `saw` o `noise`; `frequency` en Hz (440), `frequencyEnd` para un
  barrido, `duration` en segundos (0.2, máximo 10) y `volume` de 0 a 1 (0.6).

```json
{"command": "asset.create", "args": {"project": "MiJuego", "path": "Texturas/pelota.png", "shape": "circle", "width": 16, "color": "blanco"}}
```

`asset.info` describe cualquier archivo de `src/` para quien no puede verlo y
dice quién lo usa:

```json
{"ok": true, "result": {"project": "MiJuego", "path": "Texturas/pelota.png", "type": "Imagen", "size": 112,
  "image": {"width": 16, "height": 16, "channels": 4, "hasAlpha": true, "transparentPercent": 19,
            "averageColor": {"name": "blanco", "rgba": [1, 1, 1, 1]},
            "colors": [{"key": "A", "name": "blanco", "rgba": [1, 1, 1, 1], "percent": 81}],
            "opaqueBounds": {"x": 0, "y": 0, "width": 16, "height": 16},
            "preview": ["...AAAAAAAAAA...", ".AAAAAAAAAAAAAA.", "AAAAAAAAAAAAAAAA", "..."],
            "previewLegend": "cada letra es el color de \"colors\" con esa key; \".\" es transparente"},
  "usedBy": [{"id": 3, "name": "Pelota", "componentType": "SpriteRenderer"}]}}
```

Un WAV trae `audio` con `sampleRate`, `channels`, `bitsPerSample`,
`durationSeconds`, `peak`, `rms`, `silent` y `envelope` (20 dígitos de 0 a 9
con el volumen a lo largo del sonido); un tileset, sus medidas; un script, su
lenguaje y sus líneas. Otros formatos de audio solo informan el formato.

## Consultar escenas y objetos

`scene.objects` (y su alias `scene.hierarchy`) carga la escena completa y
devuelve la jerarquía recursiva de cada objeto con:

- `id`, `name`, `tag`, `active`
- `transform` (posición/rotación/escala local)
- `components` (array con `typeName` y las propiedades específicas de cada tipo:
  Transform, Script, Model, Color, …)
- `children` (recursivo)

`scene.object.get` busca por `id` o por `tag` (primera coincidencia recursiva).

## Compilar scripts

`script.compile` usa `ScriptRuntime` (BackendCpp + BackendJava) y compila todos
los `.cpp` y `.java` en `src<proyecto>/Scripts/`. Devuelve un resumen con
`compiled`, `failed`, `skipped` y el detalle por archivo.

`scene.script.compile` compila y carga el script de un objeto específico (si se
pasa `args.id`) o todos los scripts del proyecto (sin `id`):

```json
{"command": "scene.script.compile", "args": {"project": "MiProyecto", "id": 6}}
```

`scene.script.reload` fuerza recompilar y recargar el script de un objeto:

```json
{"command": "scene.script.reload", "args": {"project": "MiProyecto", "id": 6}}
```

## Crear y gestionar objetos de escena

`scene.object.create` crea un nuevo GameObject en la escena, con nombre y padre opcional:

```json
{"command": "scene.object.create", "args": {"project": "MiProyecto", "name": "Enemigo", "parentId": 0}}
```

Respuesta: `{"id": 9, "name": "Enemigo", "parentId": 0, "created": true}`.

**Por conjuntos.** Para armar una escena con menos llamadas:

- `scene.object.create` acepta `position` (y `rotation`, `scale`) y
  `components`. En toda la CLI `rotation` es `[ángulo, x, y, z]`: el ángulo en
  grados y el eje de giro (por ejemplo `[90, 0, 1, 0]` gira 90° sobre Y);
  `scene.object.settransform` y `scene.object.setcomponent` rechazan otro largo
  con un error que lo explica. `components` es una lista de componentes, cada uno con los argumentos de
  `scene.object.addcomponent` (`componentType`, `value`, `tint`, `size`…).
- `scene.objects.create` crea muchos objetos de una vez, cada uno como en
  `scene.object.create`.
- `scene.object.addcomponents` agrega los mismos componentes a un objeto
  (`id`) o a varios (`ids`); `scene.object.removecomponents` quita varios tipos
  (`componentTypes`).

Cada lote carga y guarda la escena una sola vez. Lo que falla de un elemento
(un objeto sin nombre, un componente desconocido, un id que no existe) queda
con su `error` en la entrada correspondiente y no frena al resto; la respuesta
dice cuántos se aplicaron (`applied`) y cuántos fallaron (`failed`). Si no se
aplicó nada, el comando devuelve error.

```json
{"command": "scene.objects.create", "args": {"project": "Invaders", "objects": [
  {"name": "Alien1", "position": [-4, 3, 0], "components": [{"componentType": "SpriteRenderer", "tint": [0, 1, 0, 1], "size": [0.6, 0.4]}]},
  {"name": "Alien2", "position": [-3, 3, 0], "components": [{"componentType": "SpriteRenderer", "tint": [0, 1, 0, 1], "size": [0.6, 0.4]}]}]}}
```

```json
{"command": "scene.object.addcomponents", "args": {"project": "Invaders", "ids": [3, 4], "components": [{"componentType": "Script", "value": "Scripts/Alien.cpp"}]}}
```

`scene.object.clone` clona un objeto existente con todos sus componentes (Script, Model, Color, AudioSource, SpriteRenderer, Collider, RigidBody). Con `name` el clon recibe ese nombre; sin él, el del original:

```json
{"command": "scene.object.clone", "args": {"project": "MiProyecto", "id": 6, "name": "Enemigo2", "parentId": 0}}
```

Respuesta: `{"id": 10, "name": "Enemigo2", "parentId": 0, "cloned": true}`.

**Rutas de assets en componentes.** `scene.object.addcomponent` y
`scene.object.setcomponent` reciben la ruta de un script, modelo, textura,
clip o tileset relativa a `src/` (`Scripts/Jugador.cpp`, `Texturas/bola.png`);
también se acepta con `src/` o `src<proyecto>/` delante, como la muestra
`script.list`. Mientras trabaja con la escena, la CLI fija la raíz de assets
del proyecto igual que el editor: en memoria la ruta queda absoluta (así
`scene.script.compile` encuentra el fuente) y al guardar el motor la vuelve
relativa. Las respuestas muestran siempre la ruta relativa. Un `Script` cuyo
archivo no existe se rechaza con `script_not_found`.

**Sprites.** `SpriteRenderer` sin textura dibuja un rectángulo del color
`tint` y del tamaño `size` (en unidades del mundo). Un objeto lleva un solo
sprite: un segundo `addcomponent` de `SpriteRenderer` actualiza el que ya tiene
(`"updated": true`). `addcomponent` y `setcomponent` aceptan `texture`, `tint`,
`size`, `uvRect` (`[u0, v0, u1, v1]`, para usar una celda de un spritesheet) y
`flipX` (espejado horizontal):

```json
{"command": "scene.object.setcomponent", "args": {"project": "MiProyecto", "id": 6, "componentType": "SpriteRenderer", "field": "size", "value": [0.3, 2]}}
{"command": "scene.object.addcomponent", "args": {"project": "MiProyecto", "id": 6, "componentType": "SpriteRenderer", "value": "Texturas/hoja.png", "uvRect": [0, 0, 0.25, 1], "flipX": true}}
```

**Efectos de pantalla.** `addcomponent` de `EfectoPantalla` recibe en `value`
el shader del proyecto y en `params` los parámetros del shader (reemplaza la
lista; un segundo `addcomponent` actualiza el componente). Cada parámetro es
`{name, type, value}` con `type` `float`, `vec2`, `vec3`, `vec4` o `color`
(tantos números como pide el tipo), o `{name, "type": "texture", path}`. El
resto (`mode`: `Camara` o `Zona`, `camera`, `shape`, `size`, `blendDistance`,
`priority`, `order`, `intensity`, `fadeIn`, `fadeOut`, `previewInEditor`) va
por `setcomponent` (ver `component.schema type=EfectoPantalla`).
`scene.object.get` muestra los valores en `properties` y los parámetros en
`params`.

Para revisar el shader antes de abrir el editor, `asset.shader.validate`
(`path` o `all=true`) lo compila con glslang, que viene dentro de la CLI: no
hace falta GPU ni instalar nada. Resuelve `#include "efecto_comun"` como el
motor, enlaza el fragmento con el vértice de los efectos y devuelve `valid` y,
por shader, `errors`/`warnings` con `source` (el archivo o el fragmento del
motor), `line` y `message`. Un shader con errores no es un fallo del comando:
responde `ok` con `valid: false`.

```json
{"command": "asset.shader.validate", "args": {"project": "MiProyecto", "path": "Efectos/tinte.frag"}}
```

```json
{"command": "scene.object.addcomponent", "args": {"project": "MiProyecto", "id": 6, "componentType": "EfectoPantalla", "value": "Efectos/tinte.frag", "params": [{"name": "uTinte", "type": "color", "value": [1, 0.2, 0.2, 1]}]}}
{"command": "scene.object.setcomponent", "args": {"project": "MiProyecto", "id": 6, "componentType": "EfectoPantalla", "field": "mode", "value": "Zona"}}
```

En `scene.object.get` el sprite se ve con `texture`, `tint` y `size` (y
`properties.uvRect`), y cada componente trae `typeName` legible
(`SpriteRenderer`, `Transform`…).

**Cámaras y demás componentes.** Lo que no es uno de los casos de arriba se
asigna por el catálogo de propiedades del motor, con el tipo y el rango que
declara (pasa por su historial: `scene.undo` lo deshace). `component.schema`
lista los campos de cada componente. `scene.object.addcomponent` acepta
directamente esos mismos campos, así que una cámara se puede crear ya
configurada; para la cámara: `projection`
(`Perspectiva`/`Ortografica`, también `perspective`/`orthographic` o el
índice), `orthoSize` (> 0), `fov` (1 a 179), `nearPlane`, `farPlane`, `speed`
y `pintar` (vista previa en vivo). El tipo se puede abreviar (`Camera`) y la
respuesta trae el valor leído de vuelta:

```json
{"command": "scene.object.setcomponent", "args": {"project": "MiProyecto", "id": 2, "componentType": "Camera", "field": "projection", "value": "orthographic"}}
{"command": "scene.object.setcomponent", "args": {"project": "MiProyecto", "id": 2, "componentType": "Camera", "field": "orthoSize", "value": 8}}
{"command": "scene.camera.setActive", "args": {"project": "MiProyecto", "id": 2}}
{"command": "scene.render", "args": {"project": "MiProyecto", "camera": "editor", "orthoSize": 12}}
{"command": "scene.object.addcomponent", "args": {"project": "MiProyecto", "id": 2, "componentType": "CameraComponent", "projection": "orthographic", "orthoSize": 8, "pintar": true}}
```

`scene.object.addcomponent` cubre el resto del catálogo con sus campos
principales: `Grid` (`visible`, `color`, `size`, `separation`), `Musica`
(`tracks`, `volume`, `fade`, `autoplay`, `loop`), `Light` (`lightType`,
`ambient`, `diffuse`, `specular`, `attenuation`), `Material`/`Materiales`
(`diffuse`, `specular`, `emission`, `shininess`, `uvScale`, `uvOffset`, mapas),
`Skybox` (`prefix`, caras, niebla), `Terreno` (`value`, `size`,
`detailDistance`), `Sombras` (`enabled`, `resolution`, `bias`, `strength`,
`radius`, `distance`; requiere una `Light`) y `InterfaceComponent`
(`value`/`html`, `active`, `anchor`, `offset`, `autoSize`, `size`, `z`). Los
colisionadores se pueden pedir por su nombre concreto (`EsfereCollider`,
`CubeCollider`, `MallaCollider`, `TerrenoCollider`) o con `Collider` y
`value.tipo`.

Un valor fuera de rango se rechaza con el motivo (`invalid_request`, por
ejemplo `CameraComponent.fov: el valor 500 es mayor que el maximo (179)`); un
campo que no existe devuelve la lista de campos y un objeto sin el componente,
`component_not_found`.

**Tilemaps.** Un objeto con `Tilemap` combina un tileset (JSON compatible con
el export de Tiled: `image`, `imagewidth`/`imageheight`, `tilewidth`/`tileheight`,
`columns`, `tilecount` y, opcionalmente, `tiles` con la propiedad `solid`) y una o
más capas de ids. El id `0` es celda vacía y el resto indexa el tileset. Las
capas se pueden inspeccionar y editar sin abrir el editor:

```json
{"command": "scene.object.addcomponent", "args": {"project": "MiJuego", "id": 6, "componentType": "Tilemap", "tileset": "Texturas/atlas.json", "layer": {"name": "Suelo", "width": 32, "height": 18, "collision": true}}}
{"command": "scene.tilemap.info", "args": {"project": "MiJuego", "id": 6}}
{"command": "scene.tilemap.paint", "args": {"project": "MiJuego", "id": 6, "layer": "Suelo", "layout": [[1,1,1,1],[1,0,0,1],[1,1,1,1]]}}
{"command": "scene.tilemap.tile.get", "args": {"project": "MiJuego", "id": 6, "layer": 0, "x": 0, "y": 0}}
```

`layer` acepta el índice (0-based) o el nombre de la capa. `paint` escribe una
celda (`x`,`y`,`tile`), una lista (`tiles`) o una matriz (`layout`) y reporta
`painted` y `cleared`; `tile: 0` borra. En `layout`/`tiles` las celdas fuera de
la capa se omiten, mientras que una celda suelta fuera de rango devuelve
`invalid_request`. Las ediciones de tilemap se guardan directamente en la
escena (no pasan por `scene.undo`).

`scene.object.removecomponent` quita un componente de un objeto por tipo:

```json
{"command": "scene.object.removecomponent", "args": {"project": "MiProyecto", "id": 6, "componentType": "Collider"}}
```

Respuesta: `{"componentType": "Collider", "id": 6, "removed": true}`.

**Borrar objetos, scripts y assets.** `scene.object.delete` borra un objeto; `scene.objects.delete` borra varios o todos (`ids=[...]` o `all=true`) con una sola confirmación.
con todos sus hijos. Antes guarda una copia (un prefab en
`<proyecto>/Memory/papelera/`), así `scene.undo` lo vuelve a poner donde estaba,
con sus componentes y un id nuevo:

```json
{"command": "scene.object.delete", "args": {"project": "MiProyecto", "id": 6}}
```

Respuesta: `{"id": 6, "name": "Padre", "deleted": true, "deletedIds": [6, 7], "undoable": true}`.

`script.delete` y `asset.delete` borran el archivo aunque algún objeto lo use:
los componentes que lo referencian se quitan de esos objetos (un Script, un
AudioSource, un Model, una interfaz, un sprite, un tilemap; en un Material solo
se vacía el mapa de textura) y la respuesta los lista. `asset.list` muestra qué
assets hay y de qué tipo:

```json
{"command": "asset.delete", "args": {"project": "MiProyecto", "path": "Sonidos/salto.wav"}}
```

Respuesta: `{"path": "Sonidos/salto.wav", "type": "Audio", "deleted": true, "referencesRemoved": [{"id": 3, "name": "Jugador", "componentType": "AudioSource"}]}`.

`script.delete` rechaza lo que no es `.java`/`.cpp` (`not_a_script`) y
`asset.delete` rechaza los scripts y los archivos que el motor no reconoce
como asset (`not_an_asset`): para esos queda `project.src.delete`.

**Papelera.** Nada de lo que se borra se pierde enseguida: los archivos y
carpetas de `src/` (`script.delete`, `asset.delete`, `project.src.delete`) y los
objetos de la escena (`scene.object.delete`) van a la papelera del proyecto,
`<proyecto>/Memory/papelera/`, fuera de `src/` (el motor no carga lo que hay
ahí). Cada borrado devuelve su `trashId`. `trash.list` muestra la papelera,
`trash.restore` devuelve una entrada a su lugar y vuelve a poner en los objetos
los Script, Model y AudioSource que se le quitaron, y los mapas de textura de
los Material; lo que no puede volver a poner lo lista en
`referencesNotRestored`. Si ya existe un archivo con esa ruta, pide
`overwrite: true`. Un objeto recuperado con `scene.undo` sale de la papelera, y
uno recuperado desde la papelera sale del historial de deshacer. `trash.empty`
borra para siempre, una entrada (`id`) o todo:

```json
{"command": "trash.restore", "args": {"project": "MiProyecto", "id": 3}}
```

Respuesta: `{"id": 3, "path": "Sonidos/salto.wav", "type": "Audio", "restored": true, "referencesRestored": [{"id": 3, "name": "Jugador", "componentType": "AudioSource"}], "referencesNotRestored": []}`.

`scene.object.unparent` desvincula un objeto de su padre (lo vuelve raíz):

```json
{"command": "scene.object.unparent", "args": {"project": "MiProyecto", "id": 6}}
```

Respuesta: `{"id": 6, "unparented": true}`.

`scene.object.settag` cambia la etiqueta de un objeto:

```json
{"command": "scene.object.settag", "args": {"project": "MiProyecto", "id": 6, "tag": "Enemigo"}}
```

Respuesta: `{"id": 6, "tag": "Enemigo", "tagged": true}`.

`scene.object.setactive` activa o desactiva un objeto:

```json
{"command": "scene.object.setactive", "args": {"project": "MiProyecto", "id": 6, "active": false}}
```

Respuesta: `{"id": 6, "active": false, "activated": true}`.

`scene.object.components` lista los componentes de un objeto con sus tipos
(nombres del catálogo del motor: `CameraComponent`, `InterfaceComponent`,
`UIComponent`, `Light`, `Grid`, `Musica`, `CubeCollider`…):

```json
{"command": "scene.object.components", "args": {"project": "MiProyecto", "id": 6}}
```

Respuesta: `{"id": 6, "components": [{"type": "Transform"}, {"type": "Script"}]}`.
Esos mismos nombres (y los alias `Camera`/`Interface`, o `Collider` en
general) se aceptan en `scene.object.removecomponent`.

`scene.object.findbytag` busca objetos por etiqueta:

```json
{"command": "scene.object.findbytag", "args": {"project": "MiProyecto", "tag": "Enemigo"}}
```

Respuesta: `{"tag": "Enemigo", "objects": [{"id": 6, "name": "Enemigo", "tag": "Enemigo", "active": true}], "count": 1}`.

`scene.object.findbyname` busca objetos por nombre:

```json
{"command": "scene.object.findbyname", "args": {"project": "MiProyecto", "name": "Enemigo"}}
```

Respuesta: `{"name": "Enemigo", "objects": [{"id": 6, "name": "Enemigo", "tag": "Enemigo", "active": true}], "count": 1}`.

`scene.object.getglobaltransform` devuelve el transform global (posición, rotación, escala) compuesto con la jerarquía de padres:

```json
{"command": "scene.object.getglobaltransform", "args": {"project": "MiProyecto", "id": 6}}
```

Respuesta: `{"id": 6, "position": [1.0, 2.0, 3.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}`.

## Crear archivos y carpetas

`project.src.create` crea estructura dentro de `src<proyecto>/`:

- `args.file: false` (default) → crea un directorio (incluye los padres)
- `args.file: true` → crea un archivo con `args.content` opcional

Ejemplo archivo:

```json
{"command": "project.src.create", "args": {"project": "MiProyecto", "path": "Scripts/Enemigo.cpp", "file": true, "content": "#include ..."}}
```

Ejemplo directorio:

```json
{"command": "project.src.create", "args": {"project": "MiProyecto", "path": "Scripts/Enemigos"}}
```

`project.fs.create` y `file.create` operan sobre el vfs `<proyecto>/fs/` en vez
de `src/`: crean respectivamente un directorio y un archivo dentro de `fs/`.

## Importar una carpeta completa (recursivo)

`project.dir.import` copia una carpeta externa completa (recursivamente) dentro
de `src<proyecto>/`. Útil para importar assets por lotes (sprites, tilesets,
etc.).

Argumentos:

- `args.project` (string, requerido): nombre del proyecto destino.
- `args.source` (string, requerido): ruta absoluta de la carpeta origen.
- `args.path` (string, requerido): ruta relativa destino dentro de `src<proyecto>/`.
- `args.overwrite` (bool, opcional, default `false`): si el destino existe, permite reemplazarlo.

Ejemplo:

```json
{"command": "project.dir.import", "args": {"project": "MiProyecto", "source": "/home/usuario/Sprites", "path": "Assets/Sprites"}}
```

Respuesta:

```json
{"ok": true, "result": {"project": "MiProyecto", "source": "/home/usuario/Sprites", "destination": "Assets/Sprites", "filesCopied": 42, "overwrite": false}}
```

## Consultar diagnósticos

Cada proyecto tiene su propio registro de diagnósticos, compartido con el
editor: `Proyects/<Proyecto>/Memory/Diagnosticos/diagnosticos.jsonl`. Lo que no
pertenece a un proyecto va al registro global de la raíz de datos del motor
(`logs/FunshiEngineGL_diagnosticos.jsonl`).

`diagnostics.list` devuelve los eventos de uno de esos registros:

- `args.project` (opcional): proyecto cuyo registro se lee. Sin él se lee el
  global. Un proyecto inexistente responde `invalid_project`.
- `args.limit` (opcional): cantidad máxima de eventos a devolver, con techo en
  1000. Default 100.

Cada evento incluye `timestamp`, `level`, `module`, `message`, `project`,
`exception` y `stack`; el resultado lleva además `project` (vacío si es el
global). En la TUI, la sección Diagnósticos muestra el registro del proyecto
activo y lo nombra en su título; la caja de comandos y Silvy completan
`project` con el proyecto activo.

`diagnostics.clear` borra el registro del proyecto indicado (o el global sin
`project`); los demás registros no se tocan.

```json
{"command": "diagnostics.list", "args": {"project": "MiProyecto", "limit": 20}}
```

## Validar extensiones de archivo (assets)

`asset.validar` valida si una extensión de archivo es soportada y devuelve su tipo (model, texture, audio):

```json
{"command": "asset.validar", "args": {"path": "modelo.fbx"}}
```

Respuesta: `{"extension": "fbx", "path": "modelo.fbx", "supported": true, "type": "model"}`.

`asset.extensions` lista todas las extensiones soportadas agrupadas por tipo:

```json
{"command": "asset.extensions", "args": {}}
```

Respuesta: `{"model": ["obj", "fbx", ...], "texture": ["png", "jpg", ...], "audio": ["wav", "ogg", ...]}`.

## Deshacer y rehacer (undo/redo)

`scene.undo` deshace la última operación registrada en el historial de la escena (settag, setactive, setparent, unparent, create, clone, removecomponent, addcomponent). El historial se persiste en `<proyecto>/Memory/undo_history.json`.

```json
{"command": "scene.undo", "args": {"project": "MiProyecto"}}
```

`scene.redo` rehace la última operación deshecha:

```json
{"command": "scene.redo", "args": {"project": "MiProyecto"}}
```

## Guardado automático (dirty tracking)

`scene.autosave` guarda todos los objetos marcados como dirty (modificados desde la última carga/guardado) y los marca como limpios. Los comandos de modificación (settag, setactive, addcomponent, removecomponent, setparent, unparent, create, clone) marcan automáticamente los objetos afectados como dirty. El dirty flag se persiste en el binario de cada objeto.

```json
{"command": "scene.autosave", "args": {"project": "MiProyecto"}}
```

Respuesta: `{"saved": 1, "total": 4, "autosaved": true}`.

## Establecer campo de script

`scene.object.setfield` establece un campo reflejado de un componente Script del objeto, buscándolo por nombre. El valor se envía como `{"value": {"v": <valor>}}`:

```json
{"command": "scene.object.setfield", "args": {"project": "MiProyecto", "id": 6, "field": "vida", "value": {"v": 100}}}
```

Soporta tipos: int, float, double, bool, string, vec3.

## Tilemaps (mapas de tiles 2D)

Para inspeccionar y editar capas y celdas de un componente `Tilemap` sin abrir el editor:

- `scene.tilemap.info` (`id`): devuelve el tileset configurado, validez y lista de capas con tamaño, visibilidad, colisión y cantidad de celdas pintadas.
- `scene.tilemap.layer.add` (`id`, `width`, `height`, `name?`, `collision?`, `visible?`): agrega una capa vacía (id `0` = celda vacía).
- `scene.tilemap.layer.set` (`id`, `layer`, `newName?`, `visible?`, `collision?`): modifica metadatos de una capa por índice o nombre.
- `scene.tilemap.layer.remove` (`id`, `layer`): elimina una capa.
- `scene.tilemap.paint` (`id`, `layer`, `x?`, `y?`, `tile?` | `tiles?` | `layout?`): pinta una celda, una lista de celdas o una matriz `[[...]]` de ids de tile (`0` borra).
- `scene.tilemap.tile.get` (`id`, `layer`, `x`, `y`): lee el id del tile en `(x, y)`.

## Interfaz nativa (`UIComponent`) e Interfaz gráfica unificada (`InterfazGrafica`)

- `scene.ui.list` (`id?`): inspecciona los widgets del `UIComponent` de un objeto (o de todos los objetos con HUD nativo si se omite `id`), incluyendo `textAlign` (`left`, `center`, `right`) y `wordWrap`.
- `scene.ui.widget.set` (`id`, `widgetId`, `type?`, `anchor?`, `position?`, `size?`, `color?`, `textColor?`, `text?`, `textSize?`, `textAlign?`, `wordWrap?`, `texture?`, `visible?`): crea o actualiza un widget en el lienzo nativo.
- `scene.ui.widget.remove` (`id`, `widgetId`): quita un widget por identificador.
- `scene.ui.group.set` (`id`, `prefix?`, `widgetIds?`, `visible?`, `deltaPosition?`, `color?`, `textColor?`): modifica en lote un conjunto de widgets en una sola operación guardada. Si `id` es un objeto con **Canvas**, trabaja sobre sus objetos hijos: elige por el nombre de cada elemento (`prefix` y/o `widgetIds`), `visible` lo activa o desactiva, `deltaPosition` suma a la posición del `RectTransformUI`, `color` cambia el color del panel, la imagen o el botón (normal) y `textColor` el de su texto. Responde `modified` (nombres) y `elements` (`{id, name}`).
- `scene.ui.layout` (`id?`, `name?`, `width?`, `height?`, `onlyVisible?`): calcula los rectángulos exactos en píxeles de los widgets UI para una resolución dada y reporta alertas `out_of_bounds` y `button_overlap`. En un Canvas, cada widget y cada alerta traen además el id del objeto hijo (`elementId`, o `elementIdA`/`elementIdB` en `button_overlap`).
- `scene.ui.layer.add` (`id`, `layerId`, `layerType`: `nativa | web | kotlin`, `z?`, `html?`, `script?`, `className?`, `active?`): incorpora una capa al componente unificado `InterfazGrafica` del objeto (lo crea automáticamente si no existe), permitiendo combinar interfaces nativas, HTML/Web y Kotlin UI en un mismo objeto.
- `scene.ui.layer.set` (`id`, `layerId`, `active?`, `z?`, `html?`, `script?`, `className?`, `state?`): actualiza propiedades de una capa o entradas del estado compartido (`EstadoInterfazCompartido`).
- `scene.ui.layer.remove` (`id`, `layerId`): retira una capa de `InterfazGrafica`.

## Scripting multi-lenguaje, exportación a Android y gestión de toolchains

- `script.list` y `script.compile` reconocen scripts en **C++ (`.cpp`)**, **Java (`.java`)**, **Rust (`.rs`)** y **Kotlin (`.kt`)**.
- `project.src.patch` (`path`, `target`+`replacement` o `edits`, `all?`, `compile?`): aplica parches exactos e incrementales sobre archivos de `src/` de forma atómica sin reescribir el archivo entero.
- `project.export` acepta `platform="android"` junto con `packageName`, `versionCode`, `versionName`, `orientation` (`landscape | portrait | sensor`), `abis` (`["arm64-v8a", "x86_64"]`), `aab`/`androidFormat`, `outputDir`, `gradleOnly`, `deploy` y `serial` para generar, compilar y opcionalmente desplegar el APK/AAB en un dispositivo conectado.
- `export.inspect` (`path?`, `checkScripts?`): audita un `.apk` o carpeta exportada verificando `JuegoExportado.json`, `funshi_manifest.txt`, `funshi_build_id.txt`, `InputActions.json`, archivos ocultos (dotfiles) y assets citados en scripts que falten en el paquete.
- `android.devices`: lista los dispositivos y emuladores Android detectados por `adb` con serial, estado, modelo y nivel de SDK.
- `android.deploy` (`apk?`, `serial?`, `packageName?`, `launch?`, `clearLogs?`): instala el APK con `adb install -r` y opcionalmente lanza la app (`monkey`) en el dispositivo.
- `android.logcat` (`serial?`, `tags?`, `lines?`, `sinceClear?`, `filter?`): obtiene las últimas líneas del logcat filtradas por etiquetas del motor (`FunshiEngine`, `FunshiAudio`, `FunshiAndroid`, `AndroidRuntime`).
- `android.screenshot` (`output`, `serial?`): captura la pantalla actual del dispositivo Android a un PNG local (`adb exec-out screencap -p`).
- `project.save.get` / `project.save.set` / `project.save.clear` (`file`, `content?`, `target?`: `local | android`, `serial?`, `packageName?`): inspecciona, escribe o limpia archivos de guardado tanto locales (`saveDir`) como remotos en Android (`adb shell run-as`).
- `asset.audio.info` (`path`): analiza un WAV en `src/` reportando formato PCM/float, canales, frecuencia de muestreo, profundidad de bits, duración, picos/RMS en dBFS y detección de clipping.
- `toolchain.status` (`target?`: `android | desktop | java | kotlin | rust | emulator | scrcpy`): inspecciona las dependencias de exportación, scripting y entorno de pruebas móvil (`adb`, Android Emulator y `Genymobile/scrcpy` Apache-2.0) junto a los dispositivos Android conectados.
- `toolchain.install` (`target`, `update?`): descarga e instala o actualiza el toolchain portable dentro de `<datos>/Toolchains/`.

## Spritesheets y validación de tilesets

Delegados en `FunshiEngineAssets`:

- `asset.sprite.slice` (`path`, `cols`/`rows` o `cellWidth`/`cellHeight`, `margin?`, `spacing?`, `skipEmpty?`, `writeFiles?`, `outputDir?`, `prefix?`): calcula los `uvRect` exactos de cada fotograma (y opcionalmente exporta cada celda como PNG individual).
- `asset.tileset.validate` (`path`): verifica que un tileset JSON estilo Tiled tenga dimensiones, columnas, `tilecount` e imagen referenciada consistentes.

Con glslang (compilado dentro de la CLI):

- `asset.shader.validate` (`path` o `all`): compila los shaders `.frag`/`.vert` del proyecto sin GPU y da los errores con archivo y línea (ver *Efectos de pantalla*).

## Acciones de entrada del juego (Input Actions)

Gestiona el mapa semántico de controles del proyecto (`<Proyecto>/Memory/InputActions.json`), consumido por los scripts (`accionActiva`, `accionPresionada`, `accionValor`, `accionEje2D`, etc.) y por `scene.simulate`:

- `input.actions.list`: lista todas las acciones y sus bindings configurados en el proyecto.
- `input.action.set` (`name`, `type?`: `digital | axis1d | axis2d`, `bindings?`): crea o actualiza una acción.
- `input.action.remove` (`name`): elimina una acción por nombre.
- `input.binding.add` (`name`, `code`, `device?`: `teclado | mouse_boton | mouse_eje | gamepad_boton | gamepad_eje | tactil_virtual`, `scale?`, `component?`, `deadzone?`): agrega un binding a una acción.
- `input.binding.remove` (`name`, `index?` | `code` + `device?`): quita un binding específico.
- `input.preset.apply` (`preset`: `fps | platformer2d | topdown`): aplica una plantilla de controles multiplataforma (teclado, mouse, gamepad y táctil virtual).
- `scene.simulate`: acepta en `inputs` tanto teclas crudas como acciones semánticas `{"frame": 5, "action": "Saltar", "state": "down"|"up"|"pressed", "x"?: 1.0, "y"?: 0.0}`.

## Manejar el editor abierto (`editor.*`)

Los comandos `editor.*` hablan con el editor que está abierto, por su canal de control local (UDP en `127.0.0.1`, con el token que el editor anota en `<FUNSHI_HOME>/registry/engine-control.json`). Sirven para probar un juego en el modo Juego o en la Depuración sin tocar la ventana. Necesitan un editor con canal de control (compilado desde `master` del motor); con un editor anterior o sin editor abierto responden `editor_not_running`.

| `command` | Argumentos | Resultado |
|---|---|---|
| `editor.status` | ninguno | Estado (`menu`, `editing`, `debugging`, `playing`), `paused`, proyecto, escena, cuadro y teclas mantenidas. |
| `editor.play` / `editor.debug` | ninguno | Arranca el modo Juego o la Depuración (como el botón Jugar o F5). Devuelve `changed`. |
| `editor.pause` / `editor.resume` | ninguno | Pausa (F6) o reanuda la simulación. |
| `editor.stop` | ninguno | Detiene la simulación y vuelve a editar (F7). |
| `editor.reset` | ninguno | Reinicia la simulación al estado inicial de la escena. |
| `editor.step` | `frames` (1 a 10000, default 1) | Corre esos cuadros y vuelve a pausar; responde al terminar. |
| `editor.keys` | `hold`, `tap`, `release` (lista o `"W,A"`), `releaseAll` (bool) | Teclas para los scripts, con sus mismos nombres (`W`, `SPACE`, `LEFT_SHIFT`…). `tap` se suelta después de un cuadro simulado. |
| `editor.mouse` | `dx`, `dy` (píxeles), `button` (`left`\|`right`\|`middle`), `action` (`press`\|`release`\|`click`, default `click`) | Movimiento y botones del mouse para los scripts. |
| `editor.screenshot` | `output` (requerido; relativa al proyecto si se da `project`, si no al directorio actual), `project` (opcional) | PNG de la ventana del editor tal como se ve. |
| `editor.console` | `limit` (1 a 500, default 50), `module` (default `Script`; vacío = todos), `contains`, `since` (`play` default, `session`, `all`) | Últimas líneas de la consola: desde el último Jugar/Depurar, desde que se abrió el editor o también sesiones anteriores. |
| `editor.stats` | — | Contadores de rendimiento del editor: `frame` (último cuadro) y `average` (promedio de hasta 60) con llamadas de dibujo, triángulos, objetos dibujados y descartados, pasadas y mallas de sombra, ms de cuadro, dibujo y física, y cuerpos activos, dormidos y pares de la fase ancha. |

Todos aceptan `timeoutMs` (espera máxima de la respuesta; default 5000, y en `editor.step` al menos `2000 + 50 × frames`).

Errores propios de la CLI: `editor_not_running` (no hay registro del editor o su proceso ya no existe; código de salida 4), `editor_unreachable` (no se pudo enviar el pedido), `editor_protocol_mismatch` (versión de protocolo distinta) y `editor_timeout` (el editor no contestó a tiempo). Los errores que devuelve el editor (`not_simulating`, `busy`, `invalid_key`…) llegan con su mismo código; la lista completa está en `doc/CANAL_CONTROL_EDITOR.md` del motor.

```bash
FunshiCLI editor.play
FunshiCLI editor.pause
FunshiCLI editor.keys hold=W
FunshiCLI editor.step frames=120
FunshiCLI editor.screenshot output=/tmp/captura.png
FunshiCLI editor.console contains="[Prueba]"
FunshiCLI editor.stats
FunshiCLI editor.stop
```

## Códigos de salida

| Código | Significado |
|---:|---|
| `0` | Solicitud completada con éxito. |
| `1` | Falló una operación (crear proyecto, importar, compilar, etc.). |
| `2` | Argumentos o solicitud JSON inválidos, archivo de solicitud inaccesible o comando desconocido (error de uso). |
| `3` | El proyecto indicado (`args.project`) no existe o no tiene estructura válida. |
| `4` | Recurso no encontrado (objeto, asset, carpeta origen) o una ruta intentó escapar del directorio permitido. |
| `5` | Fallo de E/S al crear o copiar un archivo/directorio. |
