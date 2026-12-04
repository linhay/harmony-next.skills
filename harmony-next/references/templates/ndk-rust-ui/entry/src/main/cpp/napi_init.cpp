#include "napi/native_api.h"
#include "arkui/native_node_napi.h"
#include <stdint.h>

extern "C" int32_t rust_ui_create(void* content);
extern "C" int32_t rust_ui_destroy(void);

static napi_value CreateNativeRoot(
    napi_env env, napi_callback_info info)
{
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok ||
        argc < 1) {
        napi_throw_type_error(env, nullptr, "NodeContent is required");
        return nullptr;
    }

    ArkUI_NodeContentHandle content = nullptr;
    if (OH_ArkUI_GetNodeContentFromNapiValue(env, argv[0], &content) !=
        ARKUI_ERROR_CODE_NO_ERROR) {
        napi_throw_type_error(env, nullptr, "content must be NodeContent");
        return nullptr;
    }

    const int32_t status = rust_ui_create(reinterpret_cast<void*>(content));
    if (status != 0) {
        napi_throw_error(env, nullptr, "Rust UI creation failed");
    }
    return nullptr;
}

static napi_value DestroyNativeRoot(
    napi_env env, napi_callback_info info)
{
    const int32_t status = rust_ui_destroy();
    if (status != 0) {
        napi_throw_error(env, nullptr, "Rust UI destruction failed");
    }
    return nullptr;
}

EXTERN_C_START
static napi_value Init(napi_env env, napi_value exports)
{
    napi_property_descriptor desc[] = {
        {"createNativeRoot", nullptr, CreateNativeRoot, nullptr, nullptr,
         nullptr, napi_default, nullptr},
        {"destroyNativeRoot", nullptr, DestroyNativeRoot, nullptr, nullptr,
         nullptr, napi_default, nullptr},
    };
    if (napi_define_properties(
            env, exports, sizeof(desc) / sizeof(desc[0]), desc) != napi_ok) {
        return nullptr;
    }
    return exports;
}
EXTERN_C_END

static napi_module nativeModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = Init,
    .nm_modname = "entry",
    .nm_priv = nullptr,
    .reserved = {0},
};

extern "C" __attribute__((constructor))
void RegisterEntryModule(void)
{
    napi_module_register(&nativeModule);
}
