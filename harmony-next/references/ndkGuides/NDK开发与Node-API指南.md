# HarmonyOS NDK 与 ArkUI Native UI 开发指南

本页把 HarmonyOS NDK、ArkUI Native UI、Node-API 和 Rust FFI 放在同一条可落地的工程链路里。它适用于 API 12–26 的 Stage 模型应用。SDK、DevEco Studio、构建插件和头文件版本要以当前工程实际安装版本为准。

官方入口：[NDK 开发导读](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/ndk-development-overview/)、[基于 NDK 构建 UI 概述](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/ndk-build-ui-overview/)、[接入 ArkTS 页面](https://developer.huawei.com/consumer/cn/doc/HarmonyOS-Guides/ndk-access-the-arkts-page/)。

## 1. 先选对开发范式

通用页面优先使用 ArkTS 声明式 UI。它负责状态管理、组件组合和大部分页面迭代。ArkUI NDK 适合以下场景：

- 需要从 Native 侧动态创建、挂载或操作组件树。
- 需要复用已有 C/C++ UI 库，或把既有渲染框架接入 ArkUI。
- 需要更细粒度的节点、属性、事件和绘制控制。
- 计算密集型逻辑可以放在 Native 或 Rust 中，但 UI 节点的创建、属性更新和事件处理仍须遵守 ArkUI 的线程约束。

NDK 只覆盖 HarmonyOS 的一部分底层能力，不等同于完整 ArkTS/JS API。通用页面全部改写为 Native 会增加状态同步、生命周期、内存和多 ABI 维护成本。

### 1.1 四层架构

```text
ArkTS 页面
  └─ NodeContent + ContentSlot      页面占位与显示
       └─ Node-API                  libentry.so 的 ArkTS/Native 桥接
            └─ ArkUI Native C API   ArkUI_NativeNodeAPI_1 与 NodeContent API
                 └─ Native / Rust   节点树、属性、事件和业务计算
```

`ContentSlot` 是 ArkTS 页面中的占位组件，`NodeContent` 是挂载对象。Native 侧取得 `ArkUI_NodeContentHandle` 后，把根节点添加到该对象，组件才会出现在页面的 UI 树中。Native 节点挂载后，与 ArkTS 节点共享布局、渲染和事件处理规则。

## 2. 工具链与工程边界

### 2.1 C/C++ NDK

准备与工程 API 版本匹配的 DevEco Studio、HarmonyOS SDK/NDK、CMake、Ninja 和 LLVM/Clang。NDK 中的 `build/hmos.toolchain.cmake` 提供 HarmonyOS 交叉编译默认值，`llvm` 目录提供编译器。

模块级 `build-profile.json5` 使用 `buildOption.externalNativeOptions` 关联 CMake。字段名是 `path`、`abiFilters`、`arguments` 和 `cppFlags`，示例：

```json5
{
  "buildOption": {
    "externalNativeOptions": {
      "path": "./src/main/cpp/CMakeLists.txt",
      "abiFilters": ["arm64-v8a", "x86_64"]
    }
  }
}
```

以 DevEco 生成的模板为准合并这段配置。API 版本或工程插件变化时，不要把旧字段名直接复制到新工程。

旧资料中可能把 Native 构建配置称为 `externalNativeBuild`。当前 DevEco module `build-profile.json5` 的常用字段是 `externalNativeOptions`，遇到两种写法时以当前工程生成的模板和 Hvigor 报错为准。

### 2.2 目录约定

一个能说明完整链路的最小目录如下：

```text
entry/src/main/
├── ets/pages/Index.ets
└── cpp/
    ├── CMakeLists.txt
    ├── napi_init.cpp
    ├── NativeEntry.cpp
    ├── NativeEntry.h
    └── types/libentry/
        ├── Index.d.ts
        └── oh-package.json5
```

`oh-package.json5` 的 `name` 必须和 ArkTS 的 `import` 名称对应，常见的默认值是 `libentry.so`：

```json5
{
  "name": "libentry.so",
  "types": "./Index.d.ts",
  "version": "1.0.0",
  "description": "Native bridge types"
}
```

## 3. 用 ContentSlot 挂载 Native UI

### 3.1 ArkTS 页面

页面先创建 `NodeContent`，再把它传给 Native 桥接方法。隐藏 Native UI 时要先从 `NodeContent` 移除根节点，再释放 Native 节点和回调资源。

```ts
import nativeNode from 'libentry.so';
import { NodeContent } from '@kit.ArkUI';

@Entry
@Component
struct Index {
  private rootSlot: NodeContent = new NodeContent();
  @State showNative: boolean = false;

  private toggleNative(): void {
    this.showNative = !this.showNative;
    if (this.showNative) {
      nativeNode.createNativeRoot(this.rootSlot);
    } else {
      nativeNode.destroyNativeRoot();
    }
  }

  build() {
    Column() {
      Button(this.showNative ? 'Hide Native UI' : 'Show Native UI')
        .onClick(() => this.toggleNative())
      Row() {
        ContentSlot(this.rootSlot)
      }
      .layoutWeight(1)
    }
    .width('100%')
    .height('100%')
  }
}
```

不要把 `ContentSlot` 当成普通字符串容器。只有同一个 `NodeContent` 对象被传入 Native 并调用 `OH_ArkUI_NodeContent_AddNode` 后，Native 节点才会被渲染。

### 3.2 Node-API 类型声明与桥接

```ts
// entry/src/main/cpp/types/libentry/Index.d.ts
export const createNativeRoot: (content: Object) => void;
export const destroyNativeRoot: () => void;
```

`napi_init.cpp` 只做参数桥接和导出。页面状态、节点树和资源所有权放在 Native UI 管理对象中，不要把一个临时局部变量的地址保存到异步回调。

```cpp
#include "napi/native_api.h"
#include "NativeEntry.h"

EXTERN_C_START
static napi_value Init(napi_env env, napi_value exports)
{
    napi_property_descriptor desc[] = {
        {"createNativeRoot", nullptr, NativeModule::CreateNativeRoot,
         nullptr, nullptr, nullptr, napi_default, nullptr},
        {"destroyNativeRoot", nullptr, NativeModule::DestroyNativeRoot,
         nullptr, nullptr, nullptr, napi_default, nullptr},
    };
    napi_status status = napi_define_properties(
        env, exports, sizeof(desc) / sizeof(desc[0]), desc);
    if (status != napi_ok) {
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
```

Native 回调开始时把 `argc` 初始化为实际接收的数组容量，并检查 `napi_get_cb_info` 的返回值和参数类型。缺少 `NodeContent` 时，应通过 `napi_throw_type_error` 返回错误，不能继续解引用空句柄。

### 3.3 初始化 ArkUI Native 模块

ArkUI Native UI 的能力通过函数指针结构体暴露。使用前先调用 `OH_ArkUI_GetModuleInterface`，再用 `ArkUI_NativeNodeAPI_1` 创建节点、挂载子节点、设置属性和注册事件。

```cpp
#include <arkui/native_node_napi.h>
#include <arkui/native_interface.h>
#include <arkui/native_node.h>

static ArkUI_NativeNodeAPI_1* g_nodeApi = nullptr;

static bool InitArkUINative()
{
    OH_ArkUI_GetModuleInterface(
        ARKUI_NATIVE_NODE, ArkUI_NativeNodeAPI_1, g_nodeApi);
    return g_nodeApi != nullptr;
}
```

`createNode` 返回的节点由 Native 侧管理。典型的节点树操作如下：

```cpp
ArkUI_NodeHandle root = g_nodeApi->createNode(ARKUI_NODE_COLUMN);
ArkUI_NodeHandle child = g_nodeApi->createNode(ARKUI_NODE_TEXT);
if (root == nullptr || child == nullptr) {
    // 释放已创建的节点，并向 ArkTS 返回错误。
}

g_nodeApi->addChild(root, child);

ArkUI_NumberValue widthValue[] = {{.f32 = 100.0f}};
ArkUI_AttributeItem width = {widthValue, 1};
g_nodeApi->setAttribute(root, NODE_WIDTH, &width);

ArkUI_NumberValue colorValue[] = {{.u32 = 0xff112233}};
ArkUI_AttributeItem color = {colorValue, 1};
g_nodeApi->setAttribute(root, NODE_BACKGROUND_COLOR, &color);
```

组件类型查 `ArkUI_NodeType`，属性查 `ArkUI_NodeAttributeType`，事件查 `ArkUI_NodeEventType`。`setAttribute` 的 `ArkUI_AttributeItem` 形状依属性类型而定，不能把所有属性都当成同一种数值。

### 3.4 挂载、卸载和销毁

桥接方法的核心顺序如下：

```cpp
ArkUI_NodeContentHandle contentHandle = nullptr;
ArkUI_NodeHandle rootNode = nullptr;

napi_value CreateNativeRoot(napi_env env, napi_callback_info info)
{
    size_t argc = 1;
    napi_value argv[1] = {nullptr};
    if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok ||
        argc < 1 || !InitArkUINative()) {
        napi_throw_error(env, nullptr, "invalid Native UI arguments");
        return nullptr;
    }

    if (OH_ArkUI_GetNodeContentFromNapiValue(env, argv[0], &contentHandle) !=
        ARKUI_ERROR_CODE_NO_ERROR) {
        napi_throw_type_error(env, nullptr, "content must be NodeContent");
        return nullptr;
    }

    rootNode = g_nodeApi->createNode(ARKUI_NODE_COLUMN);
    if (rootNode == nullptr ||
        OH_ArkUI_NodeContent_AddNode(contentHandle, rootNode) !=
            ARKUI_ERROR_CODE_NO_ERROR) {
        if (rootNode != nullptr) {
            g_nodeApi->disposeNode(rootNode);
            rootNode = nullptr;
        }
        napi_throw_error(env, nullptr, "failed to mount Native UI");
    }
    return nullptr;
}

napi_value DestroyNativeRoot(napi_env, napi_callback_info)
{
    if (contentHandle != nullptr && rootNode != nullptr) {
        OH_ArkUI_NodeContent_RemoveNode(contentHandle, rootNode);
        g_nodeApi->disposeNode(rootNode);
        rootNode = nullptr;
    }
    contentHandle = nullptr;
    return nullptr;
}
```

示例只表达单实例流程。多窗口、多 UIAbility 或可重复进入页面的应用应把 `contentHandle`、根节点、事件回调和引用放进实例对象，不能使用一个进程级全局状态覆盖不同页面。

### 3.5 事件和生命周期

```cpp
g_nodeApi->addNodeEventReceiver(root, [](ArkUI_NodeEvent* event) {
    // 只在回调期间读取 event。不要保存 event 指针。
});
g_nodeApi->registerNodeEvent(root, NODE_ON_CLICK, 0, nullptr);
```

生产代码需要记录每个节点注册过的事件，在销毁前反注册。回调中的 `ArkUI_NodeEvent` 和自定义事件对象只在回调期间有效。根节点卸载后再销毁节点，避免 UI 树继续持有悬空句柄。

### 3.6 API 22+ 多线程节点创建

默认的 `ARKUI_NATIVE_NODE` 接口仍按主线程约束使用。API 22 起，ArkUI 另外提供 `ARKUI_MULTI_THREAD_NATIVE_NODE` 接口集合，用于支持多线程的节点创建和相关操作。不能因为工程使用了 API 22 或更高版本，就把所有 Native UI 接口任意放到后台线程。

```cpp
ArkUI_NativeNodeAPI_1* multiThreadNodeApi = nullptr;
OH_ArkUI_GetModuleInterface(
    ARKUI_MULTI_THREAD_NATIVE_NODE, ArkUI_NativeNodeAPI_1, multiThreadNodeApi);
```

使用多线程接口时遵循这条边界：

- API 21 及以下，把节点创建、属性设置和挂载流程放在 UI 线程。
- API 22 及以上，只从 `ARKUI_MULTI_THREAD_NATIVE_NODE` 取得明确支持的接口。具体成员和起始版本以当前 SDK 的 `native_node.h` 为准。
- 工作线程适合预创建处于 Free 状态的节点。节点挂到页面树后成为 Attached 状态，访问它之前要确认该接口允许跨线程调用。
- 同一个 Free 节点不能被多个线程并发读写。并行线程数量要根据设备核数和任务耗时控制，官方建议不要超过 4 个。
- 只有 UI 线程支持的操作，通过 `OH_ArkUI_PostUITask` 或 `OH_ArkUI_PostUITaskAndWait` 回到 UI 线程。`PostUITaskAndWait` 会阻塞调用线程，不能在高频路径中滥用。
- Rust 线程也遵循相同规则。Rust 的 `Send` 或 `Sync` 实现不能改变 ArkUI 句柄本身的线程契约。

不要把“后台计算线程”和“多线程 ArkUI 节点 API”混为一谈。前者只处理业务数据，后者还要遵守 API 版本、接口集合、节点状态和单节点并发访问规则。

## 4. 高级 UI 场景索引

核心挂载链路完成后，按场景继续查下面的分支。每个分支都要沿用同一套句柄、线程和销毁规则。

| 场景 | 重点 | 离线入口 |
| --- | --- | --- |
| 基础输入和手势 | 节点事件、触摸、鼠标、按键、点击、拖动、长按、捏合、旋转和滑动 | [`native_node.h`](../JsEtsAPIReference/topics/misc/native_node.h.md)、[`native_gesture.h`](../JsEtsAPIReference/topics/misc/native_gesture.h.md)、[`ArkUI_NativeGestureAPI_1`](../JsEtsAPIReference/topics/misc/ArkUI_NativeGestureAPI_1.md) |
| 动画 | `ArkUI_ContextHandle`、属性动画、关键帧动画、动画完成回调和选项销毁 | [`native_animate.h`](../JsEtsAPIReference/topics/misc/native_animate.h.md)、[`ArkUI_NativeAnimateAPI_1`](../JsEtsAPIReference/topics/misc/ArkUI_NativeAnimateAPI_1.md) |
| 长列表和懒加载 | `NodeAdapter` 的创建、复用、插入、删除、移动和事件回调 | [`ArkUI_NodeAdapter_`](../JsEtsAPIReference/topics/misc/ArkUI_NodeAdapter_.md)、[`ArkUI_NodeAdapterEvent`](../JsEtsAPIReference/topics/misc/ArkUI_NodeAdapterEvent.md) |
| 弹窗 | 弹窗控制器、内容对象、显示、关闭和控制器销毁 | [`native_dialog.h`](../JsEtsAPIReference/topics/misc/native_dialog.h.md)、[`ArkUI_NativeDialogAPI_1`](../JsEtsAPIReference/topics/misc/ArkUI_NativeDialogAPI_1.md) |
| 自定义组件和绘制 | `ARKUI_NODE_CUSTOM`、测算、布局、自定义事件和绘制回调 | [`ArkUI_NodeCustomEvent`](../JsEtsAPIReference/topics/misc/ArkUI_NodeCustomEvent.md)、[`native_render.h`](../JsEtsAPIReference/topics/misc/native_render.h.md) |
| 混合 ArkTS 组件 | `ComponentContent`、`OH_ArkUI_GetNodeHandleFromNapiValue`、`napi_ref` 和混合组件更新 | [`ArkUI_EmbeddedComponentOption`](../JsEtsAPIReference/topics/misc/ArkUI_EmbeddedComponentOption.md)、[`native_node_napi.h`](../JsEtsAPIReference/topics/misc/native_node_napi.h.md) |
| 无障碍和 XComponent | 自绘制无障碍、AccessibilityProvider、surface 和输入事件 | [`native_interface_accessibility.h`](../JsEtsAPIReference/topics/misc/native_interface_accessibility.h.md)、[`ArkUI_Accessibility`](../JsEtsAPIReference/topics/misc/ArkUI_Accessibility.md)、[`native_interface_xcomponent.h`](../JsEtsAPIReference/topics/misc/native_interface_xcomponent.h.md) |
| 多实例 | UIContext、`OH_ArkUI_RunTaskInScope`、实例级句柄和上下文隔离 | [`native_node.h`](../JsEtsAPIReference/topics/misc/native_node.h.md) |

官方 UI 总览列出的动画、事件、长列表、弹窗、自定义组件、嵌入 ArkTS、无障碍、多实例和多线程都属于独立场景。当前离线包提供 API 入口和本指南的共用约束，场景示例以官方在线页面为准。

## 5. CMake 与链接

UI NDK 和 Node-API 是两个链接依赖。只使用 Node-API 的模块链接 `libace_napi.z.so`，使用 ArkUI Native UI 的模块还要链接 `libace_ndk.z.so`。

```cmake
cmake_minimum_required(VERSION 3.5.0)
project("entry")

add_library(entry SHARED
    napi_init.cpp
    NativeEntry.cpp
)

target_link_libraries(entry PUBLIC
    libace_napi.z.so
    libace_ndk.z.so
)
```

新增的 `.cpp` 或 `.c` 文件必须列在 `add_library` 中。构建成功但运行时报 `symbol not found` 时，先核对头文件、链接库、ABI 和实际设备 API 版本是否来自同一套 SDK。

## 6. Node-API 使用要点

Node-API 是 ArkTS/JS 与 C/C++ Native 动态库之间的桥接层。HarmonyOS 的实现基于 Node.js Node-API 扩展，但不保证与 Node.js 的每个接口和行为完全相同。接口签名和起始 API 版本以仓库内的 [Node-API](../JsEtsAPIReference/topics/misc/Node-API.md) 及设备 SDK 头文件为准。

### 6.1 参数、返回值和异常

- `napi_get_cb_info` 前先把 `argc` 初始化为 `argv` 的容量，必要时先以 `argv == nullptr` 查询真实参数个数。
- 每次调用检查 `napi_status`。失败后不要继续使用未初始化的 `napi_value`。
- Native 回调需要返回 `undefined` 时，使用 `napi_get_undefined` 获取值，不要把 C++ 的 `nullptr` 当成 JS `null`。
- 输入类型不对时抛出 `TypeError`，底层资源失败时抛出 `Error`，错误信息要包含可定位的操作名。

### 6.2 Handle、引用和对象绑定

频繁创建临时 `napi_value` 时使用 `napi_open_handle_scope` 和 `napi_close_handle_scope` 缩短生命周期。需要跨回调保存 JS 对象时使用 `napi_ref`，并在生命周期结束时调用 `napi_delete_reference`。

`napi_wrap` 的 `result` 参数如果不为空，会产生需要主动管理的强引用。对应对象不再使用时调用 `napi_remove_wrap`，否则 Native 对象或 JS 对象可能泄漏。不要把 `napi_value`、`napi_env` 或 `napi_callback_info` 直接交给后台线程。

### 6.3 异步工作与数据传输

耗时计算放在 `napi_create_async_work` 或 Rust 工作线程中，完成回调回到 JS/ArkUI 所需线程后再更新 UI。跨线程只传递拥有明确生命周期的值类型、拷贝后的字节或受管理的引用。

大量值类型数据优先使用 `ArrayBuffer`，避免逐项操作 JS 数组产生额外运行时开销。`napi_create_external` 创建的 JS 对象只允许在创建它的线程传递和使用。

## 7. Rust 接入 ArkUI NDK

HarmonyOS 官方 ArkUI NDK 文档以 C/C++ 为示例，没有提供与 ArkUI Native 节点 API 对应的官方 Rust 高层绑定。Rust 可以通过稳定的 C ABI 复用 Native 层，但这属于 FFI 工程方案，需要自行维护绑定、链接和版本验证。

仓库提供了一个可复制的叠加模板 [ndk-rust-ui](../templates/ndk-rust-ui/README.md)。它把 `ContentSlot`、Node-API、C++ ArkUI shim、Rust `staticlib` 和 CMake 链接串成一条最小链路。模板是单实例示例，复制到实际工程后仍需合并模块级 `externalNativeOptions`、配置签名并按目标 ABI 构建。

### 7.1 推荐分层

```text
ArkTS
  └─ libentry.so / Node-API
       └─ C 或 C++ shim
            ├─ 持有 napi_env、NodeContent 和 ArkUI 节点句柄
            └─ 调用 ArkUI_NativeNodeAPI_1
                 └─ Rust staticlib 或 Rust 业务动态库
```

模板中的关键文件可以按以下顺序阅读：

1. `rust/src/lib.rs` 保存 Rust 侧的桥接句柄，并以 `extern "C"` 导出创建和销毁入口。
2. `entry/src/main/cpp/native_ui_ffi.h` 声明不透明的 C ABI，避免 Rust 直接依赖 ArkUI 结构体布局。
3. `entry/src/main/cpp/native_ui_ffi.cpp` 持有 `ArkUI_NodeContentHandle`、`ArkUI_NodeHandle` 和 `ArkUI_NativeNodeAPI_1`，负责创建、设置属性、卸载和销毁。
4. `entry/src/main/cpp/napi_init.cpp` 只负责把 ArkTS 的 `NodeContent` 转成 Native 句柄，再把状态码转换为 JS 异常。
5. `entry/src/main/cpp/CMakeLists.txt` 导入 Rust `staticlib`，并链接 `libace_napi.z.so` 与 `libace_ndk.z.so`。

模板用 `Mutex<Option<usize>>` 保存单个桥接句柄，避免跨 FFI 边界传递 Rust 引用。多实例应用应把该状态移入实例对象，并为每个 UIAbility 保存独立的 Native bridge。

让 C/C++ shim 持有 `napi_env`、`ArkUI_NodeContentHandle`、`ArkUI_NodeHandle` 和函数指针表。Rust 侧只接收稳定的 `extern "C"` 接口，例如：

```c
// native_ui_ffi.h
#include <stdint.h>

int32_t rust_ui_create(void* node_content);
int32_t rust_ui_destroy(void);
int32_t rust_ui_set_title(const uint8_t* utf8, uint32_t length);
```

Rust 导出函数使用与 C 完全一致的类型和调用约定：

```rust
use core::ffi::c_void;

#[unsafe(no_mangle)]
pub unsafe extern "C" fn rust_ui_create(node_content: *mut c_void) -> i32 {
    if node_content.is_null() {
        return -1;
    }
    // 只在这里调用由 C shim 暴露的受控接口。
    0
}
```

`node_content` 在这里只是示例中的不透明指针。Rust 不应解引用它，也不应自行释放由 C/C++ 创建的对象。真正的节点创建、挂载、事件注册和销毁由 shim 完成，再以整数状态码或 `#[repr(C)]` 结构返回结果。

### 7.2 ABI 与 Cargo

Rust 官方平台支持列表提供 `aarch64-unknown-linux-ohos`、`x86_64-unknown-linux-ohos` 等目标。使用前安装和检查目标：

```bash
rustup target add aarch64-unknown-linux-ohos
cargo build --target aarch64-unknown-linux-ohos --release
```

交叉链接器必须指向当前 HarmonyOS NDK 的 LLVM/Clang。目标三元组、API 级别、C 标准库、链接器参数和产物 ABI 需要与 `build-profile.json5` 的 `abiFilters` 一致。`cargo build` 成功不代表 HAP 能安装或运行，还要把产物通过 CMake/Hvigor 纳入签名和打包流程。

```toml
# Cargo.toml
[lib]
crate-type = ["staticlib"]
```

推荐先把 Rust 编译成 `staticlib`，由已有的 CMake Native 目标链接它。这样 `libentry.so` 仍由 Node-API 注册入口和 ArkUI shim 统一管理，ArkTS 不需要感知 Rust 的内部符号。

CMake 只需要导入与当前 ABI 对应的静态库。下面的路径是示意，实际工程应按构建变体和目标 ABI 生成：

```cmake
set(RUST_UI_LIB
    "${CMAKE_CURRENT_SOURCE_DIR}/rust/target/aarch64-unknown-linux-ohos/release/libnative_ui.a")

add_library(rust_ui STATIC IMPORTED GLOBAL)
set_target_properties(rust_ui PROPERTIES IMPORTED_LOCATION "${RUST_UI_LIB}")

target_link_libraries(entry PUBLIC
    rust_ui
    libace_napi.z.so
    libace_ndk.z.so
)
```

不要把一个 ABI 的 `.a` 文件复用到另一个 ABI。可以在 CMake 配置阶段检查 `RUST_UI_LIB` 是否存在，也可以由外层脚本先执行 Cargo，再调用 Hvigor。

### 7.3 FFI 边界的规则

- 只在 ABI 中使用 `repr(C)` 结构、固定宽度整数、指针、长度和显式状态码。
- 不跨边界传递 Rust `String`、`Vec<T>`、trait object、引用或 `Box<T>`。由同一侧分配和释放内存，或提供成对的 `create/free` 函数。
- UTF-8 字符串同时传递指针和长度，并在接收侧检查空指针、长度上限和编码。
- 让 ArkUI 句柄只在创建它的 Native 实例中流转。不要复制、序列化或在 Rust 侧猜测其布局。
- Rust 后台线程完成计算后，通过受控消息回到 UI 所在线程，再修改节点属性或节点树。
- 绑定生成器可以提高覆盖率，但每次升级 SDK 都要重新检查枚举、函数指针结构体、回调签名和 ABI。

Rust 的 `unsafe` 代码应集中在 FFI 适配层，业务层使用安全的句柄包装和错误类型。主机上的 `cargo test` 只能验证纯 Rust 逻辑，不能代替真机或模拟器上的 ArkUI 运行验证。

## 8. 构建、安装和运行验证

在应用工程根目录按当前项目的模块名执行：

```bash
ohpm install
hvigorw --mode module -p module=entry@default assembleHap
hdc list targets -v
hdc -t <target> install <path-to-hap>
aa start -a EntryAbility -b <bundle-name>
hdc -t <target> shell uitest dumpLayout -p /sdcard/window.xml -a
hdc -t <target> shell hilog -x
```

验证至少覆盖以下断言：

1. ArkTS 能成功 `import` Native 模块，且 `createNativeRoot` 可调用。
2. `ContentSlot` 页面出现 Native 根节点，根节点的属性和尺寸符合预期。
3. 点击或手势事件能到达 Native 回调，回调不会保存失效的事件指针。
4. 页面离开、重复进入和销毁流程不会出现重复挂载、Use-after-free 或泄漏。
5. Rust 版本在目标 ABI 上加载成功，错误码和日志可定位到 FFI 层或 ArkUI 层。

没有匹配的 DevEco、SDK、设备或签名配置时，记录缺失项并停止在对应验证层，不要把主机编译通过写成 UI 行为已验证。

## 9. 常见问题

| 现象 | 优先检查 |
| --- | --- |
| `Cannot find module 'libentry.so'` | `oh-package.json5` 的 `name`、`Index.d.ts`、`externalNativeOptions.path`、实际 `.so` 名称和 ABI。 |
| 页面只有 `ContentSlot` 空白 | 是否把同一个 `NodeContent` 传给 Native，是否成功调用 `OH_ArkUI_GetNodeContentFromNapiValue` 和 `OH_ArkUI_NodeContent_AddNode`。 |
| 创建节点后闪退 | 是否在主线程调用 UI API，是否重复销毁节点，是否保存了失效的 `ArkUI_NodeEvent` 指针。 |
| CMake 找不到 ArkUI 符号 | 是否链接 `libace_ndk.z.so`，头文件和库是否来自同一 SDK，目标 API 和 ABI 是否匹配。 |
| Rust 链接未定义符号 | 目标三元组、NDK linker、`staticlib`/`cdylib` 类型、`extern "C"` 名称和 CMake 链接顺序。 |
| 第二个页面覆盖第一个页面 | 是否把 Native 状态写成进程级单例，是否需要按 UIAbility 或页面实例保存句柄。 |
| 异步回调偶发崩溃 | 是否把 `napi_value`、Native 句柄或事件指针跨线程保存，是否缺少引用和主线程回调。 |

## 10. 离线 API 入口

- [Node-API](../JsEtsAPIReference/topics/misc/Node-API.md)：ArkTS/JS 与 Native 的桥接接口和支持版本。
- [native_node_napi.h](../JsEtsAPIReference/topics/misc/native_node_napi.h.md)：`NodeContent` 与 `ArkUI_NodeContentHandle` 的转换。
- [native_interface.h](../JsEtsAPIReference/topics/misc/native_interface.h.md)：获取 ArkUI Native 模块入口。
- [ArkUI_NativeNodeAPI_1](../JsEtsAPIReference/topics/misc/ArkUI_NativeNodeAPI_1.md)：节点创建、树操作、属性、事件和布局函数指针。
- [ArkUI_NativeModule](../JsEtsAPIReference/topics/misc/ArkUI_NativeModule.md)：Native UI、事件、手势、动画和弹窗模块索引。
- [native_node.h](../JsEtsAPIReference/topics/misc/native_node.h.md)：节点类型、属性类型、事件类型和句柄定义。
- [native_gesture.h](../JsEtsAPIReference/topics/misc/native_gesture.h.md)：Native 手势创建、绑定、回调和销毁。
- [native_animate.h](../JsEtsAPIReference/topics/misc/native_animate.h.md)：Native 动画接口和动画选项生命周期。
- [native_dialog.h](../JsEtsAPIReference/topics/misc/native_dialog.h.md)：Native 自定义弹窗内容对象接口。
- [native_interface_accessibility.h](../JsEtsAPIReference/topics/misc/native_interface_accessibility.h.md)：Native 无障碍接口。
- [ArkUI_NodeAdapter_](../JsEtsAPIReference/topics/misc/ArkUI_NodeAdapter_.md)：长列表节点适配器。
- [ArkUI_NodeCustomEvent](../JsEtsAPIReference/topics/misc/ArkUI_NodeCustomEvent.md)：自定义测算、布局和绘制事件。

## 11. 官方资料

- [NDK 开发导读](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/ndk-development-overview/)
- [基于 NDK 构建 UI 概述](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/ndk-build-ui-overview/)
- [接入 ArkTS 页面](https://developer.huawei.com/consumer/cn/doc/HarmonyOS-Guides/ndk-access-the-arkts-page/)
- [绑定基础输入事件](https://developer.huawei.com/consumer/cn/doc/HarmonyOS-guides/ndk-bind-input-events/)
- [绑定手势事件](https://developer.huawei.com/consumer/cn/doc/harmonyOS-guides/ndk-bind-gesture-events/)
- [使用动画开发指导](https://developer.huawei.com/consumer/cn/doc/HarmonyOS-Guides/ndk-use-animation-scene/)
- [构建弹窗](https://developer.huawei.com/consumer/cn/doc/harmonyOS-Guides/ndk-build-pop-up-window/)
- [构建自定义组件](https://developer.huawei.com/consumer/cn/doc/harmonyOS-Guides/ndk-build-custom-components/)
- [嵌入 ArkTS 组件](https://developer.huawei.com/consumer/cn/doc/harmonyOS-Guides/ndk-embed-arkts-components/)
- [多线程创建组件](https://developer.huawei.com/consumer/cn/doc/harmonyOS-Guides/ndk-build-on-multi-thread/)
- [Node-API](https://developer.huawei.com/consumer/cn/doc/doccenter-references/api/napi/)
- [Node-API 使用规范](https://developer.huawei.com/consumer/cn/doc/HarmonyOS-guides/napi-guidelines/)
- [C++ 配置与 externalNativeOptions](https://developer.huawei.com/consumer/cn/doc/harmonyos-Guides/ide-hvigor-cpp/)
- [Rust 平台支持：OpenHarmony](https://doc.rust-lang.org/stable/rustc/platform-support/openharmony.html)

issue #35 提供的旧入口 `https://developer.huawei.com/consumer/cn/doc/doccenter-capabilities/arkts-use-ndk` 已按当前文档中心的 NDK UI 页面整理到上述入口。在线页面、SDK 头文件和本地快照出现差异时，以目标工程的 SDK 实现和 API 版本为准。
