# EazyMake 1.5.1 — targets 与 CI 模式

1.5.1 是 1.5.0 之后的第一个补丁版本：把链接库键统一为 `[link].targets`（旧 `system_target` 兼容并弃用），并新增统一的 CI 模式（`off` / `normal` / `jsonl`）。公共 API 无破坏性变更。

### 重点

- **`[link].targets`**：新键；旧 `system_target` 仍可读取并输出一次弃用警告，2.0.0 移除；两者同时存在时 `targets` 优先。
- **CI 模式**：`EZMK_CI_MODE` 环境变量与 `[settings].ci_mode` 配置，取值 `off` / `normal` / `jsonl`（大小写不敏感），默认 `off`。
- **非交互语义**：`normal` / `jsonl` 下拒绝隐式确认、跳过编辑器、禁用 ANSI；显式 `-y` 仍可确认。
- **JSONL**：`jsonl` 模式下 ezmk 自身日志输出为单行 JSON（`level` / `message`，stderr），编译器/链接器诊断保持原文。
- **不新增 CLI 参数**：CI 模式只由环境变量/配置选择；当前 1.5.0 代码中没有可弃用的 `--ci`，本版也未新增 `--ci-mode`。

### 行为变更

- 使用 `[link].system_target` 的配置会收到一次弃用警告；请改为 `[link].targets`。
- CI `normal` / `jsonl` 下，需要人工确认的安装/覆盖路径会直接拒绝（`-y` 显式确认除外）；Lua 权限询问按非交互拒绝。
- 非法 `EZMK_CI_MODE` / `[settings].ci_mode` 值在启动期报错，而不是静默回退。

### 兼容性

- `[link].system_target` 在 1.5.x 仍可用；2.0.0 移除（见 `plans/2.0.x/REMOVALS.md` R-05）。
- 不设置 `ci_mode` / `EZMK_CI_MODE` 时行为与 1.5.0 完全一致。
- 配置/env/CLI 公共 API 无破坏性变更。

### 已知限制

- `jsonl` 只覆盖 ezmk 自身日志；外部编译器/链接器诊断仍是原文。
- CI 模式不改变 1.5.2 才引入的仓库信任等级；`-y` 仍不能越过 1.5.2 的 `no` 级信任。
- 当前 main 没有 `--ci` 参数；如果后续分支引入，需要按计划补弃用映射。

### 测试

- 全量 test-all（`EZMK_TEST_OFFLINE=1`）：**1246 用例 / 7972 断言 / 8 跳过 / 0 失败**；CI run `46117350370` 全绿（Ubuntu test-all / Windows unit / man / zsh）。
- `check_i18n`（429 键）、`check_man_sync`、`check_config_docs` 全绿。

**安装**：install.sh（Linux/macOS）、install.ps1（Windows）、winget install EazyMake.EazyMake、brew install 3667808244/eazymake/ezmk、publish/arch/PKGBUILD（Arch/MSYS2）。

**完整变更**：见 CHANGES.md 的 1.5.1 节；设计与执行计划见 plans/1.5.x/1.5.1.md。
