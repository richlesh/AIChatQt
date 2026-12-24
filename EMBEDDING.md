# Embedding AIChatQt in a Qt app

AIChatQt is two static libraries: `AIChatQt::core` (headless: QtCore + QtNetwork) and `AIChatQt::ui`
(the chat panel and dialogs: Widgets, WebEngineWidgets, WebChannel). Qt 6.4 or newer, C++20.

## Option A: git submodule (same layout as the Java AIChat)

```
git submodule add https://github.com/richlesh/AIChatQt.git aichat
git -C aichat checkout v<version>
```

Clone with `git clone --recurse-submodules <url>` (or `git submodule update --init`). CI checkouts need `submodules: recursive`.

```cmake
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network WebChannel WebEngineWidgets)
add_subdirectory(aichat)                       # builds only the libraries
target_link_libraries(myapp PRIVATE AIChatQt::ui Qt6::Widgets)
```

As a sub-project, `AICHATQT_BUILD_TESTS`, `AICHATQT_BUILD_PROOF`, `AICHATQT_BUILD_APP`, `AICHATQT_BUILD_CLI` and
`AICHATQT_INSTALL` default to OFF; set them ON to build them. `AICHATQT_BUILD_UI=OFF` builds only `AIChatQt::core`.

## Option B: installed package

```
cmake -S aichat -B build-aichat -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<Qt> -DCMAKE_INSTALL_PREFIX=<prefix>
cmake --build build-aichat && cmake --install build-aichat
```

```cmake
find_package(AIChatQt REQUIRED)               # with -DCMAKE_PREFIX_PATH=<prefix>
target_link_libraries(myapp PRIVATE AIChatQt::ui)
```

The package finds Qt6 (Core Network Widgets WebEngineWidgets WebChannel) itself. The bundled static
dependencies (cmark-gfm, yaml-cpp) are installed with it under the names `AIChatQt::aichat_*` and linked
privately.

## Dependencies

- **Resources** (`:/` qrc files for the chat page, vendors, generic config) are initialized by the libraries
  themselves (`Q_INIT_RESOURCE` in the code that uses them), so the host needs no extra call.
- **yaml-cpp, cmark-gfm** are fetched with FetchContent and their options are restored afterwards. If your
  host already defines `yaml-cpp::yaml-cpp` it is reused; `-DAICHATQT_USE_SYSTEM_YAML_CPP=ON` uses
  `find_package(yaml-cpp)`. cmark-gfm's own install rules are excluded from your `cmake --install`.

## Builder API

```cpp
#include "aichat/ui/AIChatPanel.h"
using aichat::ui::AIChatPanel;

AIChatPanel *panel = AIChatPanel::Builder()
    .editor(&myEditor)                    // required: aichat::DocumentEditor
    .contentType("Markdown")              // tells the model what the document is
    .systemPrompt("You help edit ...")
    .contextProvider("Selection", [] { return currentSelection(); })   // extra text sent with each prompt
    .systemPromptDocs({"/documentation/doc-index.txt"})   // index files appended to the system prompt
    .documentRetriever(retriever)         // optional RAG (aichat::DocumentRetriever)
    .chatColors(colors)                   // aichat::ChatColors; empty = use Preferences
    .onPromptNag([] { /* host shows its own "set up a vendor" hint */ })
    .preferences(prefs)                   // optional shared_ptr<Preferences>
    .llmClient(client)                    // optional (tests, custom backends)
    .build(parentWidget);                 // nullptr if no editor was set
```

`aichat::DocumentEditor` (core/include/aichat/ChatModel.h): implement `text()`, `setText()`, and optionally
`filePath()` and `contextText()`. All calls happen on the GUI thread.

Other panel calls: `submitPrompt()` (any thread), `setDarkMode()`, `setChatColors()`, `refreshPreferences()`,
`updateFont()`, `copySelection()`, `session()`.

## Dialogs

- `aichat::ui::AIChatPreferencesDialog(prefs, &colors, parent)`: vendor, model, API key, fonts, colors. After
  `exec()`, read `preferences()` and `chatColors()` (when you pass colors the host owns them), then call
  `panel->refreshPreferences()` and `panel->setChatColors(...)`.
- `aichat::ui::GenericVendorDialog`: edits the YAML of the "Generic" vendor (`generic.yml`).

## Startup checklist

```cpp
QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);   // before QApplication (WebEngine)
QApplication app(argc, argv);
aichat::GenericVendorConfig::applyTrustStore();                // early, before any HTTPS request
```

- Linux containers/CI: run WebEngine with `QTWEBENGINE_CHROMIUM_FLAGS=--no-sandbox` (only where the sandbox is
  unavailable; do not ship that in production).
- No display: `QT_QPA_PLATFORM=offscreen`.

## Threading

The panel and all dialogs live on the GUI thread. LLM calls run on worker threads inside `ChatSession`; results
are marshalled back. `submitPrompt()` is safe from any thread. The `contextProvider` callbacks and
`DocumentEditor` methods are called on the GUI thread.

## Plain-text fallback

If WebEngine cannot start, or `AICHAT_NO_WEBENGINE=1` is set, the panel shows a plain-text transcript
(`panel->usesWebView()` is false). The app still links WebEngine; this is a runtime fallback only.

## Deployment

`macdeployqt` and `windeployqt` must bundle QtWebEngine (QtWebEngineProcess, resources, locales); use the
current Qt tools and check the output for `QtWebEngineCore`. On Linux ship the Qt WebEngine libraries or build against the distro's.

## Configuration files

Settings live in `~/.config/glowingcat/` (Windows: `%USERPROFILE%\.config\glowingcat`), the same files the Java AIChat apps
use, so Java and Qt apps share vendor, model and keys. The directory is created owner-only (700).

## Example

`examples/minimal-host` is a QMainWindow with a QPlainTextEdit and the chat panel. Build with
`cmake -S examples/minimal-host -B build-ex` (submodule route) or add `-DUSE_INSTALLED_AICHAT=ON`; run
`build-ex/minimal-host --selftest` to check it starts.
