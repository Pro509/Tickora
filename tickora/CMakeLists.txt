# Tickora — an analysis-only market app for retail investors.
# Built from FinceptTerminal (AGPL-3.0). See NOTICE.md.
cmake_minimum_required(VERSION 3.21)
project(Tickora VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(APPLE)
  enable_language(OBJCXX)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent Svg)

set(TICKORA_SOURCES
  src/main.cpp
  src/core/AppSettings.cpp
  src/core/SecretStore.cpp
  src/core/Http.cpp
  src/core/Format.cpp
  src/core/Theme.cpp
  src/core/Totp.cpp
  src/data/MarketData.cpp
  src/data/News.cpp
  src/data/Portfolio.cpp
  src/data/Profiles.cpp
  src/data/Universe.cpp
  src/analytics/Analytics.cpp
  src/analytics/History.cpp
  src/brokers/Brokers.cpp
  src/ai/Llm.cpp
  src/ai/Mcp.cpp
  src/ai/Tools.cpp
  src/ui/Widgets.cpp
  src/ui/kit/Kit.cpp
  src/ui/kit/Charts.cpp
  src/ui/markets/MarketsTab.cpp
  src/ui/setup/SetupSheets.cpp
  src/ui/MainWindow.cpp
  src/ui/HomeTab.cpp
  src/ui/PortfolioTab.cpp
  src/ui/StockTab.cpp
  src/ui/NewsTab.cpp
  src/ui/AskAiTab.cpp
  src/ui/SettingsTab.cpp
  src/ui/UiAudit.cpp
  src/ui/AnswerFormat.cpp
  src/update/Updater.cpp
  resources/tickora.qrc
)
if(APPLE)
  list(APPEND TICKORA_SOURCES src/core/SecretStore_mac.mm)
  set_source_files_properties(src/core/SecretStore_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  set(MACOSX_BUNDLE_ICON_FILE tickora.icns)
  set(TICKORA_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/tickora.icns)
  set_source_files_properties(${TICKORA_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  list(APPEND TICKORA_SOURCES ${TICKORA_ICON})
endif()

qt_add_executable(Tickora MACOSX_BUNDLE ${TICKORA_SOURCES})
target_include_directories(Tickora PRIVATE src)
set(TICKORA_SOURCE_URL "https://github.com/Pro509/Tickora" CACHE STRING "Where users get the source code (AGPL)")
target_compile_definitions(Tickora PRIVATE TICKORA_VERSION="${PROJECT_VERSION}" TICKORA_SOURCE_URL="${TICKORA_SOURCE_URL}")
target_link_libraries(Tickora PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Svg)
if(APPLE)
  target_link_libraries(Tickora PRIVATE "-framework Security" "-framework Foundation")
  set_target_properties(Tickora PROPERTIES
    OUTPUT_NAME Tickora
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER org.tickora.app
    MACOSX_BUNDLE_BUNDLE_NAME Tickora
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()

option(TICKORA_BUILD_TESTS "Build unit tests" ON)
if(TICKORA_BUILD_TESTS)
  find_package(Qt6 COMPONENTS Test)
  if(Qt6Test_FOUND)
    enable_testing()
    qt_add_executable(tickora_tests tests/tst_tickora.cpp
      src/core/Format.cpp src/core/Theme.cpp src/core/Totp.cpp src/data/News.cpp src/data/Portfolio.cpp
      src/ai/Tools.cpp src/ai/Mcp.cpp src/ai/Llm.cpp src/core/Http.cpp src/core/AppSettings.cpp src/core/SecretStore.cpp
      src/data/MarketData.cpp src/ui/AnswerFormat.cpp src/update/Updater.cpp src/analytics/Analytics.cpp)
    if(APPLE)
      target_sources(tickora_tests PRIVATE src/core/SecretStore_mac.mm)
      target_link_libraries(tickora_tests PRIVATE "-framework Security" "-framework Foundation")
    endif()
    target_include_directories(tickora_tests PRIVATE src)
    target_compile_definitions(tickora_tests PRIVATE TICKORA_VERSION="${PROJECT_VERSION}" TICKORA_SOURCE_URL="${TICKORA_SOURCE_URL}")
    target_link_libraries(tickora_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Test Qt6::Concurrent)
    add_test(NAME tickora_tests COMMAND tickora_tests)
  endif()
endif()
