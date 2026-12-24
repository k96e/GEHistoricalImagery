cmake_minimum_required(VERSION 3.21)

# The version is shared with the command line program.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../GEHistoricalImagery/GEHistoricalImagery.csproj" backend_project)
string(REGEX MATCH "<Version>([0-9.]+)</Version>" _ "${backend_project}")
project(GEHistoricalImageryGui VERSION ${CMAKE_MATCH_1} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

option(GEHI_BUILD_TESTS "Build the tests" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Svg Widgets LinguistTools)
qt_standard_project_setup()

# Everything except for main, so that it can be tested
qt_add_library(gehi_gui STATIC
	src/core/AppSettings.cpp src/core/AppSettings.h
	src/core/CommandProcess.cpp src/core/CommandProcess.h
	src/core/DateEntry.cpp src/core/DateEntry.h
	src/core/ExportRequest.cpp src/core/ExportRequest.h
	src/core/Geo.cpp src/core/Geo.h
	src/core/JobQueue.cpp src/core/JobQueue.h
	src/core/Region.cpp src/core/Region.h
	src/core/ServiceClient.cpp src/core/ServiceClient.h
	src/core/Session.cpp src/core/Session.h
	src/map/Basemap.cpp src/map/Basemap.h
	src/map/MapView.cpp src/map/MapView.h
	src/map/PreviewLayer.cpp src/map/PreviewLayer.h
	src/map/TileLayer.cpp src/map/TileLayer.h
	src/map/Viewport.h
	src/ui/DateList.cpp src/ui/DateList.h
	src/ui/DatesPanel.cpp src/ui/DatesPanel.h
	src/ui/Dialogs.cpp src/ui/Dialogs.h
	src/ui/ExportPanel.cpp src/ui/ExportPanel.h
	src/ui/MainWindow.cpp src/ui/MainWindow.h
	src/ui/RegionPanel.cpp src/ui/RegionPanel.h
	src/ui/SearchBox.cpp src/ui/SearchBox.h
	src/ui/TaskPanel.cpp src/ui/TaskPanel.h
	src/ui/Theme.cpp src/ui/Theme.h
	src/ui/Timeline.cpp src/ui/Timeline.h
	src/ui/Widgets.cpp src/ui/Widgets.h
)
target_include_directories(gehi_gui PUBLIC src)
target_link_libraries(gehi_gui PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Svg Qt6::Widgets)
target_compile_definitions(gehi_gui
	PUBLIC GEHI_VERSION="${PROJECT_VERSION}"
	PRIVATE GEHI_SOURCE_BACKEND_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../GEHistoricalImagery")
if(MSVC)
	target_compile_options(gehi_gui PUBLIC /utf-8 /W3)
else()
	target_compile_options(gehi_gui PUBLIC -Wall -Wextra)
endif()

set(app_icon)
if(WIN32)
	enable_language(RC)
	set(app_icon resources/app.rc)
elseif(APPLE)
	set(app_icon resources/app.icns)
	set_source_files_properties(${app_icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
qt_add_executable(GEHistoricalImageryGui WIN32 MACOSX_BUNDLE
	src/main.cpp
	resources/resources.qrc
	${app_icon}
)
set_target_properties(GEHistoricalImageryGui PROPERTIES
	AUTORCC ON
	MACOSX_BUNDLE_BUNDLE_NAME GEHistoricalImagery
	MACOSX_BUNDLE_ICON_FILE app.icns
	MACOSX_BUNDLE_GUI_IDENTIFIER com.github.mbucari.gehistoricalimagery.gui
	MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
	MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)
target_link_libraries(GEHistoricalImageryGui PRIVATE gehi_gui)

# The English file only has the plural forms.
# After changing texts in the code, build the target "update_translations" and edit the .ts files with Qt Linguist.
qt_add_translations(GEHistoricalImageryGui
	TS_FILES i18n/gehi_en.ts i18n/gehi_zh_CN.ts
	SOURCES src
	RESOURCE_PREFIX /i18n
)

include(GNUInstallDirs)
install(TARGETS GEHistoricalImageryGui
	BUNDLE DESTINATION .
	RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
if(MSVC)
	# The Visual C++ runtime, which is not part of Windows
	set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
	include(InstallRequiredSystemLibraries)
endif()
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.5)
	# Copies Qt next to the program
	qt_generate_deploy_app_script(TARGET GEHistoricalImageryGui OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
	install(SCRIPT ${deploy_script})
endif()

if(GEHI_BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()
