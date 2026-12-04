# Rust + ArkUI NDK overlay

这个目录是一个叠加到现有 HarmonyOS Stage `entry` 模块的 Rust UI 示例。它展示一条完整的桥接链路：

```text
ArkTS ContentSlot
  -> Node-API napi_init.cpp
  -> C++ ArkUI shim native_ui_ffi.cpp
  -> Rust staticlib rust/src/lib.rs
  -> C++ ArkUI_NativeNodeAPI_1
```

模板保持单实例，便于看清 ABI 和生命周期。生产应用应把 `NativeUiBridge` 和 Rust 状态放到 UIAbility 或页面实例中，加入多实例隔离、线程同步和错误日志。

## 复制方式

把 `entry/src/main/cpp`、`entry/src/main/ets/pages/Index.ets` 和 `rust/` 合并到已有 Stage 工程。然后把 `entry/build-profile.fragment.json5` 中的 `buildOption.externalNativeOptions` 合并到模块级 `entry/build-profile.json5`。

目录结构应接近：

```text
project/
├── entry/
│   ├── build-profile.json5
│   └── src/main/
│       ├── cpp/
│       ├── ets/pages/Index.ets
│       └── ...
└── rust/
    ├── Cargo.toml
    └── src/lib.rs
```

## 构建顺序

先确认 Rust 目标和 HarmonyOS NDK linker：

```bash
rustup target add aarch64-unknown-linux-ohos
cargo build --manifest-path rust/Cargo.toml \
  --target aarch64-unknown-linux-ohos --release
```

再在应用工程根目录构建 HAP：

```bash
ohpm install
hvigorw --mode module -p module=entry@default assembleHap
```

`entry/src/main/cpp/CMakeLists.txt` 默认读取 `rust/target/aarch64-unknown-linux-ohos/release/libnative_ui.a`。切换 ABI 时同时修改 Cargo target、CMake 静态库路径和 `abiFilters`。

## 运行验证

安装并启动应用后，页面上的 `Show Rust UI` 按钮会通过 `ContentSlot` 挂载 Rust 设置过背景色的 Native Column。点击隐藏按钮会执行 `RemoveNode`、`disposeNode` 和 Rust 资源释放。

至少检查以下内容：

- ArkTS 能导入 `libentry.so`。
- `ContentSlot` 能显示 Rust 触发创建的 Native 节点。
- 重复显示和隐藏不会重复挂载或重复释放。
- C ABI 状态码能把 Node-API、C++ shim 和 Rust 错误区分开。
- 在真机或模拟器上按目标 ABI 验证 HAP 加载，主机上的 `cargo test` 不替代这一步。

这个 overlay 没有签名材料、SDK 路径和完整工程级 build-profile，不能脱离应用工程直接打包。
