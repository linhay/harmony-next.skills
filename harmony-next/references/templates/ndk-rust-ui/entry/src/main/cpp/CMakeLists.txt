cmake_minimum_required(VERSION 3.5.0)
project("entry")

set(RUST_UI_LIB
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../../rust/target/aarch64-unknown-linux-ohos/release/libnative_ui.a")

add_library(rust_ui STATIC IMPORTED GLOBAL)
set_target_properties(rust_ui PROPERTIES IMPORTED_LOCATION "${RUST_UI_LIB}")

add_library(entry SHARED
    napi_init.cpp
    native_ui_ffi.cpp
)

target_link_libraries(entry PUBLIC
    rust_ui
    libace_napi.z.so
    libace_ndk.z.so
)
