# 1.99.x — 2.0.0 预览系列

> **1.99.0（2.0.0-preview）** 是 2.0.0 的预览版本，集中做一批允许破坏兼容性的结构整理，为 2.0.0 正式版铺路。**状态：📝 已立项（2026-12-24；dev 计划已拆分，pre 暂不启动）**；总体设计见 [1.99.0.md](1.99.0.md)，总索引见 [plans/README.md](../README.md)。基线为 1.5.6（tag `v1.5.6`；全量 1282/8807 / 8 跳过 / 0 失败）。
>
> **硬约束（不可变更）**：本版 **全程锁定 ISO C++17**（`-std=c++17`），不升级到 C++20/C++23，禁用 C++20+ 语法、标准库设施与编译器扩展；所有子版本与提交均受约束。pre（发布前收口）按用户 2026-12-24 指示暂时不写。

> **计划重排（2026-12-25）**：原 dev.2 拆分为 dev.2「配置模型与实验性开关」和 dev.3「默认模板与默认创建」；vcpkg 兼容性与依赖提示独立为 dev.6；原 dev.3/4/5/6 依次顺延为 dev.4/5/7/8。

## 版本规划

| 子版本 | 主题 | 关键交付 | 依赖 | 状态 |
|--------|------|----------|------|------|
| [1.99.0-dev.1](1.99.0-dev.1.md) | 命名空间、入口函数与源码布局 | `ezmk::defines/common/project/project::export/pkg/config/lua_rt`；组入口与 `cmd_*`；文件归位 | 1.5.6 | 📝 待执行 |
| [1.99.0-dev.2](1.99.0-dev.2.md) | 配置模型与实验性开关 | `extra_lang_dir`、`custom_files`；`[future]` 节（未知项只 warning）；`[settings].auto_update_compile_command` | dev.1 | 📝 待执行 |
| [1.99.0-dev.3](1.99.0-dev.3.md) | 默认模板与默认创建 | `[project].src_dirs`、`targets`、`link.profile.*`、`[test]` 默认框架 `ezmk`；`.gitignore`、`lib/`、`README.md` 一级标题 | dev.1、dev.2 | 📝 待执行 |
| [1.99.0-dev.4](1.99.0-dev.4.md) | `project export` 命令组与 `build-script` | 导出子命令组；`-f posix|pwsh|win`；`win`→`.bat`、`pwsh`→`.ps1`；与 `build-package` 共用生成器 | dev.1 | 📝 待执行 |
| [1.99.0-dev.5](1.99.0-dev.5.md) | CMake 互操作增强（仅 P0） | 导出字段覆盖表；导入 P0 声明式写法（受 `[future].cmake_import` 开关控制）；负向提示；往返/离线夹具 | dev.4、dev.2 | 📝 待执行 |
| [1.99.0-dev.6](1.99.0-dev.6.md) | vcpkg 包兼容性与依赖提示 | `[future].vcpkg`；`@vcpkg:<pkg>`（lib/want）自动 `vcpkg install`；`pkg install` 非 utils warning | dev.2 | 📝 待执行 |
| [1.99.0-dev.7](1.99.0-dev.7.md) | 依赖检查、清理与 `example` 弃用 | vendor 更新检查；清理无引用旧实现；`example` 标为弃用并警告 | dev.1~dev.6 | 📝 待执行 |
| [1.99.0-dev.8](1.99.0-dev.8.md) | 文档、i18n 与 dev 收口 | 文档/man/i18n/CHANGES；全量回归与索引；dev 收口 | dev.1~dev.7 | 📝 待执行 |

## 依赖关系

- 基础：dev.1 → dev.2 → dev.3
- 导出/互操作：dev.1 → dev.4 → dev.5（还需 dev.2 的 `[future]` 框架）
- vcpkg：dev.2 → dev.6
- 收口：dev.1~dev.6 → dev.7 → dev.8 → pre（暂不启动，待后续用户指示）

- 依赖顺序是执行建议：dev.1 的命名空间/入口/源码布局是后续实现的共同基础。
- dev.2 只做配置模型与实验性开关；默认模板与默认创建由 dev.3 独立完成；vcpkg 及依赖提示归 dev.6。
- dev.7 在主要功能与互操作收口后集中清理，避免边改边清。
- dev.8 只做文档、检查、索引和 dev 收口；**不创建 pre 计划**，也不代表正式发布。
