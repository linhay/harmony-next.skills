# 项目偏好规则

## PREF-NDK-DOC-COHERENCE

适用于 ArkUI Native、Node-API、HarmonyOS NDK 和 Rust FFI 的文档、示例模板、索引以及 skill 路由。

规则如下。

1. 先以 Huawei 官方页面和仓库内对应 API 参考为依据，区分 API 版本、设备 SDK 和在线文档差异。
2. Rust 示例通过 C/C++ shim 维护 `napi_env`、`NodeContent`、ArkUI 节点句柄和函数指针表。跨边界只使用稳定的 C ABI，不让 Rust 猜测 ArkUI 结构体布局或释放 Native 资源。
3. 涉及线程的说明必须区分 API 21 及以下的 UI 线程路径与 API 22 起的 `ARKUI_MULTI_THREAD_NATIVE_NODE` 路径，并写清 Free/Attached 节点和 `PostUITask` 回切边界。
4. 声称可复制的 Rust UI 示例必须同时提供 ArkTS 挂载入口、Node-API 入口、C++ shim、Cargo `staticlib`、CMake 链接和销毁路径。
5. 文档新增或移动后同步检查 `SKILL.md`、`KITS.md`、`TASK_MAP.md`、`INDEX.md`、README 能力入口和 smoke 验证入口。只在相关入口发生变化时更新它们。

核对：目标指南、对应模板文件、`references/INDEX.md`、skill 路由和 NDK smoke case 是否指向同一套入口，示例中的句柄、线程和销毁规则是否一致。

## PREF-DOC-EVIDENCE

适用于提交 NDK 文档、模板、索引或关闭相关 GitHub issue 前的收口。

规则如下。

1. 候选差异只包含本次文档或模板任务的文件，工作区必须干净后再推送。
2. 运行 `python3 harmony-next/scripts/check_packaging_docs.py`、`python3 harmony-next/scripts/reference_compat.py check` 和 `python3 -m unittest discover -s harmony-next/tests -p 'test_*.py'`。
3. 对模板执行对应语言的静态检查。Rust overlay 至少运行 `rustfmt --check` 和 host `cargo check`，目标 ABI 的交叉编译和 HAP/设备运行没有环境时要明确记录为未验证。
4. 关闭 issue 前回读远端提交、分支、留言和 issue 状态，交付中写清提交 ID、验证范围和未验证项。

核对：候选提交、命令退出状态、远端 commit、issue comment 和 issue 状态是否都能回读，运行时缺口是否明确标记。
