cmake_minimum_required(VERSION 3.16)

project(pytorch-studio VERSION 0.2 LANGUAGES CXX)

# Включаем автоматическую генерацию мета-объектов Qt (MOC, UIC, RCC)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Поиск необходимых модулей Qt6
find_package(Qt6 REQUIRED COMPONENTS
    Core Gui Widgets DBus Charts Network WebEngineWidgets
    Concurrent WebChannel WebSockets UiTools SerialPort Test PrintSupport
)
find_package(Qt6 REQUIRED COMPONENTS Sql)

# Поиск компонентов KDE (KF6)
find_package(KF6Parts REQUIRED)

# НАЙТИ LIBUSB (Обязательно для Linux)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBUSB REQUIRED libusb-1.0)

# Единый список ВСЕХ исходных файлов (.cpp, .h, .ui, .qrc)
set(PROJECT_SOURCES
    # Главные файлы и базовые компоненты
    src/main.cpp
    src/codeeditor.cpp
    src/codeeditor.h
    src/notebookdocument.cpp
    src/notebookdocument.h
    src/indentationguard.cpp
    src/indentationguard.h
    src/syntaxcheck.cpp
    src/syntaxcheck.h
    src/astcheck.cpp
    src/astcheck.h
    src/runcopy.cpp
    src/runcopy.h
    src/nbformatcheck.cpp
    src/nbformatcheck.h
    src/virtualdocumentmanager.cpp
    src/virtualdocumentmanager.h
    src/outputwidget.cpp
    src/outputwidget.h
    src/cellwidget.cpp
    src/cellwidget.h
    src/celljsonview.cpp
    src/celljsonview.h
    src/notebooklspbridge.cpp
    src/notebooklspbridge.h
    src/notebookwidget.cpp
    src/notebookwidget.h
    src/notebookheaderbar.cpp
    src/notebookstatusbar.cpp
    src/notebookstatusbar.h
    src/pyflakescodes.cpp
    src/pyflakescodes.h
    src/problemlines.cpp
    src/problemlines.h
    src/notebookheaderbar.h
    src/notebookexecutor.cpp
    src/notebookexecutor.h
    src/notebooknotifier.cpp
    src/notebooknotifier.h
    src/notebooktoolbar.cpp
    src/notebooktoolbar.h
    src/notebookrunrouter.cpp
    src/notebookrunrouter.h
    src/baselinechecklist.cpp
    src/baselinechecklist.h
    src/textdiff.cpp
    src/textdiff.h
    src/neuro_programm.cpp
    src/neuro_programm.h
    src/about_program.cpp
    src/about_program.h
    src/help_window.cpp
    src/help_window.h
    src/settings.cpp
    src/settings.h
    src/search.cpp
    src/search.h
    src/projectsearch.cpp
    src/projectsearch.h
    src/projectsearchworker.cpp
    src/projectsearchworker.h
    src/searchresultmodel.cpp
    src/searchresultmodel.h
    src/searchresultdelegate.cpp
    src/searchresultdelegate.h
    src/projectsearchpanel.cpp
    src/projectsearchpanel.h
    src/projectsearchdock.cpp
    src/projectsearchdock.h
    src/tabsearchfield.cpp
    src/tabsearchfield.h
    src/docsdock.cpp
    src/docsdock.h
    src/docslookup.cpp
    src/docslookup.h
    # Общая ширина правых панелей (чат / поиск / документация) — только заголовок.
    src/idepanewidth.h
    src/start_progect.cpp
    src/start_progect.h
    src/documentmanager.cpp
    src/documentmanager.h

    # Стили и вспомогательные виджеты
    src/breezeflatstyle.cpp
    src/breezeflatstyle.h
    src/statusbuttonstyle.cpp
    src/statusbuttonstyle.h
    src/minimaparea.cpp
    src/minimaparea.h
    src/editorplaceholder.cpp
    src/editorplaceholder.h
    src/stickyscrollarea.cpp
    src/stickyscrollarea.h
    src/qhtmldelegate.cpp
    src/qhtmldelegate.h
    src/elidedlabel.cpp
    src/elidedlabel.h
    src/replwidget.cpp
    src/replwidget.h
    src/terminalwidget.cpp
    src/terminalwidget.h
    src/advancedclosedialog.cpp
    src/advancedclosedialog.h
    src/qcustomplot.cpp
    src/qcustomplot.h
    src/mlopsartifactloader.cpp
    src/mlopsartifactloader.h
    src/statuscomboboxdelegate.cpp
    src/statuscomboboxdelegate.h
    src/gitlogdelegate.cpp
    src/gitlogdelegate.h
    src/gitbranchdelegate.cpp
    src/gitbranchdelegate.h

    # Менеджеры данных, процессов и ИИ
    src/projectmanager.cpp
    src/projectmanager.h
    src/gitmanager.cpp
    src/gitmanager.h
    src/sidebarnavigator.cpp
    src/sidebarnavigator.h
    src/configmanager.cpp
    src/configmanager.h
    src/preferencesdialog.cpp
    src/preferencesdialog.h
    src/localaimanager.cpp
    src/localaimanager.h
    src/aiprojectmodel.cpp
    src/aiprojectmodel.h
    src/projectrootproxymodel.cpp
    src/projectrootproxymodel.h
    src/panel_other.cpp
    src/panel_other.h
    src/ai_panel.cpp
    src/ai_panel.h
    src/pythonenvmanager.cpp
    src/pythonenvmanager.h
    src/projectbuilderworker.cpp
    src/projectbuilderworker.h
    src/pipmanagerpage.cpp
    src/pipmanagerpage.h
    src/jupytermanager.cpp
    src/jupytermanager.h
    src/jupyterclient.cpp
    src/jupyterclient.h
    src/tensorboardmanager.cpp
    src/tensorboardmanager.h
    src/huggingfacemanager.cpp
    src/huggingfacemanager.h

    # Отладчик и прошивка (USB / STM)
    src/debugmanager.cpp
    src/debugmanager.h
    src/debug_panel.cpp
    src/debug_panel.h
    src/prog_stm.cpp
    src/prog_stm.h
    src/stacktablehandler.cpp
    src/stacktablehandler.h
    src/variablestablehandler.cpp
    src/variablestablehandler.h
    src/savedata.cpp
    src/savedata.h
    src/usbreceiver.cpp
    src/usbreceiver.h
    src/prog_stm_work.cpp
    src/prog_stm_work.h
    src/aipromptwidget.cpp
    src/aipromptwidget.h

    # Чистые заголовочные файлы структур данных
    src/FolderBlockData.h

    # Файлы интерфейсов (.ui)
    src/about_program.ui
    src/help_window.ui
    src/neuro_programm.ui
    src/panel_other.ui
    src/search.ui
    src/settings.ui
    src/start_progect.ui
    src/ai_panel.ui
    src/debug_panel.ui
    src/prog_stm.ui
    src/savedata.ui
    src/prog_stm_work.ui

    # Файлы ресурсов (.qrc)
    src/resources.qrc
    src/overviewscrollbar.h src/overviewscrollbar.cpp
)

