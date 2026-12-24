<div style="float: left;margin-right:10pt;">

![](assets/app_icon_256.png){width=256}

</div>

# AIChatQt User Guide

**Version 0.1.0**

AIChatQt is the C++ / Qt 6 port of the Glowing Cat AI Chat panel for Linux, macOS, and Windows. It is an embeddable chat panel that connects to a large language model (LLM) service, and a small demo application (**aichat-app**, window title *AIChat Demo*) that hosts the panel next to a Markdown editor.

> The icon above is the template's placeholder icon. Replace `assets/app_icon_256.png` with the AIChatQt icon.

---

<div style="clear: left;">

## Table of Contents

- [Getting Started](#getting-started)
- [The Main Window](#the-main-window)
- [Menus](#menus)
- [Features](#features)
- [AI Assistant](#ai-assistant)
- [File Locations](#file-locations)
- [Platform Support](#platform-support)
- [Troubleshooting](#troubleshooting)
- [License](#license)

---

## Getting Started

When you launch **aichat-app**, it opens an empty, untitled Markdown document (window title *Untitled - AIChat Demo*) with the AI chat panel docked at the right edge. The demo does not reopen a previous document.

1. Open **Help > AI Settings...**.
2. Choose a vendor, enter your API key, and choose a model (see [Setting Up a Vendor and API Key](#setting-up-a-vendor-and-api-key)).
3. Click **OK**, type a request in the chat panel, and press **Enter**.

If you embed the panel in your own application instead, the host application provides the menus described here. See `EMBEDDING.md` in the AIChatQt source tree.

---

## The Main Window

The window has a plain-text editor for your document in the center and the AI chat panel at the right.

![Main window - placeholder: assets/main_window.png](assets/main_window.png)

The window title shows the document name, a modified marker, and *AIChat Demo*. Closing the window or choosing **New** or **Open...** with unsaved changes asks *Save changes to the document?* with **Save**, **Discard**, and **Cancel**.

---

## Menus

aichat-app uses the standard menu bar of the platform (the system menu bar on macOS, the window's menu bar on Windows and Linux). There is no application-specific menu with About or Quit items in the demo.

| Menu | Item | Shortcut | What it does |
|------|------|----------|--------------|
| **File** | **New** | platform standard | Starts an empty document. |
| | **Open...** | platform standard | Opens a `.md`, `.markdown`, or `.txt` file (or any file via *All files*). |
| | **Save** | platform standard | Saves to the current file; asks for a name if there is none. |
| | **Save As...** | platform standard | Saves under a new name (filter: Markdown `*.md *.markdown`). |
| **Edit** | **Undo**, **Redo** | platform standard | Undo or redo in the editor. |
| | **Improve Writing (AI)** | **Option+Cmd+I** (macOS), **Ctrl+Alt+I** (Windows, Linux) | Asks the AI to improve the selected text, or the whole document if nothing is selected. See [Improve Writing](#improve-writing). |
| **View** | **Dark Mode** (checkable) | none | Switches the editor and the chat panel between light and dark. |
| **Help** | **AI Assistant** (checkable) | none | Shows or hides the chat panel. It is shown at startup. |
| | **AI Settings...** | none | Opens the **AI Settings** dialog. |

Dark mode is not remembered between launches (the demo starts in light mode).

---

## Features

- Markdown editor with New, Open, Save, and Save As.
- An AI chat panel that can read the current document, propose reviewable changes, search the web, and work with files in a folder you choose.
- Light and dark appearance.
- Settings shared with the Glowing Cat Java apps (see [File Locations](#file-locations)).

---

## AI Assistant

### Configuring and Using AI Chat

AIChatQt includes an AI chat panel. You connect it to an LLM service of your choice, and it can read your current document, suggest changes you can review, search the web, and work with files in a folder you choose. AIChatQt does not include an AI service of its own: you supply an account and an API key with a vendor (or run a local model with Ollama).

#### Opening the Chat Panel

Show or hide the chat panel with **Help > AI Assistant**. The panel sits at the right edge of the window and has three parts:

- The **conversation** at the top.
- The **input box** at the bottom, with **Send** and **Clear** buttons.
- A **status area** under the input box that shows how much text is being sent and the folder the AI may use.

![AI Chat panel - placeholder: assets/aichat_panel.png](assets/aichat_panel.png)

#### Setting Up a Vendor and API Key

Open **Help > AI Settings...**. The **AI Settings** dialog has an **LLM Connection** section:

| Field | What to enter |
|-------|---------------|
| **Vendor** | The company or service that provides the model. |
| **Model** | The model to use. After you pick a vendor and enter an API key, the list is filled in from the vendor automatically. You can also type a model name. |
| **API Key** | The secret key from your vendor account. It is shown as dots. |
| **Endpoint** | Shown only for the **Generic OpenAI API** vendor. The base URL of an OpenAI-compatible server, for example `http://myserver:8000/v1`. |
| **Get API key...** | A link that opens the vendor's page for creating a key. Not shown for Generic and Generic OpenAI API. |
| **Configure...** | Shown only for the **Generic** vendor. Opens the YAML editor described under [Generic (YAML) Vendor](#generic-yaml-vendor). |

Steps:

1. Choose a **Vendor**. Changing the vendor clears the API Key field and the model list.
2. Click **Get API key...** if you need a key, sign in at the vendor's site, create a key, and copy it.
3. Paste the key into **API Key**. Half a second after you stop typing, AIChatQt asks the vendor for its list of models and fills in **Model**.
4. Choose a **Model** and click **OK**.

![AI Settings dialog - placeholder: assets/aichat_settings.png](assets/aichat_settings.png)

The model list is only fetched when an API key is present. The exceptions are **Ollama** and **Generic OpenAI API** (which needs an Endpoint), and **Generic**, which are fetched without a key. If the list stays empty, check the key, the endpoint, and your network connection; you can still type a model name into the **Model** field by hand.

Clicking **OK** saves your settings and the next message you send uses the new vendor, model, and key. If the settings cannot be written you see *The settings could not be saved.* **Cancel** discards the changes.

#### Supported Vendors

| Vendor | How it connects | Notes |
|--------|-----------------|-------|
| Alibaba | OpenAI-compatible | |
| Amazon Bedrock | OpenAI-compatible | |
| Anthropic | Native Anthropic API | |
| Cerebras | OpenAI-compatible | |
| DeepSeek | OpenAI-compatible | |
| Generic | YAML-configured | For custom or corporate APIs. See below. |
| Generic OpenAI API | OpenAI-compatible, custom endpoint | Enter the **Endpoint**. |
| Google | OpenAI-compatible | |
| Groq | OpenAI-compatible | |
| IBM watsonx | OpenAI-compatible | |
| Meta | OpenAI-compatible | |
| Microsoft Azure | OpenAI-compatible | The built-in address contains the placeholder `YOUR_RESOURCE_NAME`. Use **Generic** or **Generic OpenAI API** with your own resource address. |
| Mistral | OpenAI-compatible | |
| Moonshot AI | OpenAI-compatible | |
| Ollama | OpenAI-compatible | Talks to `http://localhost:11434/v1`. Runs models on your own computer; no API key is needed. |
| OpenAI | OpenAI-compatible | |
| Perplexity | OpenAI-compatible | |
| xAI | OpenAI-compatible | |

The default vendor and model for a new installation are **OpenAI** and `gpt-4o`.

#### Using a Local Model with Ollama

1. Install and start [Ollama](https://ollama.com) and download a model (for example `ollama pull qwen3`).
2. In **AI Settings...**, choose **Ollama**. Leave **API Key** empty.
3. Choose one of your installed models in **Model**.

If your app indexes its own documentation (see [Document Context](#document-context-and-the-local-index)), also run `ollama pull nomic-embed-text` for better results. Models that do not support tool calls (for example some small models) answer without web search, files, or commands.

#### Generic (YAML) Vendor

Choose **Generic** and click **Configure...** to open the **Generic Vendor Configuration** window, a text editor holding a YAML description of your service's HTTP API. Use it for custom, corporate, or non-OpenAI APIs.

- **URI, Method, Headers, Body** describe the request. Variables you can use are `${AUTH_TOKEN}` (your API key, or the token fetched by the optional `Auth` section), `${MODEL}`, `${PROMPT}` (the current message), `${MESSAGES}` (the whole conversation as a JSON list), `${MESSAGES_NO_SYSTEM}`, `${SYSTEM_PROMPT}`, and `${GUID}` (a conversation ID that is renewed when you click **Clear**).
- **ConversationMode** is `single-shot` (the server keeps the history; only the current prompt is sent with the GUID) or `multi-turn` (the whole history is sent each time).
- **Response: ContentPath** says where the answer is in the reply, for example `choices[0].message.content`.
- **Models** describes how to list models. **Embedding** optionally names an embedding endpoint.
- **Auth** optionally exchanges your API key for a temporary access token (OAuth or IBM IAM style) and caches it until it expires.
- **TrustStore** optionally names a Java keystore holding the certificates to trust, for corporate proxies or self-signed certificates. The keystore types **JKS**, **JCEKS**, and **PKCS12** are supported. PKCS12 files protected with the old RC2 / 3DES encryption are refused; re-create the file with AES encryption (for example with a current OpenSSL or `keytool`). Only the trusted certificates are used; private keys in the file are ignored. When a TrustStore is set, it replaces the system's default set of trusted certificates for the whole application.

Click **OK** to save, **Cancel** to discard, or **Reset to Defaults** to restore the template (you are asked *Reset YAML to the default template?*). If the file cannot be written you see *The configuration could not be saved.* The configuration is stored in `~/.config/glowingcat/generic.yml`. The first time the chat panel runs, it also copies example configurations for Amazon Bedrock, Anthropic, IBM watsonx, Microsoft Azure, and OpenAI into a folder named **AI Config Examples** on your Desktop (if you have a Desktop folder and the folder does not already exist).

With the Generic vendor the AI answers in plain chat only; the agent tools listed below are not used.

#### Web Search (Optional)

The AI can search the web only after you set up a search provider. In **AI Settings...** under **Web Search**:

1. Choose a **Provider**: **Brave Search** or **Tavily**.
2. Click **Get API key...** to open the provider's key page, then paste the key into **API Key**.

Until a key is entered, web search is off for the AI. Each provider keeps its own key.

#### Appearance

The **Appearance** section of the dialog controls **Font** and **Size** for the conversation, **Code Font** and **Code Size** for code blocks, and the colors of the **User Bubble** and **AI Bubble** with their **Text** colors. Click a color swatch to open a color chooser. The colors are saved with the AI settings. The light or dark theme of the panel follows **View > Dark Mode** in aichat-app (an embedding application chooses how to drive it).

#### Talking to the AI

Type in the input box and press **Enter** to send. Press **Shift+Enter** to start a new line. **Clear** erases the conversation (and starts a new conversation ID for Generic vendors). While the AI is working, a **Thinking...** indicator with a cancel button appears; click it to stop the request.

Each message you send also carries, for that one request only:

- The current date and time.
- The current document's path and text (see [limits](#limits)).
- Extra context the host app provides (aichat-app adds the word count of the document).
- Relevant passages of the app's built-in documentation, if the app supplies any.

The conversation history keeps only your own words and the AI's answers, not this extra context.

Responses are formatted for reading:

- Markdown, including headings, lists, tables, task lists, strikethrough, and links.
- Syntax-highlighted code blocks (highlight.js). Blocks longer than 15 lines start collapsed, with a **Show** / **Hide** control.
- Math written between `$...$`, `$$...$$`, `\(...\)` or `\[...\]`, rendered with MathJax.
- Mermaid diagrams written in a code block labeled `mermaid`.
- Emoji shortcodes such as `:tada:`, subscript `~x~`, superscript `^x^`, and GitHub-style callouts such as `> [!NOTE]`.
- A **copy** button on each answer that copies the raw Markdown. Code blocks have their own copy button.
- Images and diagrams can be opened in a lightbox viewer (right-click an image or diagram). The lightbox can save the image.
- Light and dark themes follow the app's theme.

Select text in the conversation and use the Copy command (**Cmd+C** / **Ctrl+C**) to copy it.

**Plain-text view.** If the embedded browser component (Qt WebEngine) cannot start, or if you start the application with the environment variable `AICHAT_NO_WEBENGINE=1`, the panel uses a basic text view instead. It shows the conversation with Accept/Reject and tool buttons, but code blocks have no highlighting, copy buttons, or Show/Hide, and math, Mermaid diagrams, and the lightbox are not available.

**Language.** The panel's text follows your system language: English, German, French, Italian, Japanese, Spanish, or Chinese (any other language falls back to English). The AI is also asked to answer in that language ("Responses should be in ..." at the end of the system prompt). Set the environment variable `AICHAT_LANG` (for example `AICHAT_LANG=de`) to choose a language explicitly.

#### Changing Your Document

The AI can propose edits to the open document in two ways.

- **Reviewable changes.** For most edits the AI returns a unified diff. The chat shows each changed region as a preview (added lines are marked, with counts such as *Change 1 (+3/-1)*) and **Accept** and **Reject** buttons. **Accept** applies the changes to the document (*Changes accepted.*); **Reject** discards them (*Changes rejected.*). If a diff cannot be applied cleanly, you see a **Diff Error** message; ask the AI to regenerate the changes.
- **Full replacement.** When the AI answers with a complete new version of the text, it is applied to the document immediately, with no Accept/Reject step, and the chat shows the AI's explanation (or "Updated the source code."). Use **Edit > Undo** to go back.

![Proposed change with Accept and Reject - placeholder: assets/aichat_accept_reject.png](assets/aichat_accept_reject.png)

#### Improve Writing

**Edit > Improve Writing (AI)** sends a ready-made request: with text selected it asks the AI to fix grammar, spelling, clarity, and flow of the selection, and without a selection it does the same for the whole document, preserving meaning, Markdown structure, code blocks, and links. The AI returns a reviewable change. If the selected text changes before the answer arrives, the change is not applied and you see *The selected text has changed since the request, so the improved text was not applied. Select the text and run Improve Writing again.*

#### Agent Tools

When the vendor and model support tool calls (OpenAI-compatible vendors and Anthropic), the AI can use these tools. Each call appears in the chat as a card showing what was requested and the result.

| Tool | What it does | Asks first? |
|------|--------------|-------------|
| Web search | Searches the web with Brave Search or Tavily (needs a key). Returns titles, links, and snippets. | No |
| Web fetch | Downloads an `http` or `https` page and returns its text (first 30,000 characters; the download is limited to 3 MB). | No |
| List directory | Lists files and folders in the working folder (up to 500 entries). | No |
| Read file | Reads a text file in the working folder (first 60,000 characters). | No |
| Write file | Creates or overwrites a text file in the working folder. | **Yes** |
| Run command | Runs a shell command in the working folder, with a 120-second time limit. Output is cut at 20,000 characters. | **Yes** |

When approval is needed, the card offers three buttons:

- **Allow** - allow this one call.
- **Always** - allow this tool for the rest of the current session.
- **Deny** - refuse the call. The AI is told it was denied.

![Tool approval card - placeholder: assets/aichat_tool_card.png](assets/aichat_tool_card.png)

**Working folder.** File tools and commands work only inside one folder, shown in the status area as **Folder: ...**. It starts as the folder of the open document. If nothing is saved yet it shows *Folder: none (save the document or click Set Directory)*. Click **Set Directory...** to choose another folder (the chooser is titled *Choose the folder the AI may use*); that choice lasts for the session. Paths that lead outside the folder, including through `..` or symbolic links, are refused. These locations are always refused: `~/.config/glowingcat`, `~/.ssh`, `~/.aws`, `~/.gnupg`, and `~/Library/Keychains`. If no folder is available, the file tools and commands are unavailable, but web fetch still works.

A single request stops after 25 rounds of tool calls ("Stopped after 25 tool steps without a final answer."). If the model rejects tool calls, the chat shows "This model doesn't support tools, so it is answering without web search, files or commands." and later requests skip tools.

#### Document Context and the Local Index

An app can optionally give the AI a library of its own documentation. The demo app aichat-app does not supply one, so you can skip this section for it; it applies to apps that do. In such an app, the first time you send a message AIChatQt indexes that documentation (an **Indexing** window appears briefly), then sends the most relevant passages with each request.

- If the vendor offers an embedding model, the index is built with embeddings (semantic search). Default embedding models are listed per vendor (for example `text-embedding-3-small` for OpenAI-style vendors, `nomic-embed-text` on Ollama). If the server does not have the configured model, AIChatQt looks for another embedding model on the same server and uses it.
- Otherwise, or if embedding fails, it falls back to keyword (BM25) search. You then see a one-time message such as *Embedding Indexing Failed* or, for Ollama, instructions to run `ollama pull nomic-embed-text`. The AI still works; its documentation context is just less precise.
- The index is cached on your computer and rebuilt when the application is updated.

Your own document is not indexed; it is sent in full (up to the limit below) with each request.

#### Limits

- The status line shows `Document: N bytes` and `System: N bytes    RAG: N bytes`, so you can see how much is being sent. When a document is over 20,000 characters it shows `(truncated to 20,000 for LLM)`.
- In aichat-app, documents over 20,000 characters are shortened: the AI receives about 10,000 characters on each side of the cursor with a note of what was omitted, and a *Document Truncated* notice appears once. Other host apps decide for themselves whether to shorten large documents.
- The Anthropic and OpenAI-compatible clients ask for up to 128,000 output tokens.
- Tool limits are listed in the table above.
- You are responsible for any usage charges from your vendor. A long conversation is resent each turn, so costs grow as the conversation does; use **Clear** to start fresh.

#### Privacy and What Is Sent

- Your messages, the current document text, any extra context from the app, and your conversation are sent to the vendor you selected (or to your own server for Ollama and custom endpoints). Check your vendor's privacy and retention terms before sending confidential material.
- Embedding indexing sends the app's built-in documentation, never your document, to the configured endpoint and to no other server.
- The **Web fetch** tool contacts whatever site the AI asks for, and **Web search** sends the search text to Brave Search or Tavily.
- Emoji shortcodes may be shown as images that the chat page loads from public servers (Twemoji on `cdn.jsdelivr.net` and GitHub's emoji images on `github.githubassets.com`). *(Not verified in a running build: check which emoji are shown as images.)*
- API keys are stored in `~/.config/glowingcat/ai-settings.json`. The folder and the files in it are readable only by your user account (permissions 600/700 on Linux and macOS, an owner-only access list on Windows), and the AI's file tools can never read that folder. The keys are stored as plain text, so do not copy or share the file.
- For troubleshooting, the app writes the most recent system prompt, request, and response as plain-text files named `glowingcat-ai-system-prompt.md`, `glowingcat-ai-prompt.md`, and `glowingcat-ai-response.md` in `~/.config/glowingcat`. They stay on your computer, can contain your document text, and are overwritten by the next request.
- If you use a corporate or self-hosted model, the Generic vendor lets you send data only to your own server.

#### Troubleshooting AI Chat

| Symptom | What to try |
|---------|-------------|
| Model list is empty | Check the API key and, for Generic OpenAI API, the Endpoint. Check that you are online. You can type a model name by hand. |
| *Error (...)* shown in the chat | The vendor rejected the request. The message includes the error type and text, for example an invalid key, an unknown model, or an exhausted quota. |
| *Embedding Indexing Failed* | Check your API key and network. The AI continues with keyword search. |
| *Ollama Embedding Model Not Available* | Run `ollama pull nomic-embed-text`. |
| *Failed to apply diff* | Ask the AI to regenerate the change. |
| Code blocks have no colors or buttons | Qt WebEngine could not start, or `AICHAT_NO_WEBENGINE=1` is set, so the plain-text view is in use. |
| The AI cannot search the web | Choose a provider and enter its API key under **Web Search** in AI Settings. |
| The AI cannot read or write files | Save the document or click **Set Directory...** to choose a working folder, and check that the model supports tool calls. |
| TLS error with a corporate proxy | Configure a **TrustStore** in the Generic vendor YAML. A PKCS12 file with RC2 / 3DES encryption is refused; re-export it with AES. |

---

## File Locations

Settings are stored in `~/.config/glowingcat` (on Windows, `.config\glowingcat` in your user profile folder). The folder is shared with the Glowing Cat Java apps (PurplePlatypus, LayoutLynx), so the vendor, model, keys, and Generic configuration you set in one app are used by the others. You can point AIChatQt at a different home folder with the environment variable `AICHAT_HOME`. Files that older versions kept directly in your home folder are moved into this folder the first time they are needed.

| File | Location | Purpose |
|------|----------|---------|
| `ai-settings.json` | `~/.config/glowingcat` | Vendor, model, API keys, search provider, fonts, and chat colors. Owner-only. |
| `generic.yml` | `~/.config/glowingcat` | The Generic vendor YAML configuration. |
| `glowingcat-ai-system-prompt.md`, `glowingcat-ai-prompt.md`, `glowingcat-ai-response.md` | `~/.config/glowingcat` | The latest request and response, for troubleshooting. |
| `AI Config Examples` | Desktop | Example Generic configurations, copied once on first run. |
| Embedding index cache | `~/.config/glowingcat` | Cache of the documentation index for apps that supply one. *(Exact file name not verified.)* |

---

## Platform Support

| Platform | Status |
|----------|--------|
| macOS (Apple Silicon ARM64) | Full support |
| Windows x64 | Full support |
| Windows ARM64 | Runs the x64 build under Windows' x64 emulation (works, but not native) |
| Linux (x64 and ARM64) | Full support |

AIChatQt is built with C++20 and Qt 6 (Qt Widgets and Qt WebEngine). The Linux build is tested with Qt 6.4; macOS and Windows with Qt 6.8 and newer. Intel macOS is not a listed target.

### Platform-Specific Notes

**macOS:**
- The menu bar is in the system menu bar.
- **Improve Writing (AI)** uses **Option+Cmd+I**.
- The AI's file tools never read `~/Library/Keychains`.

**Windows:**
- Windows on ARM computers run the x64 build under emulation, because Qt does not provide a native ARM64 Qt WebEngine. Test results: the chat page, math, diagrams, and bridge work under emulation. The TLS back end may differ (Schannel) from other platforms.
- **Improve Writing (AI)** uses **Ctrl+Alt+I**.

**Linux:**
- Install the Qt 6 WebEngine runtime packages (for example `qt6-webengine` on Ubuntu 24.04), or the panel falls back to the plain-text view.
- In containers or CI without a Chromium sandbox, WebEngine needs `QTWEBENGINE_CHROMIUM_FLAGS=--no-sandbox`. Normal desktop use keeps the sandbox on.
- **Improve Writing (AI)** uses **Ctrl+Alt+I**.

---

## Troubleshooting

- **The chat panel is a plain-text view.** Qt WebEngine failed to start, or `AICHAT_NO_WEBENGINE=1` is set. Unset the variable, and on Linux check that the WebEngine packages are installed.
- **Settings from the Java apps do not appear.** Both read `~/.config/glowingcat`. Check that the same home folder is used (`AICHAT_HOME`).
- **A keystore is rejected.** Use JKS, JCEKS, or PKCS12 with AES encryption. Check the password.

See also [Troubleshooting AI Chat](#troubleshooting-ai-chat).

---

### Feature Requests and Bug Reporting

You may report issues and request new features using our [GitHub issue tracker](https://github.com/richlesh/AIChatQt/issues). *(Repository URL not verified.)*

---

## License

AIChatQt is © 2026 Glowing Cat Software, released under the GNU Affero General Public License v3.0 or later. Third-party components and their licenses are listed in `THIRD_PARTY_NOTICES.md`.
