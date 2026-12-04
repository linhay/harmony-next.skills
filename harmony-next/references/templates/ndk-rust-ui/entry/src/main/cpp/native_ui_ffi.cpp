#include "native_ui_ffi.h"

#include <arkui/native_interface.h>
#include <arkui/native_node.h>

struct NativeUiBridge {
    ArkUI_NodeContentHandle content;
    ArkUI_NodeHandle root;
    ArkUI_NativeNodeAPI_1* nodeApi;
};

extern "C" int32_t native_ui_create(void* content, NativeUiBridge** bridge)
{
    if (content == nullptr || bridge == nullptr) {
        return -1;
    }

    auto* nodeContent = reinterpret_cast<ArkUI_NodeContentHandle>(content);
    ArkUI_NativeNodeAPI_1* nodeApi = nullptr;
    OH_ArkUI_GetModuleInterface(
        ARKUI_NATIVE_NODE, ArkUI_NativeNodeAPI_1, nodeApi);
    if (nodeApi == nullptr) {
        return -2;
    }

    ArkUI_NodeHandle root = nodeApi->createNode(ARKUI_NODE_COLUMN);
    if (root == nullptr) {
        return -3;
    }
    if (OH_ArkUI_NodeContent_AddNode(nodeContent, root) !=
        ARKUI_ERROR_CODE_NO_ERROR) {
        nodeApi->disposeNode(root);
        return -4;
    }

    auto* result = new NativeUiBridge {nodeContent, root, nodeApi};
    *bridge = result;
    return 0;
}

extern "C" int32_t native_ui_set_background(
    NativeUiBridge* bridge, uint32_t color)
{
    if (bridge == nullptr || bridge->nodeApi == nullptr) {
        return -1;
    }

    ArkUI_NumberValue value[] = {{.u32 = color}};
    ArkUI_AttributeItem item {value, 1};
    return bridge->nodeApi->setAttribute(
        bridge->root, NODE_BACKGROUND_COLOR, &item);
}

extern "C" int32_t native_ui_destroy(NativeUiBridge* bridge)
{
    if (bridge == nullptr) {
        return 0;
    }

    if (bridge->nodeApi != nullptr) {
        OH_ArkUI_NodeContent_RemoveNode(bridge->content, bridge->root);
        bridge->nodeApi->disposeNode(bridge->root);
    }
    delete bridge;
    return 0;
}