# Передаем абсолютный путь к исходникам текущего компьютера в компилятор C++
add_compile_definitions(PROJECT_SRC_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# Создаем исполняемый файл проекта
add_executable(pytorch-studio ${PROJECT_SOURCES}
    src/dynamicformbuilder.h src/dynamicformbuilder.cpp
    src/sessiontablewidget.h src/sessiontablewidget.cpp
    src/sessiondetailswidget.h src/sessiondetailswidget.cpp src/sessiondetailswidget.ui
    src/trainconfigwizard.h src/trainconfigwizard.cpp
    src/qcustomplot.cpp src/qcustomplot.h
    src/mlopsartifactloader.h src/mlopsartifactloader.cpp
    src/rtspvideoinferenceworker.h src/rtspvideoinferenceworker.cpp
    src/thermalmonitorbuilder.h src/thermalmonitorbuilder.cpp
    src/speedpanel.h src/speedpanel.cpp
    src/aichatsplitpanel.h src/aichatsplitpanel.cpp
    src/aichatwidget.h src/aichatwidget.cpp
    src/aisettings.h src/aisettings.cpp
    src/aisettingsdialog.h src/aisettingsdialog.cpp
    src/acptransport.h src/acptransport.cpp
    src/ollamatransport.h src/ollamatransport.cpp
    src/openaitransport.h src/openaitransport.cpp
    src/aiconnectingpage.h src/aiconnectingpage.cpp
    src/aisessionspage.h src/aisessionspage.cpp
    src/aipermissiondialog.h src/aipermissiondialog.cpp
    src/aichatcontroller.h src/aichatcontroller.cpp
    src/all_spisok_progects_panel.h src/all_spisok_progects_panel.cpp
    src/statuscomboboxdelegate.h src/statuscomboboxdelegate.cpp
    src/projectindicatorsproxymodel.h src/projectindicatorsproxymodel.cpp
    src/erroroverlaywidget.h src/erroroverlaywidget.cpp
    src/diagnosticcardwidget.h src/diagnosticcardwidget.cpp
    src/types.h
    src/run_modes.h
    src/mysplashscreen.h src/mysplashscreen.cpp
)

# Указываем пути поиска заголовочных файлов
target_include_directories(pytorch-studio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LIBUSB_INCLUDE_DIRS}
)

