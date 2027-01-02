# 1.99.x — 2.0.0 预览系列

> **1.99.0（2.0.0-preview）** 是 2.0.0 的预览版本，集中做一批允许破坏兼容性的结构整理，为 2.0.0 正式版铺路。**状态：🚧 进行中（2026-12-24 立项；dev.1、dev.2、dev.3 ✅ 已完成，dev.4~dev.9 待执行；pre.1 已立项，未启动）**；总体设计见 [1.99.0.md](1.99.0.md)，总索引见 [plans/README.md](../README.md)。基线为 1.5.6（tag `v1.5.6`；全量 1282/8807 / 8 跳过 / 0 失败）。
>
> **硬约束（不可变更）**：本版 **全程锁定 ISO C++17**（`-std=c++17`），不升级到 C++20/C++23，禁用 C++20+ 语法、标准库设施与编译器扩展；所有子版本与提交均受约束。pre.1（文档全量审计）已立项但按用户指示暂不启动，待 dev.1~dev.9 完成后执行。

> **计划重排（2026-12-25）**：原 dev.2 拆分为 dev.2「配置模型与实验性开关」和 dev.3「默认模板与默认创建」；vcpkg 兼容性与依赖提示独立为 dev.6；原 dev.3/4/5/6 依次顺延为 dev.4/5/7/8。
>
> **计划调整（2026-12-26）**：新增 dev.2「目录、命名与格式整理」（总体设计 §17）；原 dev.2~dev.8 依次顺延为 dev.3~dev.9。
>
> **计划补充（2026-12-27）**：dev.4 增加 `project new --in-cwd`（总体设计 §18）：以当前工作目录为项目根；与默认创建的文件冲突时报错，非冲突已有文件仅警告。
>
> **计划补充（2026-12-30）**：dev.3 调整 `[settings]` 默认值（§10.5）；dev.8 增加 §19 代码质量整理（移除 `CliArgs` 巨型结构体、注释精简）；新增 [1.99.0-pre.1](1.99.0-pre.1.md) 文档全量审计（§20），待 dev.1~dev.9 完成后启动。

## 版本规划

| 子版本 | 主题 | 关键交付 | 依赖 | 状态 |
|--------|------|----------|------|------|
| [1.99.0-dev.1](1.99.0-dev.1.md) | 命名空间、入口函数与源码布局 | `ezmk::defines/common/project/project::exporter/pkg/config/lua_rt` 等；组入口与 `cmd_*`；文件归位 | 1.5.6 | ✅ 已完成 |
| [1.99.0-dev.2](1.99.0-dev.2.md) | 目录、命名与格式整理 | `docs/`、`man/`、`plans/`、`tutorial/` 整合；资源入 `res/`；文件/符号命名、clang-format 全量格式化；`.dsh`/`.vscode` 清理；`CHANGES.md` 清理 | dev.1 | ✅ 已完成（2026-12-26） |
| [1.99.0-dev.3](1.99.0-dev.3.md) | 配置模型、实验性开关与默认值 | `extra_lang_dir`、`custom_files`；`[future]` 节（未知项只 warning）；`auto_update_compile_command`；`compiler_output` / `linker_output` = `warning`，`gen_agent_md` / `gen_agent_skills` / `auto_update_compile_command` = `true` | dev.1 | ✅ 已完成（2027-01-02） |
| [1.99.0-dev.4](1.99.0-dev.4.md) | 默认模板与默认创建 | `[project].src_dirs`、`targets`、`link.profile.*`、`[test]` 默认框架 `ezmk`；`.gitignore`、`lib/`、`README.md` 一级标题；`project new --in-cwd`（冲突报错、非冲突警告） | dev.1、dev.3 | 📝 待执行 |
| [1.99.0-dev.5](1.99.0-dev.5.md) | `project export` 命令组与 `build-script` | 导出子命令组；`-f posix|pwsh|win`；`win`→`.bat`、`pwsh`→`.ps1`；与 `build-package` 共用生成器 | dev.1 | 📝 待执行 |
| [1.99.0-dev.6](1.99.0-dev.6.md) | CMake 互操作增强（仅 P0） | 导出字段覆盖表；导入 P0 声明式写法（受 `[future].cmake_import` 开关控制）；负向提示；往返/离线夹具 | dev.5、dev.1、dev.3 | 📝 待执行 |
| [1.99.0-dev.7](1.99.0-dev.7.md) | vcpkg 包兼容性与依赖提示 | `[future].vcpkg`；`@vcpkg:<pkg>`（lib/want）自动 `vcpkg install`；`pkg install` 非 utils warning | dev.3 | 📝 待执行 |
| [1.99.0-dev.8](1.99.0-dev.8.md) | 依赖检查、代码质量、清理与 `example` 弃用 | vendor 更新检查；§19 移除 `CliArgs` 并整理注释；清理无引用旧实现；`example` 标为弃用并警告 | dev.1~dev.7 | 📝 待执行 |
| [1.99.0-dev.9](1.99.0-dev.9.md) | 文档、i18n 与 dev 收口 | 文档/man/i18n/CHANGES；全量回归与索引；dev 收口 | dev.1~dev.8 | 📝 待执行 |
| [1.99.0-pre.1](1.99.0-pre.1.md) | 文档全量审计与表述整理 | 审计 `docs/**`、`README.md`、`README_ZH.md`；错误/过时表述与宣传语 | dev.1~dev.9 | 📝 已立项（未启动） |

> **进展（2026-12-26）**：dev.1 ✅ 已完成（本地全量 1282 用例 / 8819 断言 / 6 跳过 / 0 失败；全新检出构建目录修复后 [CI run 51910008533](https://github.com/3667808244/EazyMake/actions/runs/51910008533) 全绿）；dev.2 ✅ 已完成（本地全量 1282 用例 / 8819 断言 / 6 跳过 / 0 失败；[CI run 51953091770](https://github.com/3667808244/EazyMake/actions/runs/51953091770) 全绿，含 man 页连字符转义修复 `70aafa2`）；dev.3 ✅ 已完成（2027-01-02，本地全量 1294 用例 / 9013 断言 / 6 跳过 / 0 失败）；dev.4~dev.9 尚未开始，pre.1 已立项、暂不启动。

## 依赖关系

- 结构基础：dev.1 → dev.2
- 配置与模板：dev.3 → dev.4
- 导出/互操作：dev.5 → dev.6（dev.6 还需 dev.3 的 `[future]` 框架）
- vcpkg：dev.3 → dev.7
- 收口：dev.1~dev.7 → dev.8 → dev.9 → pre.1（已立项，待 dev 完成后按用户指示执行）
- 文档审计：pre.1 负责 `docs/**`、`README.md`、`README_ZH.md` 的全量审计，依赖 dev.1~dev.9。

- 依赖顺序是执行建议：dev.1 的命名空间/入口/源码布局是后续实现的共同基础。
- dev.2 统一目录、命名与格式；后续 dev 的文档/资源路径以本版的新目录为准。
- dev.8 在主要功能与互操作收口后集中清理并完成 §19 代码质量整理，避免边改边清。
- dev.9 只做 dev 阶段的文档、检查、索引和收口；**不执行 pre.1 的全量文档审计**，也不代表正式发布。
