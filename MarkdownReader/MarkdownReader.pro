QT       += core gui

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

# Visualizador baseado em Chromium (Qt WebEngine) — v2.
QT += webenginewidgets

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

# Ícone embutido no executável (Windows): usado no Explorer e na barra de tarefas.
win32:RC_ICONS = appicon.ico

SOURCES += \
    main.cpp \
    MainWindowMarkdownReader.cpp \
    MarkdownWeb.cpp \
    FindBar.cpp

HEADERS += \
    MainWindowMarkdownReader.h \
    MarkdownWeb.h \
    FindBar.h

FORMS += \
    MainWindowMarkdownReader.ui

RESOURCES += \
    resources.qrc \
    web.qrc

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

CONFIG( debug, debug|release ) {
    # debug
    APPS_COMMON_DIR = $$shell_quote($$shell_path("../../../produto_final_dbg"))
}
CONFIG( release, debug|release ) {
    # release
    APPS_COMMON_DIR = $$shell_quote($$shell_path("../../../produto_final"))
}

APP_FINAL_DIR = $$shell_quote($$shell_path($${APPS_COMMON_DIR}/MarkdownReader))

isEmpty(TARGET_EXT) {
    TARGET_CUSTOM_EXT = .exe
} else {
    TARGET_CUSTOM_EXT = $${TARGET_EXT}
}

DEPLOY_COMMAND = $$[QT_INSTALL_BINS]/windeployqt

INCLUDEPATH += 	../third_party/md4c/include \

CONFIG( debug, debug|release ) {
    # debug
    LIBS += -L$$PWD/../third_party/md4c/debug/lib/ -lmd4c
    LIBS += -L$$PWD/../third_party/md4c/debug/lib/ -lmd4c-html
    MD4C_BIN = $$shell_path("../../../third_party/md4c/debug/bin")
    DEPLOY_FOLDER = $$shell_quote($$shell_path($${OUT_PWD}/debug))
    DEPLOY_TARGET = $$shell_quote($$shell_path($${OUT_PWD}/debug/$${TARGET}$${TARGET_CUSTOM_EXT}))
}
CONFIG( release, debug|release ) {
    # release
    LIBS += -L$$PWD/../third_party/md4c/lib/ -lmd4c
    LIBS += -L$$PWD/../third_party/md4c/lib/ -lmd4c-html
    MD4C_BIN = $$shell_path("../../../third_party/md4c/bin")
    DEPLOY_FOLDER = $$shell_quote($$shell_path($${OUT_PWD}/release))
    DEPLOY_TARGET = $$shell_quote($$shell_path($${OUT_PWD}/release/$${TARGET}$${TARGET_CUSTOM_EXT}))
}

# ---------------------------------------------------------------------------
# Implantação (post-link): monta a pasta final em produto_final[_dbg]\MarkdownReader
# — é dela que o instalador é gerado.
#
# Os arquivos antigos da pasta final são apagados, o executável é copiado para
# lá e o windeployqt roda direto nela: não sobram arquivos de implantações
# anteriores nem lixo do build (.obj, moc...).
# ---------------------------------------------------------------------------

# Opções do windeployqt:
#  --no-compiler-runtime : NÃO copia o vc_redist.x64.exe (ver runtime abaixo).
#  --no-translations     : o app não usa traduções do Qt.
#  --no-opengl-sw        : sem opengl32sw.dll (~20 MB, OpenGL por software); o
#                          Qt Quick/WebEngine usa Direct3D 11 (com WARP, o
#                          rasterizador por software do próprio Windows).
#  --no-system-dxc-compiler : sem dxcompiler/dxil (~13 MB), só usados pelo
#                          backend Direct3D 12. O d3dcompiler_47.dll (D3D11) fica.
#  --no-quick-import     : o app não tem QML próprio.
#  --skip-plugin-types / --exclude-plugins : plugins que nada usa (depuração QML,
#                          teclado virtual, GPS, TLS do Qt — o Chromium tem o
#                          seu —, Lottie, PDF/TIFF/WebP como imagem do Qt...).
#                          Levavam junto Qt6Pdf, Qt6VirtualKeyboard, Qt6Lottie,
#                          Qt6Quick3DUtils, Qt6SerialPort etc.
WINDEPLOYQT_FLAGS = --no-compiler-runtime --no-translations --no-opengl-sw \
    --no-system-dxc-compiler --no-quick-import \
    --skip-plugin-types qmltooling,generic,platforminputcontexts,position,networkinformation,tls,vectorimageformats \
    --exclude-plugins qpdf,qicns,qtga,qtiff,qwbmp,qwebp

APP_FINAL_EXE = $$shell_quote($$shell_path($${APPS_COMMON_DIR}/MarkdownReader/$${TARGET}$${TARGET_CUSTOM_EXT}))

QMAKE_POST_LINK  = if exist $${APP_FINAL_DIR} del /S/Q $${APP_FINAL_DIR}\* $$escape_expand(\n\t)
QMAKE_POST_LINK += if not exist $${APP_FINAL_DIR} mkdir $${APP_FINAL_DIR} $$escape_expand(\n\t)
QMAKE_POST_LINK += copy /Y $${DEPLOY_TARGET} $${APP_FINAL_DIR} $$escape_expand(\n\t)
QMAKE_POST_LINK += $${DEPLOY_COMMAND} $${WINDEPLOYQT_FLAGS} $${APP_FINAL_EXE} $$escape_expand(\n\t)
QMAKE_POST_LINK += copy /Y $${MD4C_BIN}\*.dll $${APP_FINAL_DIR} $$escape_expand(\n\t)
# Recursos do DevTools (inspetor do Chromium, ~11 MB): o app não o oferece.
QMAKE_POST_LINK += if exist $${APP_FINAL_DIR}\resources\qtwebengine_devtools_resources.pak del /Q $${APP_FINAL_DIR}\resources\qtwebengine_devtools_resources.pak $$escape_expand(\n\t)

# Runtime do Visual C++ "app-local" (só Release): copia as DLLs de
# VC\Redist\MSVC\<versão>\x64\Microsoft.VC143.CRT (msvcp140*.dll,
# vcruntime140*.dll, concrt140.dll...) para junto do executável — forma de
# distribuição prevista pela Microsoft — e o usuário final não precisa
# instalar o vc_redist. O CRT universal (ucrtbase.dll) já faz parte do
# Windows 10/11. VCToolsRedistDir é definido pelo vcvars64.bat e pelo
# ambiente do kit MSVC do Qt Creator. No Debug não se copia nada: o CRT de
# depuração não é redistribuível e já existe na máquina de desenvolvimento.
CONFIG( release, debug|release ) {
    VC_REDIST_DIR = $$getenv(VCToolsRedistDir)
    isEmpty(VC_REDIST_DIR): error("VCToolsRedistDir não definido: rode o qmake no ambiente do MSVC (vcvars64.bat ou kit MSVC do Qt Creator).")
    VC_CRT_DIR = $$files($$clean_path($${VC_REDIST_DIR}/x64)/Microsoft.VC*.CRT)
    isEmpty(VC_CRT_DIR): error("Pasta Microsoft.VC*.CRT não encontrada em $${VC_REDIST_DIR}x64")
    QMAKE_POST_LINK += copy /Y $$shell_quote($$shell_path($$first(VC_CRT_DIR)/*.dll)) $${APP_FINAL_DIR} $$escape_expand(\n\t)
}