# Линковка статической библиотеки проекта, libusb и KF6
target_link_libraries(pytorch-studio PRIVATE
    ${LIBUSB_LIBRARIES}
    KF6::Parts
)

# Линковка модулей Qt6
target_link_libraries(pytorch-studio PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    Qt6::Charts
    Qt6::Network
    Qt6::WebEngineWidgets
    Qt6::Concurrent
    Qt6::WebChannel
    Qt6::WebSockets
    Qt6::UiTools
    Qt6::SerialPort
    Qt6::Test
    Qt6::PrintSupport
    ${TORCH_LIBRARIES}
)

# Настройки свойств исполняемого файла
set_target_properties(pytorch-studio PROPERTIES
    OUTPUT_NAME "pytorch-studio"
)

# Автоматически генерируем номер сборки по текущей дате (ГГММДД)
string(TIMESTAMP CURRENT_DATE "%y%m%d")
set(DYNAMIC_BUILD_NUMBER "1.0.${CURRENT_DATE}")

# Передаем сгенерированное значение в компилятор C++
target_compile_definitions(pytorch-studio PRIVATE
    APP_BUILD_NUMBER="${DYNAMIC_BUILD_NUMBER}"
    APP_VERSION_MAJOR=1
    APP_VERSION_MINOR=0
    APP_VERSION_PATCH=0
    # Каталог со вспомогательными python-скриптами (fetch_docs.py и др.).
    PROJECT_SCRIPTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
)

# =========================================================================
# ЖЕСТКИЙ ХАРДКОД ПУТЕЙ К TORCH (ДЛЯ VENV PYTHON)
# =========================================================================

# 1. Явно указываем CMake, где искать файл TorchConfig.cmake
# Внимание: проверьте точную версию папки python (3.11, 3.12 или 3.13) в вашем venv!
set(Torch_DIR "/home/elf/venv/lib/python3.14/site-packages/torch/share/cmake/Torch")

# Подключаем сам пакет
find_package(Torch REQUIRED)

# 2. Жестко прописываем путь к заголовочным файлам (где лежит torch/script.h)
set(HARDCODED_TORCH_INCLUDES "/home/elf/venv/lib/python3.11/site-packages/torch/include")

# 3. Передаем эти пути компилятору (добавьте к вашему существующему target_include_directories)
target_include_directories(pytorch-studio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LIBUSB_INCLUDE_DIRS}
    ${HARDCODED_TORCH_INCLUDES}
    ${HARDCODED_TORCH_INCLUDES}/torch/csrc/api/include
)

# 4. Флаг совместимости ABI (критически важен для Arch Linux, чтобы не было ошибок линковки)
target_compile_definitions(pytorch-studio PRIVATE _GLIBCXX_USE_CXX11_ABI=1)

# 5. Принудительно связываем бинарные библиотеки
target_link_libraries(pytorch-studio PRIVATE
    ${LIBUSB_LIBRARIES}
    Qt6::Widgets
    ${TORCH_LIBRARIES}
)

# =========================================================================
# ЖЕСТКИЙ ХАРДКОД ПУТЕЙ К TORCH (ДЛЯ VENV PYTHON)
# =========================================================================
set(Torch_DIR "/home/elf/venv/lib/python3.14/site-packages/torch/share/cmake/Torch")
find_package(Torch REQUIRED)
set(HARDCODED_TORCH_INCLUDES "/home/elf/venv/lib/python3.11/site-packages/torch/include")

