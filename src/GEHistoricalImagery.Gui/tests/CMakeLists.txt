find_package(Qt6 REQUIRED COMPONENTS Test)

# Speaks the backend's protocol without accessing the network
qt_add_executable(fake_backend fake_backend.cpp)
target_link_libraries(fake_backend PRIVATE Qt6::Core)
set_target_properties(fake_backend PROPERTIES WIN32_EXECUTABLE OFF MACOSX_BUNDLE OFF)

function(add_gehi_test name)
	qt_add_executable(${name} ${name}.cpp ${ARGN})
	set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE OFF MACOSX_BUNDLE OFF)
	target_link_libraries(${name} PRIVATE gehi_gui Qt6::Test)
	target_compile_definitions(${name} PRIVATE FAKE_BACKEND="$<TARGET_FILE:fake_backend>")
	add_dependencies(${name} fake_backend)
	# On Windows, QtTest writes to the debugger instead of redirected output, so the results are also needed as a file.
	add_test(NAME ${name} COMMAND ${name} -o ${name}.log,txt -o -,txt)
	set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTEST_FUNCTION_TIMEOUT=30000" TIMEOUT 120)
endfunction()

add_gehi_test(tst_core)
add_gehi_test(tst_session TestEnvironment.h)
add_gehi_test(tst_mainwindow TestEnvironment.h)
