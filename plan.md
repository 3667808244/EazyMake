# EazyMake 1.99.0-dev.3 执行计划

> **状态：✅ 已完成（2027-01-02）** —— 1.99.0（2.0.0-preview）的第 3 个 dev 子版本：配置模型、实验性开关与默认值。详细设计见 [plans/1.99.x/1.99.0-dev.3.md](docs/plans/1.99.x/1.99.0-dev.3.md)，总体设计见 [plans/1.99.x/1.99.0.md](docs/plans/1.99.x/1.99.0.md)，系列索引见 [plans/1.99.x/README.md](docs/plans/1.99.x/README.md)。
>
> **基线**：dev.1/dev.2 已收口（2026-12-26；本地全量 1282 用例 / 8819 断言 / 6 跳过 / 0 失败）。
>
> **硬约束**：宿主构建标准全程锁定 **ISO C++17**（`-std=c++17`），不得使用 C++20+ 语法/标准库设施/编译器扩展；不改业务语义；`src/vendor/`、`include/vendor/` 不动；不自动改写既有项目文件/用户配置；不涉及 C++ 标准；pre 暂不启动。

## 1 目标

| # | 目标 | 优先级 |
|---|------|--------|
| D3-01 | 新增 `extra_lang_dir`（字符串路径，默认空）与 `custom_files`（`str` 目录路径，默认空） | P0 |
| D3-02 | 全局/用户 `config.toml` 新增 `[future]` 节：实验性开关默认关闭；未知项只 warning 不报错 | P0 |
| D3-03 | `[settings].auto_update_compile_command`（bool，默认 `true`）：构建成功后自动重新生成 `compile_commands.json` | P0 |
| D3-04 | 配置解析/合并/默认值/非法输入测试；文档、i18n 与配置说明同步 | P0 |
| D3-05 | 调整默认值：`compiler_output = "warning"`、`linker_output = "warning"`、`gen_agent_md = true`、`gen_agent_skills = true`、`auto_update_compile_command = true`；代码默认、模板注释、文档与测试同步 | P0 |

## 2 执行阶段

### 阶段一：配置字段（P0）
- [x] `extra_lang_dir` / `custom_files` 配置 schema、默认值、类型校验与访问器
- [x] `extra_lang_dir` 平铺加载（不递归）、同名自定义语言优先、加载失败回退内置并警告
- [x] `custom_files`（`str` 目录）：创建时复制目录到新项目根；拒绝与内置创建文件同路径的条目
- [x] 单测：默认值/非法路径/同名语言覆盖优先/加载失败回退/`custom_files` 冲突报错
- [x] 更新 `SettingsConfig` 默认值并同步默认模板注释：`compiler_output` / `linker_output` 为 `warning`，`gen_agent_md` / `gen_agent_skills` / `auto_update_compile_command` 为 `true`

### 阶段二：future 框架与自动刷新 compile_commands（P0）
- [x] 解析全局/用户 `config.toml` 的 `[future]` 节：未知键只 warning 并忽略；已知开关登记
- [x] `[settings].auto_update_compile_command` 解析（默认 true）并接入构建成功后自动生成
- [x] 验证默认 true 自动生成、显式 false 不生成；`[compile].compile_commands` / `--compile-commands` 既有行为不变
- [x] 单测：`[future]` 未知键 warning；`auto_update_compile_command` 布尔解析

### 阶段三：文档与回归（P0）
- [x] 更新相关帮助/文档/man 与 i18n：新字段、默认值、`[future]` 与 `[settings]` 说明
- [x] 全量 `bash build.sh test-all` 零失败并记录基线；索引/状态回填（2027-01-02：1294 用例 / 9013 断言 / 6 跳过 / 0 失败）
- [x] 提交 dev.3 成果

## 3 验收

- `extra_lang_dir` 平铺语言文件读取正常，同名自定义语言优先，加载失败回退内置并有 warning；`custom_files` 为 `str` 目录，创建时复制到新项目根目录，与内置创建文件冲突时报错。
- 全局/用户 `config.toml` 可解析 `[future]`：未知键只 warning 不报错；`[future]` 仅存在于全局/用户配置，不改变项目级 `ezmk.toml` 的严格校验。
- `[settings].auto_update_compile_command` 默认 `true`：未设置时构建成功后自动更新 `compile_commands.json`（与 `ezmk project cc` 一致）；显式 `false` 不生成；`[compile].compile_commands` / `--compile-commands` 不变。
- §3.5 的五项默认值在代码、配置文档和测试中一致；显式配置可覆盖，旧项目配置文件不会被自动改写。
- 全量测试零回归。

## 4 执行决策与边界

- 先配置字段与默认值，再 `[future]` 框架与构建后自动刷新，最后文档与全量回归。
- `[future]` 只存在于全局/用户 `config.toml`（与 `[settings]` 同级）；项目级 `ezmk.toml` 不新增该节、严格校验不变。
- 已知开关：`cmake_import`（bool，默认 `false`；dev.6）、`vcpkg` / `vcpkg_root` / `vcpkg_triplet`（dev.7）。
- 显式写入配置的值仍按原有优先级覆盖默认值；不为已有配置自动补键或重写文件。
- `src/vendor/`、`include/vendor/` 为第三方代码：不动；C++ 标准保持 ISO C++17。