# =========================================================================
# ЖЕСТКИЙ ХАРДКОД ПУТЕЙ К TORCH (ДЛЯ VENV PYTHON)
# =========================================================================
# 1. Явно указываем CMake, где искать файл TorchConfig.cmake
set(Torch_DIR "/home/elf/venv/lib/python3.14/site-packages/torch/share/cmake/Torch")
# Подключаем сам пакет
find_package(Torch REQUIRED)
# 2. Жестко прописываем путь к заголовочным файлам (где лежит torch/script.h)
set(HARDCODED_TORCH_INCLUDES "/home/elf/venv/lib/python3.11/site-packages/torch/include")

# =========================================================================
# ЖЕСТКИЙ ХАРДКОД ПУТЕЙ К OPENCV (АНАЛОГИЧНО TORCH)
# =========================================================================
# 1. Явно указываем CMake, где искать файл OpenCVConfig.cmake для Arch Linux
set(OpenCV_DIR "/usr/lib/cmake/opencv4")
# Подключаем пакет OpenCV
find_package(OpenCV REQUIRED)
# 2. Жестко прописываем путь к системным заголовочным файлам (где лежит opencv2/opencv.hpp)
set(HARDCODED_OPENCV_INCLUDES "/usr/include/opencv4")

# =========================================================================
# СЛИЯНИЕ ДИРЕКТОРИЙ И СБОРКА ТАРГЕТА
# =========================================================================
# 3. Передаем эти пути компилятору
target_include_directories(pytorch-studio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LIBUSB_INCLUDE_DIRS}
    ${HARDCODED_TORCH_INCLUDES}
    ${HARDCODED_TORCH_INCLUDES}/torch/csrc/api/include

    # ПРИВЯЗКА ЗАГОЛОВКОВ OPENCV:
    ${HARDCODED_OPENCV_INCLUDES}
)

# 4. Флаг совместимости ABI (критически важен для Arch Linux, чтобы не было ошибок линковки)
target_compile_definitions(pytorch-studio PRIVATE _GLIBCXX_USE_CXX11_ABI=1)

# 5. Принудительно связываем бинарные библиотеки
target_link_libraries(pytorch-studio PRIVATE
    ${LIBUSB_LIBRARIES}
    Qt6::Widgets
    ${TORCH_LIBRARIES}

    # ПРИВЯЗКА БИНАРНЫХ БИБЛИОТЕК OPENCV:
    ${OpenCV_LIBS}
)
target_link_libraries(pytorch-studio PRIVATE Qt6::Sql)

