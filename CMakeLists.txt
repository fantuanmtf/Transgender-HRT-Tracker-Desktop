cmake_minimum_required(VERSION 3.25)
project(hrt VERSION 0.1.0 LANGUAGES C CXX)

option(HRT_SANITIZE "Enable address and undefined-behavior sanitizers" OFF)

set(HRT_WARNINGS "")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(HRT_WARNINGS -Wall -Wextra -Wpedantic -Wconversion)
endif()
set(HRT_C_WARNINGS "")
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(HRT_C_WARNINGS -Wall -Wextra -Wpedantic -Wconversion)
endif()

set(HRT_SANITIZER_FLAGS "")
if(HRT_SANITIZE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(HRT_SANITIZER_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()

add_library(hrt INTERFACE)
target_include_directories(hrt INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(hrt INTERFACE cxx_std_20)
if(WIN32)
    target_link_libraries(hrt INTERFACE bcrypt)
endif()

add_executable(hrt_cli
    src/cli/main.cpp
    src/cli/dispatch.cpp
    src/cli/args.cpp
    src/cli/commands/version.cpp
    src/cli/commands/init.cpp
    src/cli/commands/key.cpp
    src/cli/commands/profile.cpp
    src/cli/io/password.cpp
    src/cli/commands/drugs.cpp
    src/cli/commands/dose.cpp
    src/cli/commands/lab.cpp
    src/cli/commands/journal.cpp
    src/cli/commands/forecast.cpp
    src/cli/commands/calibrate.cpp
    src/cli/commands/issue.cpp
    src/cli/render/text_format.cpp
    src/cli/render/forecast_table.cpp
    src/cli/render/lab_overlay_table.cpp
    src/cli/render/pd_table.cpp
    src/cli/render/lab_table.cpp
    src/cli/render/journal_table.cpp
    src/cli/render/calibration_report.cpp
)
target_include_directories(hrt_cli PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/cli")
target_link_libraries(hrt_cli PRIVATE hrt)
target_compile_options(hrt_cli PRIVATE ${HRT_WARNINGS} ${HRT_SANITIZER_FLAGS})
target_link_options(hrt_cli PRIVATE ${HRT_SANITIZER_FLAGS})
set_target_properties(hrt_cli PROPERTIES OUTPUT_NAME hrt)

include(CTest)
if(BUILD_TESTING)
    add_executable(hrt_tests
        tests/test_main.cpp
        tests/unit/version_test.cpp
        tests/unit/base/fp_test.cpp
        tests/unit/base/fp_exp_test.cpp
        tests/unit/base/decimal_test.cpp
        tests/unit/base/decimal_format_test.cpp
        tests/unit/base/pgml_test.cpp
        tests/unit/base/time_test.cpp
        tests/unit/model/profile_test.cpp
        tests/unit/model/lab_result_test.cpp
        tests/unit/model/journal_entry_test.cpp
        tests/unit/pd/age_baseline_test.cpp
        tests/unit/pd/binding_test.cpp
        tests/unit/pd/dynamics_test.cpp
        tests/unit/pd/pd_forecast_test.cpp
        tests/unit/model/schedule_test.cpp
        tests/unit/pk/bateman_test.cpp
        tests/unit/pk/analyte_predictor_test.cpp
        tests/unit/fit/grid_test.cpp
        tests/unit/fit/objective_test.cpp
        tests/unit/fit/posterior_test.cpp
        tests/unit/fit/methods_test.cpp
        tests/unit/app/calibration_test.cpp
        tests/unit/drugs/catalog_test.cpp
        tests/unit/app/forecast_test.cpp
        tests/unit/app/lab_overlay_test.cpp
        tests/unit/store/json_test.cpp
        tests/unit/store/vault_codec_test.cpp
        tests/unit/store/vault_io_test.cpp
        tests/unit/app/vault_session_test.cpp
        tests/unit/crypto/c11_crypto_test.c
        tests/unit/crypto/c11_all_headers_test.c
        tests/unit/crypto/crypto_common_test.cpp
        tests/unit/crypto/sha256_test.cpp
        tests/unit/crypto/sha512_test.cpp
        tests/unit/crypto/bigint_test.cpp
        tests/unit/crypto/wipe_file_test.cpp
        tests/unit/store/openssl_backend_test.cpp
        tests/unit/store/gpg_backend_test.cpp
        tests/unit/crypto/rsa_test.cpp
        tests/unit/store/own_envelope_test.cpp
        tests/unit/store/vault_store_test.cpp
        tests/unit/crypto/hmac_pbkdf2_test.cpp
        tests/unit/crypto/aes_gcm_test.cpp
        tests/integration/cli_test.cpp
        tests/integration/key_cli_test.cpp
        tests/integration/migrate_cli_test.cpp
        tests/integration/lab_cli_test.cpp
        tests/unit/app/lab_csv_test.cpp
    tests/unit/infer/infer_util_test.cpp
    tests/unit/infer/predict_test.cpp
    tests/unit/infer/mipd_test.cpp
    tests/unit/infer/ekf_test.cpp
    tests/unit/infer/ou_kalman_test.cpp
    tests/unit/infer/full_bayes_test.cpp
        tests/integration/lab_import_cli_test.cpp
        tests/integration/journal_cli_test.cpp
        tests/integration/catalog_cli_test.cpp
        tests/integration/calibration_cli_test.cpp
    tests/integration/inference_cli_test.cpp
        tests/integration/profile_cli_test.cpp
        tests/integration/pd_forecast_cli_test.cpp
    )
    target_include_directories(hrt_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_compile_definitions(hrt_tests PRIVATE HRT_CLI_PATH="$<TARGET_FILE:hrt_cli>"
        HRT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(hrt_tests PRIVATE hrt)
    target_compile_options(hrt_tests PRIVATE ${HRT_WARNINGS} ${HRT_SANITIZER_FLAGS})
    set_source_files_properties(tests/unit/crypto/c11_crypto_test.c
                                tests/unit/crypto/c11_all_headers_test.c PROPERTIES
        COMPILE_OPTIONS "-std=c11;${HRT_C_WARNINGS};${HRT_SANITIZER_FLAGS}")
    target_link_options(hrt_tests PRIVATE ${HRT_SANITIZER_FLAGS})
    add_test(NAME hrt_tests COMMAND hrt_tests)
endif()
