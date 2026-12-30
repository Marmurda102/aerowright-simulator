FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(Catch2)

add_executable(aerowright_tests
    test_atmosphere.cpp
    test_naca.cpp
    test_wing_mesh.cpp
    test_project_file.cpp
    test_settings.cpp
    test_lbm.cpp
    test_aero.cpp
    test_balance.cpp
    test_envelope.cpp
    test_structure.cpp
    test_summary.cpp
    test_threads.cpp
    poison_freed_memory.cpp
    test_guide.cpp
    test_accuracy.cpp
    Accuracy.cpp
)
target_link_libraries(aerowright_tests PRIVATE aerowright_project Catch2::Catch2WithMain)
target_compile_definitions(aerowright_tests PRIVATE AEROWRIGHT_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

# Our curves for the validation page (tools/make-validation-page.py).
add_executable(aerowright_accuracy EXCLUDE_FROM_ALL accuracy_report.cpp Accuracy.cpp)
target_link_libraries(aerowright_accuracy PRIVATE aerowright_project)
target_compile_definitions(aerowright_accuracy PRIVATE AEROWRIGHT_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

include(${catch2_SOURCE_DIR}/extras/Catch.cmake)
catch_discover_tests(aerowright_tests)

# The presets' sizes and flight numbers for the documentation (tools/make-documentation.py).
add_executable(aerowright_documentation_data EXCLUDE_FROM_ALL ${PROJECT_SOURCE_DIR}/tools/export-documentation-data.cpp)
target_link_libraries(aerowright_documentation_data PRIVATE aerowright_project nlohmann_json::nlohmann_json)

# The home screen's wing for the website (website/images/wing.bin).
add_executable(aerowright_home_wing EXCLUDE_FROM_ALL ${PROJECT_SOURCE_DIR}/tools/export-home-wing.cpp)
target_link_libraries(aerowright_home_wing PRIVATE aerowright_project)
