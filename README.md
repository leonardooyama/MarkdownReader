# MarkdownReader

Leitor nativo de arquivos Markdown (`.md`) para Windows, escrito em **Qt / C++**.

> Status atual: **v2.0.0** — visualizador Chromium (Qt WebEngine), fórmulas LaTeX,
> busca, exportação para PDF e instalador em português.

---

## Visão geral

O programa abre um arquivo `.md`, converte o Markdown para HTML com a biblioteca
[**md4c**](https://github.com/mity/md4c) (em memória) e exibe o resultado em um
`QWebEngineView` (motor Chromium). Fórmulas LaTeX são desenhadas pelo
[**KaTeX**](https://katex.org), embutido no executável (funciona offline).

```
arquivo.md ──► md4c (md_html) ──► HTML + CSS do tema ──► mdreader://local/… ──► QWebEngineView
                                                                │
                              KaTeX (qrc) ◄── mdreader://app/… ─┘
```

O documento é servido por um esquema de URL próprio (`mdreader://`, em
`MarkdownWeb.h/.cpp`) em vez de `setHtml()`: sem o limite de 2 MB, com imagens e
links relativos resolvidos a partir da pasta do `.md`, e com os recursos internos
(KaTeX) vindos do qrc.

### Recursos

- Abrir (Ctrl+O), recarregar (F5), arquivos recentes; abre o arquivo passado por linha
  de comando (`MarkdownReader.exe "arquivo.md"`).
- Temas **Claro / Escuro / Envelhecido** (Exibir → Tema).
- **Zoom** (Ctrl+ / Ctrl- / Ctrl+0 e Ctrl+roda) que escala texto, imagens e fórmulas.
- **Fórmulas LaTeX**: `$...$` (no texto) e `$$...$$` (em bloco).
- **Localizar** (Ctrl+F, F3, Shift+F3): realce, contador "N de M", diferenciar maiúsculas.
- **Exportar para PDF** (Ctrl+Shift+E): A4, sempre no tema claro.
- Links: `#âncoras` internas, outro `.md` abre no próprio app, http/https/mailto no
  navegador do sistema; outros arquivos locais pedem confirmação.
- Segurança: perfil off-the-record (nada gravado em disco); a CSP só permite os
  scripts do próprio app — `<script>` escrito dentro do Markdown não executa.

---

## Stack técnica

| Item             | Detalhe                                                          |
| ---------------- | ---------------------------------------------------------------- |
| Linguagem        | C++17                                                            |
| Framework GUI    | Qt 6.11.2 (`core`, `gui`, `widgets`, `webenginewidgets`)         |
| Toolchain        | MSVC 2022 (Visual Studio 2022 Community), 64-bit                 |
| Sistema de build | qmake (`.pro`) + jom                                             |
| Parser Markdown  | md4c 0.5.3 + md4c-html (compilada via vcpkg, vendorizada)        |
| Fórmulas         | KaTeX 0.19.1 (vendorizado, embutido via qrc)                     |
| Instalador       | Qt Installer Framework 4.7, em português                         |
| Plataforma alvo  | Windows 10/11 x64                                                |

### Caminhos do ambiente de desenvolvimento

- **Qt:** (com o módulo Qt WebEngine)
- **vcvars64**
- **md4c (vendorizada):** `third_party/md4c/` (headers em `include/`, libs em `lib/` e `debug/lib/`, DLLs em `bin/` e `debug/bin/`)
- **KaTeX (vendorizado):** `third_party/katex/` (`katex.min.js/.css` + fontes `.woff2`)

---

## Estrutura do repositório

```
MarkdownReader/
├── MarkdownRoot.pro              # Projeto raiz (TEMPLATE = subdirs)
├── MarkdownReader/               # Aplicativo principal
│   ├── MarkdownReader.pro        # .pro do app: md4c, RC_ICONS, deploy (post-link)
│   ├── main.cpp                  # Registra o esquema mdreader:// e abre a janela
│   ├── MainWindowMarkdownReader.h/.cpp/.ui  # Janela, menus, temas, zoom, PDF
│   ├── MarkdownWeb.h/.cpp        # Esquema mdreader:// + página que filtra navegação
│   ├── FindBar.h/.cpp            # Barra de busca (Ctrl+F)
│   ├── web/render-math.js        # Troca <x-equation> da md4c por fórmulas KaTeX
│   ├── web.qrc                   # KaTeX + render-math.js (servidos em mdreader://app/)
│   ├── resources.qrc             # appicon.png
│   └── appicon.ico / appicon.png # Ícones do app (logo Golden Adamantium)
├── third_party/
│   ├── md4c/                     # md4c vendorizada (via vcpkg)
│   └── katex/                    # KaTeX vendorizado (MIT)
├── build/                        # Saída de build (gerada)
├── produto_final_dbg/            # Deploy Debug (gerada)
└── produto_final/                # Deploy Release (gerada) — origem do instalador
```

---

## Compilação e deploy (qmake)

O `MarkdownReader.pro`:
- linka `md4c` + `md4c-html` (`debug/lib` ou `lib` conforme a configuração);
- no `QMAKE_POST_LINK`, monta a pasta final `produto_final[_dbg]\MarkdownReader`:
  apaga os arquivos antigos, copia o `.exe`, roda o **`windeployqt` enxuto** (sem
  OpenGL por software, sem DXC/D3D12, sem plugins inúteis, sem traduções) direto
  nela, copia as DLLs da md4c e remove o `.pak` do DevTools do Chromium;
- **runtime do Visual C++ app-local (Release):** `--no-compiler-runtime` evita o
  `vc_redist.x64.exe`; em vez dele, as DLLs de
  `VC\Redist\MSVC\<versão>\x64\Microsoft.VC143.CRT` (`msvcp140*.dll`,
  `vcruntime140*.dll`…) são copiadas para junto do executável — o usuário final
  não precisa instalar nada. A pasta é achada via `VCToolsRedistDir` (definida pelo
  `vcvars64.bat` e pelo kit MSVC do Qt Creator).

Deploy Release: ~260 MB (o `Qt6WebEngineCore.dll` sozinho tem 194 MB).

---

## Instalador

Estrutura em [`installer/`](installer/):
- `config/config.xml` — nome, versão, editor, diretório de destino, executar ao final.
- `packages/com.leonardooyama.markdownreader/meta/` — `package.xml`, `license.txt`
  e `installscript.qs` (apenas cria atalhos no Menu Iniciar e na Área de Trabalho).
- `data/` — cópia do app implantado (gerada pelo script, não versionar).
- `build_installer.ps1` — copia `produto_final\MarkdownReader` para `data\` e roda
  o `binarycreator` (QtIFW 4.7) com a tradução pt-BR.
- `translations/` — tradução pt-BR do assistente (ver
  [`Instalador_Pt_Br_passo_a_passo.md`](Instalador_Pt_Br_passo_a_passo.md)).

**Regerar o instalador:** compile em **Release**, depois execute
`powershell -ExecutionPolicy Bypass -File installer\build_installer.ps1`.
Saída: `installer\MarkdownReaderInstaller.exe` (~110 MB).

**O instalador não mexe no registro do Windows** (desde a v2): não associa o tipo
`.md` nem registra o app em "Aplicativos Padrão", e não instala o `vc_redist`.
Para usar o Markdown Reader como leitor padrão, associe manualmente:
*clique direito em um `.md` → Abrir com → Escolher outro aplicativo → Markdown
Reader (Procurar em `C:\Program Files\Markdown Reader\MarkdownReader.exe`) →
Sempre*. Para testes de desenvolvimento sem instalar, há o
[`dev_register_filetype.bat`](installer/dev_register_filetype.bat) (registro por
usuário, reversível: `register` / `unregister`).

---

## Histórico

### Fase 1 — Núcleo (código) ✅ (2026-07)
- Conversão em memória, abertura por `argv`, `QMessageBox` em erros, CSS de leitura,
  recarregar, recentes, zoom, temas.

### Fase 2 — Instalador ✅ (2026-07)
- Qt Installer Framework em português, metadados, ícone próprio (logo "Golden Adamantium").

### Fase 3 — Integração com o Windows (2026-07) — **removida na v2**
- A v1 registrava a associação `.md` (ProgID, Capabilities, RegisteredApplications)
  pelo instalador. Na v2 isso saiu: a associação fica a cargo do usuário.

### Fase 4 — v2 ✅ (2026-11)
- Qt 6.8.3 → 6.11.2; visualizador `QTextBrowser` → `QWebEngineView`.
- Zoom do texto todo, blocos de código contínuos, fórmulas LaTeX (KaTeX), busca
  (Ctrl+F), exportar para PDF, deploy enxuto e runtime do VC++ app-local.

---

## Build local (referência rápida)

```bat
:: 1. Ambiente MSVC (define também VCToolsRedistDir, usado no deploy)
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"

:: 2. Qt e jom no PATH
set PATH=D:\Qt\6.11.2\msvc2022_64\bin;D:\Qt\Tools\QtCreator\bin\jom;%PATH%

:: 3. Gerar Makefiles e compilar (em uma pasta de build separada)
mkdir build\Desktop_Qt_6_11_2_MSVC2022_64bit-Release
cd build\Desktop_Qt_6_11_2_MSVC2022_64bit-Release
qmake ..\..\MarkdownRoot.pro -spec win32-msvc "CONFIG+=release"
jom
```

> Pelo **Qt Creator**, use o kit *Desktop Qt 6.11.2 MSVC2022 64bit*.

---

## Licença

MIT. Componentes de terceiros: md4c (MIT, ver `third_party/md4c/share/md4c/copyright`),
KaTeX (MIT, ver `third_party/katex/LICENSE`), Qt 6 / Qt WebEngine (LGPLv3) e Chromium
(BSD e licenças de terceiros).
