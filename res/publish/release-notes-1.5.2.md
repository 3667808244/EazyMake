# EazyMake 1.5.2 — 仓库信任等级

1.5.2 是 1.5.1 之后的补丁版本：为每个包仓库增加**信任等级**，让自动安装成为仓库属性。默认 `normal`：带 index sha256 的 zip/tar.gz/tgz 自动安装，其他逐包确认；`no` 逐包确认（`-y` 不越过）；`full` 全部自动。CI 模式下本应询问的路径改为拒绝（fail-closed）。

### 重点

- **仓库信任**：`RepoEntry.trust_level`（`no` / `normal` / `full`，默认 `normal`），存于 `list.json`；旧 `list.toml` 兼容，缺字段按 `normal`。
- **CLI**：`ezmk repo add --trust_level=no|normal|full`；`repo list` 显示等级，`repo info` 显示 `Trust level`；`repo update` 保留等级。
- **安装矩阵**：`no` 逐包询问（显式 `-y` 也不越过）；`normal` 仅自动安装带 sha256 的 zip/tar.gz/tgz；`full` 全部自动。显式安装与传递依赖 auto-install 同规则。
- **CI 集成**：复用 1.5.1 的 `off` / `normal` / `jsonl`；CI 下本应询问的路径 fatal 拒绝，`jsonl` 只改变日志格式。
- **边界**：本地归档/目录、URL 直装不套用仓库等级，沿用现有确认/`-y` 语义。

### 行为变更

- 现有仓库没有 `trust_level` → 按 `normal`：带 sha256 的 zip/tar.gz 包由逐次确认变为自动安装。需要逐包确认的第三方仓库请显式 `--trust_level no`。
- `list.json` 中的未知 `trust_level` 值会 fail-fast（不静默降级）；旧 TOML 中的未知值 warning 后按 normal。
- 当前没有改等级的命令：`repo remove` + `repo add --trust_level` 重新登记。

### 已知限制

- 信任等级只约束 repo 来源的安装；本地/URL 安装仍按原有确认流程。
- 并发安装锁（C-06）仍延后 1.5.x；本版不引入进程间锁。
- 非 CI 且 `no` 等级时需要人工确认；无人值守环境请使用 CI 模式并配置为 `full` 或显式允许的仓库。

### 测试

- 全量 test-all（`EZMK_TEST_OFFLINE=1`）：**1252 用例 / 8027 断言 / 8 跳过 / 0 失败**；CI run `46253268373`（Ubuntu test-all / Windows unit / man / zsh）。
- `check_i18n`（432 键）、`check_man_sync`、`check_config_docs` 全绿。

**安装**：install.sh（Linux/macOS）、install.ps1（Windows）、winget install EazyMake.EazyMake、brew install 3667808244/eazymake/ezmk、publish/arch/PKGBUILD（Arch/MSYS2）。

**完整变更**：见 CHANGES.md 的 1.5.2 节；设计与执行计划见 plans/1.5.x/1.5.2.md。