# =========================================================================
# Автотесты редактора блокнотов (отдельная цель, не входит в приложение)
# =========================================================================
add_executable(notebook-tests
    tests/notebookdocument_test.cpp
    src/notebookdocument.cpp src/notebookdocument.h
    src/virtualdocumentmanager.cpp src/virtualdocumentmanager.h
)
target_include_directories(notebook-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebook-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Замок карточки и режим просмотра проверяются живым прогоном на настоящем
# окне (tools/celllock_check.py): CellWidget не линкуется без neuro_programm
# (CodeEditor тянет весь стек KDE/MCP), а подменять редактор в тесте — значит
# проверять не то, что работает у пользователя.

# Режим просмотра «Json» в карточке: чистые функции рендера/разбора.
add_executable(celljsonview-tests
    tests/celljsonview_test.cpp
    src/celljsonview.cpp src/celljsonview.h
    src/notebookdocument.cpp src/notebookdocument.h
)
target_include_directories(celljsonview-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(celljsonview-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Test)

# Загрузка блокнота «точь-в-точь как в файле»: дословные срезы ячеек для
# вида «Json» (порядок ключей, пробелы, кавычки — как в .ipynb).
add_executable(notebookrawslice-tests
    tests/notebookrawslice_test.cpp
    src/notebookdocument.cpp src/notebookdocument.h
)
target_include_directories(notebookrawslice-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebookrawslice-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Test)

# Сохранение блокнота: «открыл -> сохранил» не меняет файл ни на байт.
add_executable(notebooksave-tests
    tests/notebooksave_test.cpp
    src/notebookdocument.cpp src/notebookdocument.h
)
target_include_directories(notebooksave-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebooksave-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Test)

# Проверка Python-кода ячейки перед сохранением: чистые функции.
add_executable(syntaxcheck-tests
    tests/syntaxcheck_test.cpp
    src/syntaxcheck.cpp src/syntaxcheck.h
)
target_include_directories(syntaxcheck-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(syntaxcheck-tests PRIVATE
    Qt6::Core Qt6::Test)

# Копия блокнота в <папка>/out/<имя>.ipynb.back перед запуском.
add_executable(runcopy-tests
    tests/runcopy_test.cpp
    src/runcopy.cpp src/runcopy.h
)
target_include_directories(runcopy-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(runcopy-tests PRIVATE
    Qt6::Core Qt6::Test)

# Точная проверка через ast.parse — только перед запуском.
add_executable(astcheck-tests
    tests/astcheck_test.cpp
    src/astcheck.cpp src/astcheck.h
)
target_include_directories(astcheck-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(astcheck-tests PRIVATE
    Qt6::Core Qt6::Test)

# Код диагностики pylsp/pyflakes по тексту сообщения.
add_executable(pyflakescodes-tests
    tests/pyflakescodes_test.cpp
    src/pyflakescodes.cpp src/pyflakescodes.h
)
target_include_directories(pyflakescodes-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pyflakescodes-tests PRIVATE Qt6::Core Qt6::Test)

# Слияние проблем ячейки: синтаксис (ast) + логика (LSP).
add_executable(problemlines-tests
    tests/problemlines_test.cpp
    src/problemlines.cpp src/problemlines.h
)
target_include_directories(problemlines-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(problemlines-tests PRIVATE Qt6::Core Qt6::Test)

# Третья строка заголовка: версия Python и CPU/GPU.
add_executable(notebookstatusbar-tests
    tests/notebookstatusbar_test.cpp
    src/notebookstatusbar.cpp src/notebookstatusbar.h
)
target_include_directories(notebookstatusbar-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebookstatusbar-tests PRIVATE
    Qt6::Widgets Qt6::Test)

# Проверка блокнота по схеме Jupyter (nbformat.validate). Отдельная цель:
# модуль не зависит от виджетов, а проверки требуют настоящего python.
add_executable(nbformatcheck-tests
    tests/nbformatcheck_test.cpp
    src/nbformatcheck.cpp src/nbformatcheck.h
)
target_include_directories(nbformatcheck-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(nbformatcheck-tests PRIVATE
    Qt6::Core Qt6::Test)

# Страж отступов: сохранение не должно записывать python-код без отступов.
# Чистые функции без виджетов — поэтому отдельная лёгкая цель.
add_executable(indentationguard-tests
    tests/indentationguard_test.cpp
    src/indentationguard.cpp src/indentationguard.h
)
target_include_directories(indentationguard-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(indentationguard-tests PRIVATE
    Qt6::Core Qt6::Test)

# Вторая строка общего заголовка окна: пилюли проблем, «Диагностика (N)»
# как фильтр, «Все (N)» в конце ряда. Без NotebookWidget (циклическая
# зависимость от neuro_programm.h).
add_executable(notebookheaderbar-tests
    tests/notebookheaderbar_test.cpp
    src/notebookheaderbar.cpp src/notebookheaderbar.h
    src/notebookheaderdatasource.h
)
target_include_directories(notebookheaderbar-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebookheaderbar-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Тесты OutputWidget: отдельная цель, т.к. свой QTEST_MAIN.
add_executable(outputwidget-tests
    tests/outputwidget_test.cpp
    src/outputwidget.cpp src/outputwidget.h
)
target_include_directories(outputwidget-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(outputwidget-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Тесты LSP-моста (обратный маппинг диагностик) — только чистая логика,
# без Neuro_programm (friend-доступ у класса есть, но статические функции
# изолированы).
add_executable(notebooklsp-tests
    tests/notebooklspbridge_test.cpp
    src/notebookdocument.cpp src/notebookdocument.h
    src/virtualdocumentmanager.cpp src/virtualdocumentmanager.h
)
target_include_directories(notebooklsp-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebooklsp-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Тесты структурных undo-команд блокнота (фейковый target, без GUI).
add_executable(notebookcommands-tests
    tests/notebookcommands_test.cpp
    src/notebookdocument.cpp src/notebookdocument.h
)
target_include_directories(notebookcommands-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebookcommands-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Тесты закреплённой панели блокнота (только виджеты, без Neuro_programm).
add_executable(notebooktoolbar-tests
    tests/notebooktoolbar_test.cpp
    src/notebooktoolbar.cpp src/notebooktoolbar.h
)
target_include_directories(notebooktoolbar-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebooktoolbar-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Логика значков тестов в гуттере (чистый header, без GUI).
add_executable(testguttermarks-tests
    tests/testguttermarkstest.cpp
    src/testguttermarks.h
)
target_include_directories(testguttermarks-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(testguttermarks-tests PRIVATE
    Qt6::Core Qt6::Test)

# Окно ручной приёмки .py-режима (20 пунктов) — независимо от Neuro_programm.
add_executable(baselinechecklist-tests
    tests/baselinechecklist_test.cpp
    src/baselinechecklist.cpp src/baselinechecklist.h
)
target_include_directories(baselinechecklist-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(baselinechecklist-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Диагностический снимок тулбара (не тест): печатает подписи кнопок и
# сохраняет PNG. Нужен, чтобы сверять вёрстку с макетом без живого экрана.
add_executable(toolbar-snapshot EXCLUDE_FROM_ALL
    tools/toolbar_snapshot.cpp
    src/notebooktoolbar.cpp src/notebooktoolbar.h
)
target_include_directories(toolbar-snapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(toolbar-snapshot PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets)

# Генератор заготовки теста по исходнику ячейки (чистый header).
add_executable(testtemplate-tests
    tests/testtemplate_test.cpp
    src/testtemplate.h
)
target_include_directories(testtemplate-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(testtemplate-tests PRIVATE Qt6::Core Qt6::Test)

# Ядро глобального поиска по проекту: маска файлов, правила обхода,
# матчинг строк и .ipynb. Чистая логика без виджетов — поэтому цель лёгкая
# и падает отдельно от GUI.
add_executable(projectsearch-tests
    tests/projectsearch_test.cpp
    src/projectsearch.cpp src/projectsearch.h
)
target_include_directories(projectsearch-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(projectsearch-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Test)

# Поле «Поиск по проекту» в строке файлового меню: габарит 200x20 держится
# вопреки глобальному QSS родителя, Enter/клик запускают поиск, пустой ввод
# сигнал не испускает.
add_executable(tabsearchfield-tests
    tests/tabsearchfield_test.cpp
    src/tabsearchfield.cpp src/tabsearchfield.h
)
target_include_directories(tabsearchfield-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(tabsearchfield-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# «Мне повезёт»: угадывание источника документации по контексту и белый
# список доменов для встроенного браузера (WebEngine работает без sandbox).
add_executable(docslookup-tests
    tests/docslookup_test.cpp
    src/docslookup.cpp src/docslookup.h
)
target_include_directories(docslookup-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(docslookup-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Test)

# Подсветка синтаксиса в CodeEditor: после загрузки в скрытую вкладку
# форматы блоков не вычислялись, и .py открывался серым (перезапуск лечил).
# Тест держит контракт refreshHighlighting().
# Подсветка синтаксиса: после открепления хайлайтера и при загрузке в
# скрытую вкладку форматы блоков не вычислялись, и .py открывался серым
# (перезапуск IDE лечил). Цель лёгкая: только хайлайтер и его тема.
# Сам сценарий «открыть .py и увидеть цвета» проверяет живой прогон
# приложения (CodeEditor линкуется только с главным окном целиком).
add_executable(codeeditor-highlight-tests
    tests/codeeditor_highlight_test.cpp
    tests/neuro_programm_stub_for_highlight_test.cpp
    src/codeeditor.cpp src/codeeditor.h
    src/minimaparea.cpp src/minimaparea.h
    src/breezeflatstyle.cpp src/breezeflatstyle.h
    src/embeddedheight.h
    src/wheeldispatch.h
    src/stickyscrollarea.cpp src/stickyscrollarea.h
    src/qhtmldelegate.cpp src/qhtmldelegate.h
    src/aipromptwidget.cpp src/aipromptwidget.h
    src/diagnosticcardwidget.cpp src/diagnosticcardwidget.h
    src/erroroverlaywidget.cpp src/erroroverlaywidget.h
)
target_compile_definitions(codeeditor-highlight-tests PRIVATE
    APP_BUILD_NUMBER="0"
    APP_VERSION_MAJOR=1
    APP_VERSION_MINOR=0
    APP_VERSION_PATCH=0
    PROJECT_SCRIPTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
)
target_include_directories(codeeditor-highlight-tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}
    ${TORCH_INCLUDE_DIRS}
    /home/elf/venv/lib/python3.14/site-packages/torch/include
    /home/elf/venv/lib/python3.14/site-packages/torch/include/torch/csrc/api/include
    /usr/include/opencv5 ${HARDCODED_OPENCV_INCLUDES}
)
target_link_libraries(codeeditor-highlight-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test KF6::Parts
    Qt6::WebEngineWidgets Qt6::Charts Qt6::Network Qt6::DBus Qt6::Sql
    Qt6::Concurrent Qt6::SerialPort)

# Диагностики pylsp -> волны в редакторе (чистый header + QTextDocument).
add_executable(lspdiagnosticselections-tests
    tests/lspdiagnosticselections_test.cpp
    src/lspdiagnosticselections.h
    src/celllinemap.h
)
target_include_directories(lspdiagnosticselections-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(lspdiagnosticselections-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Что из pylsp считать правдой для блокнота: логика (pyflakes) vs стиль
# PEP8 vs артефакт склейки ячеек (E402). Плюс поиск проблемы под курсором
# для всплывающей карточки. Чистые header-ы, без LSP-транспорта.
add_executable(notebookdiagnosticfilter-tests
    tests/notebookdiagnosticfilter_test.cpp
    src/notebookdiagnosticfilter.h
    src/lspdiagnosticselections.h
    src/celllinemap.h
)
target_include_directories(notebookdiagnosticfilter-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(notebookdiagnosticfilter-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test)

# Таблица типов файлов: чем открывать (.ipynb -> блокнот, requirements -> pip).
add_executable(filekind-tests
    tests/filekind_test.cpp
    src/filekind.h
)
target_include_directories(filekind-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(filekind-tests PRIVATE Qt6::Core Qt6::Test)

# Высота «окна просмотра» ячейки: 10 строк минимум + порог прокрутки.
add_executable(embeddedheight-tests
    tests/embeddedheight_test.cpp
    src/embeddedheight.h
)
target_include_directories(embeddedheight-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(embeddedheight-tests PRIVATE
    Qt6::Core Qt6::Gui Qt6::Test)

# Раскладка колеса мыши над ячейкой (Ctrl+колесо = ячейка, Shift+Ctrl = зум).
add_executable(wheeldispatch-tests
    tests/wheeldispatch_test.cpp
    src/wheeldispatch.h
)
target_include_directories(wheeldispatch-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(wheeldispatch-tests PRIVATE Qt6::Core Qt6::Test)

# Снимок блока ошибки без экрана (проверка читаемости трейсбека).
add_executable(output-snapshot EXCLUDE_FROM_ALL
    tools/output_snapshot.cpp
    src/outputwidget.cpp
    src/outputwidget.h
    src/outputblocksize.h
)
target_include_directories(output-snapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(output-snapshot PRIVATE Qt6::Widgets)

# Высота блока вывода: пиксели, а не строки; padding учтён.
add_executable(outputblocksize-tests
    tests/outputblocksize_test.cpp
    src/outputblocksize.h
)
target_include_directories(outputblocksize-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(outputblocksize-tests PRIVATE Qt6::Core Qt6::Gui Qt6::Test)

# Прокрутка при пересборке карточек: какая ячейка в центре вьюпорта.
add_executable(viewportanchor-tests
    tests/viewportanchor_test.cpp
    src/viewportanchor.h
)
target_include_directories(viewportanchor-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(viewportanchor-tests PRIVATE Qt6::Core Qt6::Gui Qt6::Test)

# Живой прогон панели «Поиск по проекту» без показа окна: собирает панель,
# запускает настоящий обход и печатает результат. НЕ тест: нужен для приёмки
# «ввод → воркер → модель → дерево» на реальном каталоге.
add_executable(projectsearch-snapshot EXCLUDE_FROM_ALL
    tools/projectsearch_snapshot.cpp
    src/projectsearch.cpp src/projectsearch.h
    src/projectsearchworker.cpp src/projectsearchworker.h
    src/searchresultmodel.cpp src/searchresultmodel.h
    src/searchresultdelegate.cpp src/searchresultdelegate.h
    src/projectsearchpanel.cpp src/projectsearchpanel.h
    src/notebookdocument.cpp src/notebookdocument.h
)
target_include_directories(projectsearch-snapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(projectsearch-snapshot PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets)

