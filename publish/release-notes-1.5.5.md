# EazyMake 1.5.5 — ezmk config 命令组

1.5.5 在 1.5.4 审计版本之后新增 `ezmk config` 命令组，为用户级与全局级 `config.toml` 提供统一的查看、编辑与重置入口。本版只操作用户/全局配置，不修改项目级 `ezmk.toml`，也不改变安装钩子原有的编辑器行为。

### 新增

- **`ezmk config show [--user|--global]`**：输出内置默认 < 全局 < 用户合并后的全部 `[settings]` / `[base_dir]` 有效值，按声明顺序生成稳定、可读回的纯 TOML；`--global` 只显示内置与全局层；不读项目配置，不应用 CLI/环境覆盖，不创建用户模板。
- **`ezmk config edit [--user|--global] [--editor=<command>]`**：目标文件缺失时创建全注释模板；按 `--editor` > `$EZMK_EDITOR` > Linux `$VISUAL` > `$EDITOR` > `[settings].editor` > 平台候选的顺序解析编辑器，等待退出并传播退出码；CI 模式不解析编辑器、不建文件、不启动进程。
- **`ezmk config reset [--user|--global] [--no_backup]`**：默认先生成同目录的 UTC 时间戳备份（重名不覆盖），再重置；用户级重建 0600 全注释模板，全局级只删除并提示；支持缺失路径与 `--no_backup`。
- `--user`（默认）与 `--global` 互斥；`--editor` 仅用于 `edit`，`--no_backup` 仅用于 `reset`；新增 `EZMK_EDITOR` 环境变量。

### 兼容性

- 纯增量：既有命令、配置字段与公共 API 无破坏性变更；新增 config 命令及对应路径、有效配置序列化和编辑器辅助函数。
- config 命令组只管理标准用户/全局配置文件，不接受 `--config` / `--no-config`，不会读取或修改项目配置、已安装包、仓库或缓存。
- `--editor` 是单个命令名或可执行文件路径，不拆分附加参数，也不经过 shell 拼接；Windows 支持 `.exe` / `.cmd` / `.bat` 及应用执行别名，并忽略 `VISUAL` / `EDITOR`。

### 验证

- 本地全量离线 test-all（`EZMK_TEST_OFFLINE=1`）：**1277 用例 / 1269 通过 / 8 跳过 / 0 失败；8489 条断言全部通过**（基线 1.5.4：1264 / 8087）。
- CI run `50630019535` 与最终回填提交的 CI run `50631222041`：Ubuntu（g++）test-all、Windows（MSYS2 g++）test、man pages、zsh completions 四个 job 全部 success。
- `check_i18n.py`（453 键）、`check_man_sync.py`、`check_config_docs.py`、`check_docs_sync.sh` 均通过。

### 已知限制

- 仅管理用户级/全局级 `config.toml`；不提供项目 `ezmk.toml` 的 show/edit/reset。
- `config show` 只展示文件层合并结果，不包含项目配置、CLI 或环境变量的运行时覆盖。
- CI 模式下 `config edit` 有意为 no-op，避免无交互任务启动编辑器。

**安装**：install.sh（Linux/macOS）、install.ps1（Windows）、`winget install EazyMake.EazyMake`、`brew install 3667808244/eazymake/ezmk`、`publish/arch/PKGBUILD`（Arch/MSYS2）。

**完整变更**：见 CHANGES.md 的 1.5.5 节；设计与执行计划见 plans/1.5.x/1.5.5.md。
