# 更新日志

<a name="api-stability"></a>

## API 稳定性

自 v1.1.0 起，以下公共 API **永久稳定**：

**命令：** `build`、`run`、`clean`、`watch`、`install`、`test`、`pack`（顶层）及其 `project <action>` 等价形式；`pkg install/remove/search/info/list/update`；`repo add/remove/update/list/info`。

**配置：** `ezmk.toml` 中的 `[project]`、`[compile]`、`[link]`、`[depends]`、`[test]`、`[install]` 核心字段。

**v1.3.0 扩展（1.3.0-pre.1）：**

- **命令：** `workspace list/build/test/clean`（`build`/`test`/`clean` 支持 `-w` / `--workspace` 重定向；`--member` 含依赖闭包；`--stop-on-error`；`-j` / `--jobs`）。
- **配置：** `ezmk-workspace.toml`（`[workspace]` 的 `name`/`members`、`[workspace.options]` 的 `default_jobs`/`stop_on_error`）；成员 `ezmk.toml` 中 `[depends]` 的 `workspace` 字段。
- **环境：** `EZMK_LANG` 变体标签——BCP 47 归一化（`zh_CN`/`zh-CN`/`zh_CN.UTF-8` → 规范形式）与「变体 → 基础语言 → 英文」回退链。

**v1.4.0 扩展（1.4.0-pre.1）：**

- **命令：** `project export vscode`（`--overwrite` / `--profile`）——生成 `.vscode/` 调试三件套（launch/tasks/settings），按平台选择调试器；`watch --run -- <args>` 参数透传；`workspace watch`（`watch` 的 `-w` 重定向——`ezmk watch -w` ≡ `ezmk workspace watch`；`--member`、`--stop-on-error`、`-j`、`--run` 转发给可执行成员；`ww` 简写）；`workspace scan`（`[<dir>]`、`--dry-run`、`-y`；`ws` 简写）——扫描目录树中的 ezmk 项目并创建 / 合并更新 `ezmk-workspace.toml`；`pack --format tgz` 别名（大小写不敏感，等价 `tar.gz`）。
- **配置：** `[pkg] strict_std_check`（默认 `false`；`true` 时把 1.3.1 的标准兼容检查从警告升级为硬失败）。
- **行为语义：** 源码包编译协商——源码包以 `max(pkg_min, consumer_min)` 重编，受工具链能力表（`max_supported_std`）与包声明区间的上界约束；`project import` 把 CMake 的 `CXX_STANDARD` / `C_STANDARD` 保留为区间语言（`">=CPP<N>"` / `">=C<N>"`）；`pkg install` 对本地归档做 sha256 边车自动校验（显式 `--sha256` / 索引哈希优先；URL 安装不信任边车）。

**v1.5.0 扩展（1.5.0-pre.1）：**

- **配置：** 全局级 / 用户级 `config.toml` 的 `[base_dir]`（`installed_packages` / `repo_cache` / `examples` / `logs`）与 `[settings]`（语言、颜色、日志、编译器/连接器输出策略、工具链路径、缓存/网络/安装前缀、project-new 默认、build 目录/并行度、测试/watch/pack/包默认、git/editor、auto_pack、`gen_agent_skills`）；首次无配置运行时自动生成全注释用户模板；项目级覆盖 `[project].build_dir` / `output_name`、`[compile].jobs`、`[test].timeout` / `report_dir`、`[watch]`、`[pack]`、`[pkg].auto_install`、`[workspace.options].scan_skip`。
- **CLI：** `--config <file>` / `--no-config` / `--lang <tag>`；`--color` 的 `on` / `off` / `16colors` / `256colors` / `truecolor` 别名。
- **环境：** `EZMK_GLOBAL_CONFIG_DIR` / `EZMK_USER_CONFIG_DIR` / `XDG_CONFIG_HOME` 的配置目录解析。
- **行为语义（1.5.0）：** `[project].name` 必填（缺失解析期报错）；三平台递归 watch；TOML 类型错误 fail-fast；`[settings].linker` 对 GCC/Clang 构建与测试链接生效。

**v1.5.5 扩展：**

- **命令：** `config show [--user|--global]`、`config edit [--user|--global] [--editor=<command>]`、`config reset [--user|--global] [--no_backup]`。
- **环境：** `EZMK_EDITOR`（config 命令的编辑器优先级之一；Windows 忽略 `VISUAL`/`EDITOR`）。

**v1.5.2 扩展：**

- **仓库：** 注册表新增可选 `trust_level`（`no` / `normal` / `full`，默认 `normal`）；`repo add --trust_level` 设置。
- **安装：** 按仓库等级自动安装/确认/拒绝；CI 模式 fail-closed；`-y` 不越过 `no`。

**v1.5.1 扩展：**

- **配置：** `[link].targets`（系统库；旧 `system_target` 兼容并警告，2.0.0 移除）；`[settings].ci_mode`（`off` / `normal` / `jsonl`，大小写不敏感）。
- **环境：** `EZMK_CI_MODE`，覆盖 `[settings].ci_mode`；未设置时回退配置。
- **行为：** `normal` 拒绝隐式确认（显式 `-y` 仍确认）；`jsonl` 额外把 ezmk 自身日志输出为单行 JSON（`level` / `message`）。不新增 CLI 参数。

破坏性变更仅在 `2.0.0` 引入，且至少提前一个次版本（`1.x.0`）给出弃用警告。

## 1.99.0-dev.1 (2026-12-26) — 命名空间、入口函数与源码布局

> **状态：✅ 已完成（开发版本，未发布；2026-12-26；本地全量 1282 用例 / 8819 断言 / 6 跳过 / 0 失败）** —— 1.99.0（2.0.0-preview）的首个 dev，纯结构整理，版本号仍为 1.5.6，宿主标准仍为 ISO C++17，CLI 行为不变。详见 [设计](docs/plans/1.99.x/1.99.0-dev.1.md) 与 [逐文件映射清单](docs/plans/1.99.x/1.99.0-dev.1-mapping.md)。

### 破坏性变更（公共源码 API）

自有源码、公共头与测试统一到 `ezmk` 根命名空间下的职责子命名空间：

| 旧命名空间 | 新命名空间 |
|------------|------------|
| `ezmk::util`（util / file_watcher / thread_pool / version）、`ezmk::crypto` | `ezmk::common` |
| `ezmk::i18n` | `ezmk::common::i18n` |
| `ezmk::cli` | `ezmk::common::cli` |
| `ezmk::build` / `cache` / `toolchain` / `compile_db` / `lockfile` | `ezmk::common::build` |
| `ezmk::skills` | `ezmk::common::skills` |
| `ezmk::import` | `ezmk::project` |
| `ezmk::export_gen` | `ezmk::project::exporter`（C++ 的 `export` 是关键字，目录仍为 `project/export/`） |
| `ezmk::workspace_build` | `ezmk::workspace` |
| `ezmk::lua` | `ezmk::lua_rt` |
| `ezmk::fatal_error` | `ezmk::defines::fatal_error` |
| `ezmk::config::VersionConstraint`、`ezmk::config::LanguageInfo` | `ezmk::defines::VersionConstraint`、`ezmk::defines::LanguageInfo` |

- 新增 `include/ezmk/defines.hpp`（`ezmk::defines`）；不保留旧命名空间别名或 `using` 兼容层。
- `include/ezmk/<module>.hpp` 按归属迁入 `include/ezmk/common`、`project`、`pkg`、`config`、`lua_rt`、`workspace`、`repo`、`example` 等对应目录（如 `ezmk/build.hpp` → `ezmk/common/build/build.hpp`）；`i18n-keys.def`、`logo.gen.h`、`version.hpp`、`test-assert.h` 保留原位。

### 入口与源码布局

- 入口分为根 `main` → `ezmk::<group>::main` → `ezmk::<group>::cmd_*`；顶层 `help` / `version` / `utils` 使用 `ezmk::cmd_help` / `cmd_version` / `cmd_utils`。各组声明位于新 `include/ezmk/<group>/commands.hpp`，顶层声明在 `include/ezmk/commands.hpp`。
- 原 `main.cpp` 的命令业务体、组级 helper 和配置专用 helper 搬到各组 `src/<group>/commands.cpp`；`generate_compile_db_entry` 下沉 `ezmk::common::build`。根入口只保留启动初始化、清理与第一层分派。
- 源码按 `src/common/{i18n,cli,build,skills}`、`src/project/export`、`src/pkg`、`src/config`、`src/lua_rt`、`src/workspace`、`src/repo`、`src/example` 归位；同步 `build.sh` 的递归源文件收集、生成文件/stale 检查、`scripts/embed_*.py`、`check-config-docs.py`、`check-man-sync.py`、测试 include 与活动文档路径。`CXXFLAGS` 默认 `-std=c++17` 未改，`src/vendor/` 不动。

### 验证

- `bash build.sh` 成功（`build/ezmk`、`build/ezmk-lua`）。
- `bash build.sh test`：1145 用例（1141 通过 / 4 跳过）、7906 断言全部通过；`bash build.sh test-all`：1282 用例（1276 通过 / 6 跳过）、8819 断言全部通过，与开工前本地实测一致（发布的 1.5.6 记录为 1282/8807 / 8 跳过）。
- `scripts/check-i18n.py`（472 键）、`scripts/check-man-sync.py`、`scripts/check-config-docs.py` 通过。代码提交 `dcdd6a5`；`2ed4cdf` 修复全新 checkout 的生成目录创建。
- GitHub Actions [CI run 51910008533](https://github.com/3667808244/EazyMake/actions/runs/51910008533) 全绿：Ubuntu test-all 1282 用例（1276 通过 / 6 跳过）/ 8830 断言；Windows unit 1145 用例（1140 通过 / 5 跳过）/ 7905 断言；man pages、zsh completions 成功。首次 CI run 51909299657 发现 `src/common/skills` 只含被忽略的生成文件、全新 checkout 中不存在；修复后 `build.sh` 在生成前用 `mkdir -p` 创建各生成目录，本地删除该目录后重建及全量回归通过。

## 1.5.6 (2026-12-22) — 精简根帮助与命令组 help 入口

> **状态：✅ 已发布（2026-12-22；tag `v1.5.6`；Release run `51037409806`；prep CI run `51034882312` 全绿；全量 1282/8807 / 8 跳过 / 0 失败）** —— 详细设计见 [plans/1.5.x/1.5.6.md](docs/plans/1.5.x/1.5.6.md)；基线 1.5.5 全量 1277/8489。

### 新增

- **默认根帮助精简**：`ezmk` / `ezmk help` / `-h` / `--help` / `h` 只展示常用命令（build/run/clean/watch/install/test）、全局命令（help/version）、5 个命令组短索引及提示，以及 4 个全局选项（`--config <file>`、`--no-config`、`--lang <tag>`、`--color=<mode>`）。不再在根页展开进阶子命令、作用域或命令专属选项。
- **命令组帮助**：`project` / `pkg` / `repo` / `workspace` / `config` 均支持 `ezmk <组> help`（同位置 `--help` / `-h` 等价），列出本组全部子命令、用法与适用选项；缺子命令的错误提示改为指向该组 help。
- **完整参考**：`ezmk help --all` 保留原 35 条命令、完整选项/作用域说明、选项语法与手册指引，并加上五组 help 入口提示；`ezmk help` 的其他尾参改为明确报错（非 0）并指路。
- **API/i18n 增量**：新增 `HelpTopic`、`print_usage_all()`、`print_group_usage(HelpTopic)`；既有 `print_usage()` 签名及命令、别名、参数解析语义不变。新增 19 个帮助文案键并同步 en / zh / zh-TW（共 472 键）。

### 测试与文档

- `test/test_cli.cpp` 新增 5 个 TEST_CASE：默认根帮助内容与负向断言、`help --all`、五组全部命令/选项、帮助目标解析与错误尾参、中文/繁中组页本地化；同步旧 truecolor 断言到精简后的短选项说明。
- 同步 `docs/{en,zh}/cli.md`、`README.md`、`README_ZH.md`、`man/ezmk.1`、`res/ezmk.zsh`；`check-i18n.py`（472 键）、`check-man-sync.py`、`check-config-docs.py`、`check-docs-sync.sh` 通过。
- 单元/集成构建 `bash build.sh test`：1145 用例（1141 通过 / 4 跳过）、7906 断言全过。全量离线 `EZMK_TEST_OFFLINE=1 bash build.sh test-all`（Windows，UTF-8 控制台）：**1282 用例 / 1274 通过 / 8 跳过 / 0 失败；8807 断言全过**（基线 1.5.5：1277/8489，8 跳过）。

### 发布

- **tag**：v1.5.6（commit db48845）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.6；Release run 51037409806 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）；prep CI run 51034882312 全绿。
- **资产（7；GitHub Release API digest 与下载文件 SHA-256 独立核对一致）**：
  - ezmk-windows-x64.zip（sha256 df77d10adc86247a6c4b43f333677fe4f9214a9d1dac3657953ebd9a3ba48667）
  - ezmk.exe（9976208a80d1f6513f79cfa860b7c1eafbae53abe5b2c47c54f47e4fe5d701e8）+ .sha256 边车校验一致
  - ezmk-lua.exe（04690ce524eba4ccea7b999fa0937a56c054d3f19adb706643fd78f8ef464dcc）+ .sha256 边车校验一致
  - ezmk-linux-x64.tar.gz（ff982b476feaa6d21d9f52cecd88125b3420eee69de198ec7c1dff8fb11205d0）
  - ezmk-macos-arm64.tar.gz（45ce88a363adb98f1571796d91555c98d5456fdf69771679774a311d0c445c8f）
- **资产结构**：Linux/macOS tar 各含 `ezmk`、`ezmk-lua`、`_ezmk` 与 man 4 页（ezmk(1)、ezmk-lua(1)、ezmk.toml(5)、ezmk-workspace.toml(5)）；Windows zip 含两个 exe 与 `_ezmk` 不含 man；独立 exe 与 zip 内 exe 的 sha256 一致且 `ezmk version` → EazyMake 1.5.6；Linux/macOS 二进制含 1.5.6 版本串。
- **Homebrew**：`publish/homebrew/ezmk.rb` 与独立 tap 的 `Formula/ezmk.rb` 双同步为 1.5.6 + 真实 sha256；tap commit `20e0fc7`（3667808244/homebrew-eazymake）。
- **winget**：`publish/winget/e/ezmk/1.5.6` 三件套，`winget validate` 通过；PR [#514211](https://github.com/microsoft/winget-pkgs/pull/514211) 已开启（CI/版主审批为发布后跟进）。
- **pacman**：PKGBUILD → 1.5.6，源码 tarball sha256 d0a3068ac43bf16340461471719f2ad198bdba598fc6c2746718e51047a8dc46（2383761 字节，与 codeload 一致）；MSYS2 `makepkg -fd` 产出 eazymake-1.5.6-1-x86_64.pkg.tar.zst（sha256 9e334f200110e5227cc431613f90a7311ddebc1fe6429392efd1641a7bd41dd4；3560256 字节）；含 ezmk.exe、ezmk-lua.exe、_ezmk 与 4 个 gz man 页面；包内 `ezmk version` → 1.5.6。
- **install 脚本**：`install.ps1 -Version 1.5.6 -DryRun` 退出 0（完整计划、无副作用）；`bash -n install.sh` 通过。


## 1.5.5 (2026-12-21) — ezmk config 命令组

> **状态：✅ 已发布（2026-12-21；tag `v1.5.5`；Release run `50695449233`；prep CI run `50694504294` 全绿；全量 1277/8489 / 8 跳过 / 0 失败）** —— 详细设计见 [plans/1.5.x/1.5.5.md](docs/plans/1.5.x/1.5.5.md)；基线 1.5.4 全量 1264/8087。

### 新增

- **`ezmk config show [--user|--global]`**：把内置默认 < 全局 < 用户合并后的全部 `[settings]` / `[base_dir]` 有效值按声明顺序输出为稳定 TOML 到 stdout；不读项目 `ezmk.toml`，也不应用 CLI/env 覆盖；`--global` 不叠用户层；无 ANSI/JSONL 包装。
- **`ezmk config edit [--user|--global] [--editor=<command>]`**：解析编辑器并等待退出，非零退出码原样传播；目标文件缺失时创建全注释模板；CI 模式（`ci_mode != off`）不解析编辑器、不建文件、不启动进程，只输出 info 后返回 0。
- **`ezmk config reset [--user|--global] [--no_backup]`**：先同目录复制为 `<file>.bak.<UTC YYYYmmdd-HHMMSS>`（重名追加 `-1`/`-2`，绝不覆盖），再删除；用户级重建 0600 模板，全局级只删并提示；缺失/`--no_backup`/备份失败各有明确语义。
- **编辑器解析（config 专用）**：`--editor` > `$EZMK_EDITOR` > Linux `$VISUAL` / `$EDITOR` > `[settings].editor` > 平台候选（Linux `nano/nvim/vim/vi/micro/hx/emacs`；Windows `edit/nvim/nano/vim/vi/micro/notepad`）；Windows 不读 `VISUAL`/`EDITOR`，识别 `.exe/.cmd/.bat` 与 App Execution Alias。`--editor` 是单个命令名/路径，不拆参数；含空白但不是真实可执行路径则 fatal；不存在 shell 拼接。与安装钩子的 `find_editor()` 分离，安装钩子行为不变。
- CLI：`--user`（默认）/`--global` 互斥；`--editor` 仅 `edit`，`--no_backup` 仅 `reset`；config 组出现 `--config`/`--no-config` 在加载配置前明确报错；帮助、zsh 补全与 i18n（en/zh，453 键）同步。
- 公共 API 增量：`default_user_config_dir()` / `default_global_config_dir()` / `default_global_config_file()` / `write_default_config_template()` / `render_effective_config_toml()`，以及 config 专用 editor 查找/运行 helper；既有接口不变。

### 测试与文档

- 新增 `test/test_config_cli.cpp` 并扩展 `test/test_cli.cpp`：解析矩阵、show 合并/顺序/可解析/无 ANSI、editor 优先级与平台候选、edit 模板/CI no-op/退出码、reset 备份不覆盖/no_backup/缺失/全局只删/权限失败。
- 同步 `docs/{en,zh}/cli.md`、`user-config.md`、`faq.md`、`man/ezmk.1`、`res/ezmk.zsh`；`check-i18n.py`、`check-man-sync.py`、`check-config-docs.py`、`check-docs-sync.sh` 通过。
- 全量离线 `EZMK_TEST_OFFLINE=1 bash build.sh test-all`：**1277 用例 / 1269 通过 / 8 跳过 / 0 失败；8489 断言全部通过**（基线 1.5.4：1264/8087，8 跳过）。

### 发布

- **tag**：v1.5.5（commit 448f31b）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.5；Release run 50695449233 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）；prep CI run 50694504294 全绿。
- **资产（7；GitHub Release API digest 与下载文件 Get-FileHash 独立核对一致）**：
  - ezmk-windows-x64.zip（sha256 310d62dfec7d907fe3e73bf955091d9ed3791f059c8b63eaca77b424b28c5536）
  - ezmk.exe（f7a8fe38c855765bc525535429e82f20339f38a84d43a6fe66a6ed2cd0ac2a2f）+ .sha256 边车校验一致
  - ezmk-lua.exe（031c5eec89f655c48bc176ff3753c5d75cc6cb8af772c3b44bf5f5f244ad6484）+ .sha256 边车校验一致
  - ezmk-linux-x64.tar.gz（982c4ac7407492039e832b4261790d5612e6be47d1596f6d89fff6255a87cc10）
  - ezmk-macos-arm64.tar.gz（26af066e1ec8c9111e329d3446db99073fe76e92fbcd83c7398f04fb60ec2677）
- **资产结构**：Linux/macOS tar 各含 `ezmk`、`ezmk-lua`、`_ezmk` 与 man 4 页（ezmk(1)、ezmk-lua(1)、ezmk.toml(5)、ezmk-workspace.toml(5)）；Windows zip 含两个 exe 与 `_ezmk` 不含 man；独立 exe 与 zip 内 exe 的 sha256 一致且 `ezmk version` → EazyMake 1.5.5；Linux/macOS 二进制含 1.5.5 版本串。
- **Homebrew**：publish/homebrew/ezmk.rb 更新为 1.5.5 + 真实 sha256；tap 提交 4ad5313（3667808244/homebrew-eazymake）。
- **winget**：publish/winget/e/ezmk/1.5.5 三件套，winget validate 通过；PR [#512641](https://github.com/microsoft/winget-pkgs/pull/512641) 已开启（CI/版主审批为发布后跟进）。
- **pacman**：PKGBUILD → 1.5.5，源码 tarball sha256 b1001432a34c5eb84be46ff8b1ce66d12a25ee3fb70d6036a11fc6a41125a6f8（2369085 字节，与 codeload 一致）；MSYS2 makepkg -fd 产出 eazymake-1.5.5-1-x86_64.pkg.tar.zst（sha256 235d5898fbd72d47d47f0fbe458fd0e397b2e23f6af7fc1fb2d65885aa6d06f1）；含 ezmk/ezmk-lua/_ezmk/man 4 页；包内 ezmk version → 1.5.5。
- **install 脚本**：install.ps1 -Version 1.5.5 -DryRun 退出 0（完整计划、无副作用）；install.sh `bash -n` 通过。

## 1.5.4 (2026-12-19) — 代码质量与潜在漏洞审计

> **状态：✅ 已发布（2026-12-19；tag `v1.5.4`；Release run `50403962343`）** —— 详细设计见 [plans/1.5.x/1.5.4.md](docs/plans/1.5.x/1.5.4.md)，逐项台账见 [plans/1.5.x/1.5.4-audit.md](docs/plans/1.5.x/1.5.4-audit.md)；基线 1.5.3 全量 1256/8052。

### 修复

- **CI 不再假绿**（Q-01）：Ubuntu / Windows 的测试 step 启用 `set -o pipefail`，`tee test-report.log` 不再吞掉 `build.sh test*` 的失败退出码。
- **POSIX `run_command`**（Q-02）：大括号包裹改用换行分隔，修复命令以 `&`（后台启动）或 `#` 注释结尾时的 `syntax error near unexpected token`；Ubuntu 8 个 watch 测试恢复。
- **`[test].dirs` glob 真正生效**（Q-04）：`build` 与 `workspace test` 的成员检测都走 `has_glob_meta` + `expand_glob`（与 1.5.3 承诺一致）；此前 `test/**/*.cpp` 被当作字面目录，workspace test 会把成员当无测试而假绿。
- **`pkg update` 重新走仓库信任门**（Q-05）：更新不再把缓存归档当本地文件直装；CI 模式下 `trust_level=no` 的仓库被拒（`CI mode refuses`），lockfile 的 `source` 保持 `repo`、`source_url` 保持仓库名。公共 `install()` 签名不变。
- **Lua 指令预算不可被 pcall 逃逸**（Q-06）：预算 hook 触发时不再 `lua_sethook(nullptr)`；`pcall` 捕获后下一周期再次 raise，直到外层 `lua_pcall` 返回。
- **`project pack` 拒绝 `src_dirs` 相对路径逃逸**（Q-07）：`../..` 把 staging 目标带出 stage 目录时立即 fatal（`... entry escapes the project`），不再读取/写入项目外文件。
- **user 设置不再重置全局 CI 模式**（Q-08）：`[settings].ci_mode` 仅在 user 层显式出现时覆盖；缺省保持 global 的 `normal` / `jsonl`。
- **Windows 非 ASCII 参数**（Q-09）：`main` 用 `GetCommandLineW` + `CommandLineToArgvW` 重建 UTF-8 argv，中文路径的 `--config`、`-D` 宏不再被 ANSI 代码页损坏。
- **MSVC 环境解码**（Q-10）：`load_msvc_env` 按 cmd 继承的控制台输出代码页（`GetConsoleOutputCP()`，无控制台回落到 `GetOEMCP()`）解码 `cmd set` 输出，中文 Windows 的 TEMP/PATH/INCLUDE 不再乱码。
- **测试跨平台修正**（Q-03）：`test_repo` round-trip 改用 temp 真绝对路径（Windows 盘符路径在 POSIX 下是相对路径）。

### 文档

- 新增审计台账 [plans/1.5.x/1.5.4-audit.md](docs/plans/1.5.x/1.5.4-audit.md)：41 项（P1 10 已修，P2 23 / P3 8 登记延后，无 P0）；含旧审计遗留复核。
- `plans/1.5.x/1.5.4.md`、`plans/1.5.x/README.md`、`plans/README.md`、`plan.md` 状态回填。

### 审计统计

- 静态扫描 + 7 路人工审查（config / pkg / archive / build / lua / platform / scripts）；新增 9 个 1.5.4 用例（Windows 侧 8 个，test_util 的 POSIX brace-group 用例仅非 Windows 编译；全量 1256→1264 用例、8052→8087 断言）。
- P2/P3 只登记不阻塞本版（见台账 §4）。

### 发布

- **tag**：v1.5.4（commit 42b88d4）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.4；Release run 50403962343 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）。
- **资产（7）**：
  - ezmk-windows-x64.zip（sha256 782a7d5cc698ff1ce78215802931b6d975f60e8d967de6905713f159757d7b24）
  - ezmk.exe（18f286e8c92b682bf95ef345c56d80bee436f195fce17a982b2fe5afadf0802a）+ .sha256
  - ezmk-lua.exe（e50a04feaa262a598cd60130e95c40a64766f70aa77b2d9197b8040152810e51）+ .sha256
  - ezmk-linux-x64.tar.gz（dd69738d6d020f9556eca2cf76059bf70dbcaef0f5acf159b8331dbf1e6e3323）
  - ezmk-macos-arm64.tar.gz（70e036e8e5f5f9cf0ae7a7a99387497eca0f55beccd21535b13403e0a2a56f01）
- **Homebrew**：publish/homebrew/ezmk.rb 更新为 1.5.4 + 真实 sha256；tap 提交 aeeef31。
- **winget**：publish/winget/e/ezmk/1.5.4 三件套，winget validate 通过；PR [#511024](https://github.com/microsoft/winget-pkgs/pull/511024) 已合并。
- **pacman**：eazymake-1.5.4-1-x86_64.pkg.tar.zst（sha256 0f581cce7059195d616cb802e6bcebeaab27974032230a383d9728b95b3a0a2c）；含 ezmk/ezmk-lua/_ezmk/man 4 页；包内 ezmk version → 1.5.4。
- **install 脚本**：install.ps1 -DryRun 通过；install.sh `bash -n` 通过。

## 1.5.3 (2026-12-05) — src_dirs / include_dirs glob

> **状态：✅ 已发布（2026-12-05；tag `v1.5.3`；Release run `47517011191`）** —— 详细设计见 [plans/1.5.x/1.5.3.md](docs/plans/1.5.x/1.5.3.md)；基线 1.5.2 全量 1252/8027。

### 新增

- `[compile].src_dirs` / `include_dirs` 与 `[test].dirs` 支持受控 glob：`*`、`?`、`**`、`[]`，相对项目/包根；`**` 必须是完整路径段。
- `src_dirs` 匹配目录→收录直接子源文件；匹配文件→按扩展名收录；结果排序/去重。
- `include_dirs` glob 只接受目录；匹配文件告警跳过；缺失字面条目告警跳过。
- 支持反斜杠转义字面元字符；旧 `/**` 后缀语义保持不变。

### 行为变更

- 含 `*` / `?` / `**` / `[]` 的条目从“字面目录名”变为 glob；真实名字含这些字符时需转义。
- 非法模式（不配对 `[`、`a**`、`..` 逃逸）在配置解析期报错。
- 源码包（`project pack`）对 glob 条目复制展开后的源文件集合；字面/`/**` 条目行为不变。
- 缓存签名纳入展开后的 include 目录；glob 匹配集合变化会使缓存失效。

### 文档

- docs/en|zh 的 project_config、man/ezmk.toml.5 同步；新增 glob 语法/目录/文件语义/剪枝说明。

### 发布

- **tag**：v1.5.3（commit 9c50bbb）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.3；Release run 47517011191 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）。
- **资产（7）**：
  - ezmk-windows-x64.zip（sha256 f022fc147c5c69f94646fc85d92d556b934d19545adf7b6e608ed76f763c0ee0）
  - ezmk.exe（b75cb5488696087512db7ac44529bde74a4bfbf398f06baca37c571b98d0742e）+ .sha256
  - ezmk-lua.exe（ea2545891e48f0405d1be4f08ff7791f6d247a2a92f80be10aae68d724258c12）+ .sha256
  - ezmk-linux-x64.tar.gz（9f233a1aa005624d9056c1c4256508d7588696a475a008a15fe8b0aebf464f53）
  - ezmk-macos-arm64.tar.gz（50693435eb3c767ad594b6cd4a9d58a852a05725d3e6ed9f9fd8c002ed959453）
- **Homebrew**：publish/homebrew/ezmk.rb 更新为 1.5.3 + 真实 sha256；tap 提交 7bce47a。
- **winget**：publish/winget/e/ezmk/1.5.3 三件套，winget validate 通过；PR [#497847](https://github.com/microsoft/winget-pkgs/pull/497847) 已开启（CLA/CI/版主审批为发布后跟进）。
- **pacman**：eazymake-1.5.3-1-x86_64.pkg.tar.zst（sha256 0d9f7bf88f823a9415317605482c638093e0df38d14787fc88bb1359e0733879）；含 ezmk/ezmk-lua/_ezmk/man 4 页；包内 ezmk version → 1.5.3。
- **install 脚本**：install.ps1 -DryRun 通过；install.sh `bash -n` 通过。

## 1.5.2 (2026-11-29) — 仓库信任等级

> **状态：✅ 已发布（2026-11-29；tag `v1.5.2`；Release run `46255809681`）** —— 详细设计见 [plans/1.5.x/1.5.2.md](docs/plans/1.5.x/1.5.2.md)；基线 1.5.1 全量 1246/7972。

### 新增

- 每个仓库可选 `trust_level`（`no` / `normal` / `full`，默认 `normal`）；`list.json` 缺字段按 normal，旧 `list.toml` 同样兼容。
- `ezmk repo add --trust_level=no|normal|full`；`repo list` 显示等级，`repo info` 显示 Trust level；`repo update` 保留等级。
- 安装决策矩阵：`no` 逐包询问（`-y` 不越过）；`normal` 自动安装带 index sha256 的 zip/tar.gz/tgz，其他询问；`full` 全部自动。CI 模式下，本应询问的路径改为拒绝。

### 行为变更

- 现有仓库缺少 `trust_level` 时按 `normal`：带 sha256 的 zip/tar.gz 包由逐次确认变为自动安装；需要逐包确认的仓库请设为 `no`。
- 本地归档/目录、URL 直装不套用仓库等级，沿用现有确认/`-y` 语义。

### 文档

- docs/en|zh 的 repo/pkg/cli、man/ezmk.1、res/ezmk.zsh、CHANGES 同步。

### 发布

- **tag**：v1.5.2（commit 386d760）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.2；Release run 46255809681 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）。
- **资产（7）**：
  - ezmk-windows-x64.zip（sha256 1cabc1061d8df8560c6a6acfd03c50e384bb131fc5de6667fe9d640f1ed1b04b）
  - ezmk.exe（d1e2122d3ebf09c06d8cc26df5e48ad25f96c550fe84e19025fb32c74a590f40）+ .sha256
  - ezmk-lua.exe（645c3b2c762cad10730253c63a1df9d09a6b6eadb3f530fc317d6d5c877e15b2）+ .sha256
  - ezmk-linux-x64.tar.gz（3c8214ff56e1654e23ebc520e1cb437521d5bc1e831399a883221c80d63029b0）
  - ezmk-macos-arm64.tar.gz（49e9a8fe12df26853a63ee5c9e24a107b37fd016d5e756a190155f0642a248d2）
- **Homebrew**：publish/homebrew/ezmk.rb 更新为 1.5.2 + 真实 sha256；tap 提交 1b6dc95。
- **winget**：publish/winget/e/ezmk/1.5.2 三件套，winget validate 通过；PR [#492343](https://github.com/microsoft/winget-pkgs/pull/492343) 已开启（CLA/CI/版主审批为发布后跟进）。
- **pacman**：eazymake-1.5.2-1-x86_64.pkg.tar.zst（sha256 2275c38670b89078672c230fdeccc1d27c4777031c245c952f2972591cc604b5）；包内 ezmk version → 1.5.2。
- **install 脚本**：install.ps1 -DryRun 通过；install.sh `bash -n` 通过。

## 1.5.1 (2026-11-28) — targets 与 CI 模式

> **状态：✅ 已发布（2026-11-28；tag `v1.5.1`；Release run `46131040227`）** —— 详细设计见 [plans/1.5.x/1.5.1.md](docs/plans/1.5.x/1.5.1.md)；基线 1.5.0 全量 1243/7928。

### 新增

- `[settings].ci_mode`：`off` / `normal` / `jsonl`（大小写不敏感）；默认 `off`。
- `EZMK_CI_MODE` 环境变量：覆盖 `[settings].ci_mode`；未设置时回退配置。
- JSONL 日志：`jsonl` 模式下 ezmk 自身 info/warn/error/fatal 输出为单行 JSON，无 ANSI；编译器/链接器诊断保持原文。

### 行为变更

- `[link].system_target` 标记弃用：仍可读取并输出一次警告；新键 `[link].targets` 优先，二者同时存在时旧键忽略；2.0.0 移除。
- CI `normal`/`jsonl` 下拒绝隐式交互确认；显式 `-y` 仍确认。Lua 权限询问在 CI 模式下按非交互拒绝。

### 文档

- docs/en|zh 的 cli、user_config、project_config、package_authoring、migrate-from-cmake、glossary 等同步 `targets` / `ci_mode`。
- man/ezmk.1、man/ezmk.toml.5 同步；默认用户模板加入 `# ci_mode = "off"`。

### 发布

- **tag**：v1.5.1（commit 17613f9）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.1；Release run 46131040227 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）。
- **资产（7）**：
  - ezmk-windows-x64.zip（sha256 2ac0c58e3edeb0a8bc0498a2e475b792304e509710d64a07e3803db58bad3466）
  - ezmk.exe（293858910348c4ac64c13850e916b51a9182946419dbc5a24f02d838bdda60d7）+ .sha256
  - ezmk-lua.exe（b0b5e263e3377bf6cb76008080864aea900ff39a906d762df327e8a3676d81ae）+ .sha256
  - ezmk-linux-x64.tar.gz（c6b27048494e3514af0ae2b74e58652112b958046ccaf3d598f2d3eb4f14bced）
  - ezmk-macos-arm64.tar.gz（549345b54d447837e0fc340a971e81af873caf829ed835670874776e6258c3ba）
- **Homebrew**：publish/homebrew/ezmk.rb 更新为 1.5.1 + 真实 sha256；tap 提交 4335923。
- **winget**：publish/winget/e/ezmk/1.5.1 三件套，winget validate 通过；PR [#491730](https://github.com/microsoft/winget-pkgs/pull/491730) 已开启（CLA/CI/版主审批为发布后跟进）。
- **pacman**：eazymake-1.5.1-1-x86_64.pkg.tar.zst（sha256 a93ce8fca512fbbbc1748b28309de417c1ef98207caea16dc254091df7358580）；含 ezmk/ezmk-lua/_ezmk/man 4 页；包内 ezmk version → 1.5.1。
- **install 脚本**：install.ps1 -DryRun 通过；install.sh `bash -n` 通过。

## 1.5.0 (2026-11-15) — 用户/全局配置层

> **状态：✅ 已发布（2026-11-15；tag `v1.5.0`；Release run `43724857610`）** —— 聚合 dev.1~dev.12 + pre.1/pre.2；全量 test-all（EZMK_TEST_OFFLINE=1）**1243 / 7928 / 8 跳过 / 0 失败**；三渠道与 install 脚本已处理（winget PR 审批为发布后跟进）。

### 新增

- **用户级 / 全局级 config.toml**：在项目级 ezmk.toml 之外提供个人或整机默认值；合并顺序 内置 < 全局 < 用户 < 项目 < CLI/env；不存在任何 config.toml 时行为与 1.4.11 完全一致。
- **[base_dir]**：installed_packages / repo_cache / examples / logs；相对路径按 config 文件目录解析，支持 ~。
- **[settings]**：语言/颜色/日志、project-new 默认、build 目录/并行度、测试/watch/pack/包管理默认、git/editor、auto_pack、compiler_output / linker_output、cxx / cc / linker、use_cache、network_timeout / retries / proxy、install_prefix、gen_agent_skills / gen_agent_md。
- **项目级覆盖**：[project].build_dir / output_name、[compile].jobs、[test].timeout / report_dir、[watch]、[pack]、[pkg].auto_install、[workspace.options].scan_skip。
- **CLI**：--config <file> / --no-config / --lang <tag>；--color 的 on/off/16colors/256colors/truecolor 别名。
- **日志子系统**：log_level 过滤 + 可选文件日志（<logs>/ezmk.log）+ 失败降级。
- **项目级 agent skills（1.5.0-dev.8）**：gen_agent_skills 按 claude/copilot/agents 分发 4 个 ezmk-user-* 技能；gen_agent_md 联动 AGENTS.md 技能列表。
- **编译/链接输出策略（dev.9）**：compiler_output / linker_output = always / warning / error（默认 error），成功警告可按策略显示，失败始终显示。
- **工具链/缓存/网络/安装前缀（dev.10）**：持久化 cxx / cc / linker；全局 use_cache；network_timeout / retries / proxy（HTTP + git）；install_prefix。
- **首次运行模板（dev.11）**：无配置首次运行在用户配置目录生成全注释 config.toml；不覆盖、不写全局、不改变默认；EZMK_NO_AUTO_CONFIG=1 可关闭。
- **审计修复（dev.12）**：Lua 沙箱 512 MiB 内存 + 900 s 墙钟预算；三平台递归 watch；临时目录 0700/mkdtemp；原子写 + fsync；pack/tar 长名与符号链接加固；waitpid EINTR；linker 生效；C 项目缓存按实际 CC；export CMake 引号；ar/MSVC response file；--locked 预搜索；TOML 严格校验；i18n 清理；MSVC 实机验证与 PDB 修复。

### 行为变更

- **[project].name 必填（1.5.0）**：缺失 name 的项目在解析期报错（此前允许并在构建期以空产物名失败）。迁移：在 [project] 补 name = "<safe-basename>"。
- **递归 watch**：Linux/macOS 现在监听整棵子树（每目录一个 watch，2 s 补挂新目录；隐藏/build/目录符号链接剪枝），Windows 保持 bWatchSubtree。
- **TOML 类型严格校验**：顶层节/子表/permissions 类型错误从静默忽略变为解析期报错。
- **[settings].linker 生效**：仅显式配置时作为 GCC/Clang 链接驱动；空值保持原行为。
- **i18n**：删除 25 个死键（440→415），新增 12 条用户可见错误键（→427）；测试/诊断输出保留英文。

### 修复（摘要，详见 dev.12 / pre.2 条目）

- 55 项审核修复（阶段零 31 项 + A-01~A-24），覆盖 Lua longjmp/内存、Windows stdin、watch 生命周期、pack 遍历、tar 长名、--locked 传递、repo sha256、C 缓存、linker、export 引号、ar/MSVC rsp、TOML、i18n 等。
- **C-02（pre.2）**：satisfies_version_constraint 使用 semver precedence，=1.2.3 不再匹配 1.2.3-rc.1。
- **CI 加固**：run_ezmk 300 s 超时；MSVC 并行 PDB 每对象 /Fd；build.sh 默认 -O2 -Wall -Wextra。

### 文档

- docs/{en,zh}、tutorial/{en,zh}、man 4 页、README/README_ZH、.claude/skills 与 dev.1~dev.12/pre.1/pre.2 对齐；check_i18n（427 键）、check_man_sync、check_config_docs、check_docs_sync 全绿。

### 已知限制

- macOS kqueue 递归分支未实机验证（Linux 已由 CI 覆盖）；macos-x64 Release job 默认 skipped。
- MSVC shared 模板未内置 __declspec(dllexport)，需自行导出才生成导入库。
- A-23（lockfile 批量保存）延后 2.0.0；C-06（并发安装锁）、C-07（workspace 输出缓冲）、C-12（repo 迁移部分失败）、D-06（子进程输出上限）延后 1.5.x 补丁线。
- 配置加载期诊断保持英文；[settings].editor 仍按单一可执行路径处理。

### 发布

- **tag**：v1.5.0（commit f48e4f8）；GitHub Release：https://github.com/3667808244/EazyMake/releases/tag/v1.5.0；Release run 43724857610 success（windows-x64 / linux-x64 / macos-arm64；macos-x64 skipped 属预期）。
- **资产（7）**：
  - ezmk-windows-x64.zip（sha256 61149ade0dd5fb3f46a46d43a2d1b9ee0c033c755fa8f18030b2681231829cf0）
  - ezmk.exe（d2f8c1a209be7d0d074f35c77064e681c9070e64db6111ba506f0f12aa3ba234）+ .sha256
  - ezmk-lua.exe（fa3e68fcee92ccdb85120ca6070ddf3e32afc2ea68f0067bb57f5d20b9de9485）+ .sha256
  - ezmk-linux-x64.tar.gz（15e5e63337708cfea36b4d5a7433a1a698895787e7f49526dd76b48fad17d97b）
  - ezmk-macos-arm64.tar.gz（5c84c4f3ea8fe8351be24e5dfe62026ae605a609a0b1c909ec08bcd243964bb0）
- **Homebrew**：publish/homebrew/ezmk.rb 更新为 1.5.0 + 真实 sha256；tap 提交 ad52be8。
- **pacman**：eazymake-1.5.0-1-x86_64.pkg.tar.zst（sha256 0a2d4bc052003817adff7620676257b33066e6e799547a7af02e95175b3f741b）；含 ezmk/ezmk-lua/_ezmk/man 4 页；包内 ezmk version → 1.5.0。
- **winget**：publish/winget/e/ezmk/1.5.0 三件套，winget validate 通过；PR [#480904](https://github.com/microsoft/winget-pkgs/pull/480904) 已开启（CLA/CI/版主审批为发布后跟进）。
- **install 脚本**：install.ps1 -DryRun 通过（解析/下载路径/校验/PATH/repo 流程）；install.sh 仅 bash -n（Windows 上不执行 Linux 安装路径）。

## 1.5.0-pre.2 (2026-11-15) — 发布前聚合收口（第二轮）

> **状态：✅ 收口完成（2026-11-15；CI run `43700818244` 全绿），未发布。** 聚合 dev.8~dev.12：文档/用户触达、i18n、CHANGES、发布流水线预检与发布门槛预核对；全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1243 / 7928 / 8 跳过 / 0 失败**。不新增功能、不升版本号、不打 tag。

### 文档与用户触达

- **`[project].name` 必填**：`docs/{en,zh}/project-config.md` 改为「Yes / 是」并注明缺失时解析期报错；1.5.0 前缺 name 的配置需补 `name`（见「行为变更」）。
- **`network_timeout` 语义**：`docs/{en,zh}/user-config.md` 明确 HTTP 下载 0 = 不超时，而 **git clone/pull 在 0 时兜底 300 s**、非 TTY 设置 `GIT_TERMINAL_PROMPT=0`；`retries` / `proxy` 明确覆盖 git 操作。
- **MSVC shared 导出**：`docs/{en,zh}/default-create.md` 注明 shared 模板不含 `__declspec(dllexport)`，MSVC 需自行导出才生成导入库。
- **README / README_ZH**：1.5.0 新增 `[settings]` 能力速览（输出策略、agent skills、工具链、缓存/网络、install prefix）与首次运行模板开关。

### 行为变更

- **`[project].name` 必填（1.5.0）**：缺失 name 的项目在解析期报错（此前允许并在构建期以空产物名失败）。迁移：在 `[project]` 补 `name = "<safe-basename>"`。
- 递归 watch（Linux/macOS）、TOML 类型错误 fail-fast、`[settings].linker` 生效、`build.sh` 默认 `-O2 -Wall -Wextra` 均已在 dev.8~dev.12 条目记录，本版只做发布前一致性核对。

### 修复

- **预发布版本约束（C-02）**：`satisfies_version_constraint` 改用 `compare_version_precedence`——`=1.2.3` 不再把 `1.2.3-rc.1` 当作正式版，`--locked` 的精确安装不会装错预发布版；新增回归用例。
- **集成测试超时**：`run_ezmk` 增加 300 s 超时（dev.12 A-22 余项），网络/挂起场景不再拖死 CI。

### 聚合账本

- pre.1 的 14 项延后：A-06/07/08/09/10/11/12、B-10、D-09 已由 dev.12 解决；C-02 本版修复；C-06（并发安装锁）、C-07（workspace 输出缓冲）、C-12（repo 迁移部分失败）、D-06（子进程输出上限）延后 1.5.x。
- dev.11 CHANGES 的「14 项延后」旧列表已过时（MSVC rsp、预发布排序等已解决），以本版账本为准。

### 已知限制

- macOS kqueue 递归分支未实机验证（Linux 已由 CI 覆盖）。
- MSVC shared 模板未内置 `__declspec(dllexport)`（需自行导出；实测导出后 `_implib.lib` 正常生成）。
- A-23（lockfile 全量重哈希）保留现状，批量保存优化延后 2.0.0（已登记 `plans/2.0.x/README.md`）。
- C-06（并发安装锁）、C-07（workspace 输出缓冲）、C-12（repo 迁移部分失败）、D-06（子进程输出上限）仍延后 1.5.x。
- 配置加载期诊断保持英文；`[settings].editor` 仍按单一可执行路径处理。

## 1.5.0-dev.12 (2026-11-08) — 全量代码审核修复（第二轮）

> **状态：实现收口（2026-11-08；CI run `43609114462` 全绿 2026-11-14），未发布。** 阶段零 31 项 + 阶段一~五；单元 **1120 / 7137 / 4 跳过 / 0 失败**，全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1242 / 7922 / 8 跳过 / 0 失败**。

### 安全与完整性

- **Lua 沙箱资源上限**：单脚本 512 MiB 内存（超限 `LUA_ERRMEM`）+ 900 s 墙钟预算；`ezmk.run` / `run_capture` 的子进程超时收缩到剩余预算。
- **Lua 错误安全**：`run_capture` 先释放输出缓冲再 `lua_error`；JSON 编解码在 catch 外销毁 C++ 对象后再抛 Lua 错误（MinGW longjmp 安全）。
- **临时路径**：`util::make_temp_dir()` 使用 `mkdtemp` / 0700（Windows 不可预测名），pkg 的 stage / clone / download 全部改用。
- **远程包完整性**：repo 包缺 sha256 时警告 + 确认，`--locked` 直接失败。
- **归档**：tar 超长名不再静默截断（提示 `--format zip`）；原子写唯一临时名 + fsync；pack 遍历/stat 错误立即失败、不递归目录符号链接。

### 平台与工具链

- **递归 watch（1.5.0-dev.12）**：Linux/macOS 展开现有子树（每目录一个 watch，2 秒补挂新目录；隐藏目录、`build/`、目录符号链接剪枝），Windows 保持 `ReadDirectoryChangesW` 子树监视。
- `[settings].linker` 对 GCC/Clang 构建与测试链接生效；C 项目缓存按实际 `$CC` 驱动及其版本失效。
- `ar` 与 MSVC `lib` / `link` 支持 response file（Windows 命令行长度上限）。
- POSIX `waitpid` 处理 EINTR；失败不再当作 exit 0。
- 用户可见错误迁移到 i18n（12 条）；删除 25 个死 key（440 → 415）。

### 配置与导出

- `--locked` 自动安装跳过无约束"最新版"预搜索，直接按 lockfile 安装。
- 配置顶层节 / 子表 / `[utils.permissions]` 类型严格校验；缺 `[project].name` 在解析期报错；watch 只匹配项目根 `ezmk.toml`。
- export 的宏定义 / 编译选项 / 链接选项统一 CMake 引号（空格与 `;` 不再拆参数）。
- 脚手架与默认 `ezmk.toml` 模板注释统一英文。

### 构建与测试

- `build.sh` 默认 `-O2 -Wall -Wextra`（vendor 的 unused-function / type-limits 告警抑制；首方代码 0 告警）。
- 新增回归：Lua 内存炸弹、缺 sha256 的 repo 安装、临时目录唯一/0700、错误配置类型、全部 i18n key 双语非空等。
- **MSVC 实机验证**（VS 2022 BuildTools 14.44）：exe/static/shared/test 全部通过（shared 导出符号后生成 `.dll` + 导入库）；320 对象的 `lib.exe`/`link.exe` response file 实测生效；修复并行编译 PDB 冲突（每对象 `/Fd`，C1041/C1090）。

### 已知限制

- macOS kqueue 递归分支未实机验证（Linux 由 CI 覆盖）。
- MSVC 共享库模板未内置导出宏（需自行加 `__declspec(dllexport)`；实测导出后 `_implib.lib` 正常生成，模板导出宏留待后续）。
- A-23（lockfile 全量重哈希）评估后保留现状：install 受编译/解压主导，批量保存优化留待 2.0.0。

## 1.5.0-dev.11 (2026-11-08) — 首次无配置生成默认模板

> **状态：实现收口（2026-11-08；CI run `42449910408` 全绿），未发布。** 无配置首次运行生成全注释用户模板；单元 **1107 / 6314 / 4 跳过 / 0 失败**，全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1228 / 7095 / 8 跳过 / 0 失败**。

### 新增

- **首次运行模板**：用户级与全局级配置都不存在、且没有 `--config` / `--no-config` 时，在用户配置目录生成 `config.toml`。
- 模板所有键均为注释，生成前后配置解析结果一致；不覆盖已有文件、不写全局目录、不冻结默认值。
- 写入失败只告警，不阻断命令；原子写，POSIX 尽量 0600。
- `EZMK_NO_AUTO_CONFIG=1` 可显式禁止生成（测试/CI 使用）。

## 1.5.0-dev.10 (2026-11-08) — 工具链、缓存、网络与安装前缀配置

> **状态：实现收口（2026-11-08；CI run `42447385973` 全绿），未发布。** 8 个 opt-in 全局默认值；单元 **1106 / 6296 / 4 跳过 / 0 失败**，全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1227 / 7077 / 8 跳过 / 0 失败**。默认行为与 dev.9 一致。

### 新增

- **`[settings].cxx` / `.cc` / `.linker`**：持久化编译器/链接器路径；空 = 环境变量或自动探测；环境变量仍优先。
- **`[settings].use_cache`**：全局缓存开关；`false` 等价于构建/测试编译传 `--disable-cache`，CLI 仍最高。
- **`[settings].network_timeout` / `.retries` / `.proxy`**：HTTP 下载与 git clone/pull 的超时、重试、代理；默认 0/0/空保持现状。
- **`[settings].install_prefix`**：用户级安装前缀；CLI `--prefix` > 项目 `[install].prefix` > settings > 平台默认。
- 编译器完整路径纳入缓存失效判断；配置的编译器/链接器缺失时使用点报错。

## 1.5.0-dev.9 (2026-11-07) — 编译器/连接器输出策略

> **状态：实现收口（2026-11-07；CI run `42363070935` 全绿），未发布。** 新增两个独立配置键；单元 **1105 / 6277 / 4 跳过 / 0 失败**，全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1226 / 7058 / 8 跳过 / 0 失败**。

### 新增

- **`[settings].compiler_output`**：`always` / `warning` / `error`（默认 `error`），控制成功编译时 stderr/stdout 的显示；失败诊断始终显示。
- **`[settings].linker_output`**：同样的枚举，控制成功链接/静态库归档时的诊断；失败诊断始终显示。
- **诊断收集**：`SingleCompileResult` / `CompileResult` 保存成功编译输出；`execute_link()` 保存成功链接输出；并行构建在主线程按完成顺序打印，避免交错。
- **警告检测**：支持 GCC/Clang `warning:`、MSVC `warning C` / `warning LNK`。

### 行为

- 默认 `error`：成功警告仍不显示，与 1.5.0-dev.8 一致。
- `always` / `warning` 不受 `log_level` 过滤；输出不加 `[ezmk]` 前缀。

## 1.5.0-dev.8 (2026-11-07) — 项目级 agent skills 分发

> **状态：实现收口（2026-11-07；CI run `42347726309` 全绿），未发布。** 在 pre.1 收口后新增 opt-in 能力；单元 **1103 / 6265 / 4 跳过 / 0 失败**，全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1224 / 7046 / 8 跳过 / 0 失败**；需 pre.2 发布复核。

### 新增

- **`[settings].gen_agent_skills`**：bool / string，默认 `false`。`true` 分发到全部受支持目录；字符串支持 `claude` / `copilot` / `agents` / `all`（别名 `claude-code` / `github` / `codex` / `gemini`）的逗号列表；空串关闭，未知值加载期报错。
- **项目级技能分发**：`ezmk project new` 将 4 个 `ezmk-user-*` 技能按 profile 写入 `.claude/skills/`、`.github/skills/`、`.agents/skills/`；每个技能保持 `SKILL.md` 原样。
- **构建期嵌入**：新增 `scripts/embed-skills.py` 生成 `src/skill_data.cpp`，安装后的二进制不依赖源码树。
- **AGENTS.md 联动**：`gen_agent_md` 与 `gen_agent_skills` 同时开启时，`AGENTS.md` 追加 `## Agent skills`，列出技能名称、frontmatter 描述与实际生成的目录；单独开启 `gen_agent_md` 时输出保持原样。

### 文档

- `docs/{zh,en}/user-config.md` 与 `man/ezmk.toml.5` 增加 `gen_agent_skills` 的 bool/string 语义与目录说明。
- GitHub Copilot 支持 `.github/skills` / `.claude/skills` / `.agents/skills` 三种 `SKILL.md` 项目技能目录。

## 1.5.0-dev (2026-10-25) — 用户/全局配置层（开发中，未发布）

> **状态：dev 收口（dev.1 ~ dev.7），未发布。** 配置契约、路径、项目默认、日志、运行默认与代码审查修复已落地；全量 **1205 用例 / 6940 断言 / 4 跳过 / 0 失败**。

### 新增

- **两级用户配置**：系统级 `config.toml`（`EZMK_GLOBAL_CONFIG_DIR`，默认 `/etc/ezmk` / `C:\.ezmk\config`）与用户级 `config.toml`（`EZMK_USER_CONFIG_DIR`，默认 `$XDG_CONFIG_HOME/ezmk` / `%USERPROFILE%\.ezmk\config`）。合并顺序：内置默认 < 全局 < 用户 < 项目 < CLI/env；`--config <file>` 替换用户级，`--no-config` 跳过两级。
- **`[settings]`**：语言、颜色、日志级别、project-new 默认、构建目录、并行度、测试超时/报告目录、watch 去抖/忽略、pack 默认/命名/排除、包默认作用域/自动安装、workspace scan 跳过、git/editor、auto_pack。
- **`[base_dir]`**：`installed_packages` / `repo_cache` / `examples` / `logs`；相对路径按 config 文件目录解析，支持 `~`。
- **项目级覆盖**：`[project].build_dir` / `output_name`、`[compile].jobs`、`[test].timeout` / `report_dir`、`[watch]`、`[pack]`、`[pkg].auto_install`、`[workspace.options].scan_skip`。
- **CLI**：`--config` / `--no-config` / `--lang`、`--no-auto-pack`；`--color` 新增 `off` / `on` / `16colors` / `256colors` / `truecolor` 别名；`--lang` 优先级高于 `EZMK_LANG` 与配置。
- **日志**：`log_level` 过滤（`off` 仅 fatal）、可选 `<logs>/ezmk.log` 追加写、失败一次性告警并降级。
- **行为默认**：`project new` 的 git/readme/gitignore/initial commit/AGENTS.md/类型/语言/版本/flags；static 项目 build/run 后自动打包；测试超时/报告目录；watch 去抖/忽略；pack 格式/输出/命名/排除；包默认作用域与依赖自动安装。

### 行为变更

- 默认全部保持 1.4.11 行为；只有显式创建 `config.toml` 或设置项目级键时才变化。
- Catch2 测试默认不超时（仅显式配置 `[test].timeout` / `[settings].test_timeout` 时启用）；内置 ezmk 框架仍默认 30s。
- 显式 `--config` 指向不存在的文件现在是致命错误。
- `[project].output_name` / `[pack].name` 必须是 basename；含路径分隔符会报错。
- pack 暂存目录改为唯一临时目录，不再删除同名源码目录。

### 文档

- `docs/{zh,en}/config_file.md` 重命名为 `project-config.md`（项目级 `ezmk.toml`）。
- 新增 `docs/{zh,en}/user-config.md` 与 `docs/{zh,en}/global-config.md`（用户级 / 全局级 `config.toml`）。
- README / man / tutorial / package_authoring 的引用同步更新；man 增加配置键与全局选项。
- 审查修复：`--config` 缺失、pack 暂存目录冲突、Catch2 超时、output_name 跨模块一致性、日志加载期 debug、`off` 下异常静默、严格类型/basename 校验、全局/项目边界统一。

---

## 1.5.0-pre.1 (2026-10-31) — 发布前收口（未发布）

> **状态：收口完成（2026-10-31；CI run `41212564762` 全绿），未发布。** 全量源代码审查 47 项（P1 4 / P2 23 / P3 20，无 P0）+ dev.6 遗留一并裁定；全量 `test-all`（`EZMK_TEST_OFFLINE=1`）**1219 用例 / 6979 断言 / 8 跳过 / 0 失败**（3 个联网 catch2 用例按环境跳过）。

### 缺陷修复

- **Windows watch 退出**：改用 `CancelIoEx` 并按 armed 读的完成包排空，避免关闭时释放仍被内核写入的 buffer / OVERLAPPED。
- **同 stem 对象碰撞**：非 `.cpp` 源的对象/依赖文件名保留源扩展（`a.c.o` / `a.c.d`），`.cpp` 仍为 `a.o`；缓存签名加盐，升级后一次性重编。
- **打包漏源**：`src_dirs = ["."]` 正确复制目录内容；staging 目录加 RAII 清理与 `.ezmk-pack-*` 剪枝。
- **Lua sandbox**：指令预算改为所有协程共享；sandbox 不再暴露 `coroutine`；权限路径在 Windows 大小写不敏感；命令审计拒绝带引号/反斜杠的可执行 token；`file_write` / `json_encode` 保留内嵌 NUL。
- **Windows 命令引号**：编译/链接、包归档与 workspace clean 统一按平台使用 `quote_cli_arg`；`$CXX` / `$CC` 带空格路径正确处理。
- **配置契约**：绝对 `[settings].build_dir` 拒绝；`[project].build_dir` strict 类型；`installed_packages` 接入 utils/lockfile；workspace 遵循 `[settings].default_jobs` 并钳制 1024；`pack_format` 大小写归一化；空 `[base_dir]` 视为未设置；路径类配置统一 NUL 校验。
- **包/仓库**：`--locked` 不再静默安装本地目录/归档；包扫描跳过 `.ezmk-stage-*` / `.ezmk-backup-*`；local repo 记录绝对路径并在读取时按注册表目录解析；import 注释去换行；import / compile_commands 写入失败不再报成功。
- **CLI**：`--help` 补齐 `--config` / `--no-config` / `--lang` 与完整 color 值；`--opt=` 空 inline 值按缺值报错。
- **解析错误**：两级 `config.toml` 的 TOML 错误保留行列信息。

### 用户触达

- README / README_ZH 增加两级配置速览与全局选项；zsh 补全覆盖配置/语言选项及 project/workspace 新命令；`man/ezmk-lua.1` 修正 usage/退出码语义。

### 文档

- 用户/全局/项目配置文档修正 `build_dir` 相对路径、`test_timeout` Catch2 语义、`jobs`/`timeout` 内部 -1 哨兵、watch/pack 数组追加语义、editor 参数限制与畸形配置逃生口。
- `docs/zh/utils.md` 对齐 1.4.11 全命令逐段审计；新增 sandbox 不暴露 `coroutine` 说明。
- `.claude/skills/ezmk-codebase` 更新为 `project-config.md` + 两级配置 + 1.5.0 项目键；`plans/2.0.x/removals.md` 重命名引用同步。
- 新增 `scripts/check-config-docs.py`（settings 键 ↔ 文档/man 闸门），CI 增加 i18n 与配置文档检查。

### 已知限制

- 配置加载早于 i18n 初始化，加载期诊断保持英文（文档已注明）。
- sandbox 不再提供 `coroutine`；`ezmk-lua` 非沙箱运行时不受影响。
- `[settings].editor` 仍按单一可执行路径处理，不支持带参数命令。
- 并发安装锁、workspace watch 流式输出、预发布版本排序、MSVC response file 等 14 项延后至 1.5.x（见 pre 计划 §3.4）。

---

## 1.4.11 (2026-10-17) — 代码质量审计修复（第四轮）

> **状态：✅ 已发布（2026-10-17，tag \`v1.4.11\`；Windows 全量 **1169 用例 / 6788 断言 / 4 跳过 / 0 失败**；Linux 侧单元与集成另行验证）。** —— 设计 + 阶段清单见 [plans/1.4.x/1.4.11.md](docs/plans/1.4.x/1.4.11.md)。**零功能新增；公共 API 无破坏性变更。**

### 缺陷修复（P0/P1）

- **macOS 构建修复**：`run_command` 读取环境改用 `_NSGetEnviron()`（macOS 无 linkable `environ` 符号），修复 macos-arm64 构建失败。
- **POSIX `run_command` 不再在 `fork()` 后调用 `setenv()`**（可能 malloc → 多线程 `-jN` 下死锁）；子进程环境在 fork 前构造并经 `execve` 传入。
- **Lua `ezmk.run` / `run_capture` 权限改为逐段校验**：命令含 `$`、反引号、重定向、子 shell 或换行时拒绝；否则按 `;`/`&&`/`||`/`|`/`&` 拆分，要求每个可执行 token 都被 `[utils.permissions]` 允许（此前只校验首个 token，`git ; rm -rf ~` 可绕过 allow/deny/Ask）。
- **`cache.cpp` 对象与 `pkg.cpp` 归档的原子落盘**改走 `util::atomic_rename`：回退 copy 失败不再删除唯一的临时成品、不再报告成功。
- **`project import` 条件链 `if/elseif/else` 只执行首个为真分支**（此前已取分支后的 `else` 仍会执行）；平台常量 `WIN32`/`UNIX`/`APPLE` 改为按宿主平台求值。

### 缺陷修复（P2/P3）

- 错误路径：`record.json` / `compile_commands.json` 回退写入清理 `.tmp`；`ThreadPool` 线程创建失败不再 `terminate`；`repo remove` 先持久化注册表再删 cache。
- 构建正确性：test 缓存随编译器版本 / deterministic 失效（对齐 build 路径）；executable 入口接受 `main.cc`/`main.cxx`；单源失败保留其余缓存更新；`collect_test_sources` 按路径去重。
- 包/锁：`pkg remove` 剪除 lockfile 条目（确定性构建不再 fatal）；跨仓库版本选择使用 `compare_version_precedence`；precompiled 包在 lockfile 中做内容固定；`compare_version` 分量饱和；lockfile 约束 `name@^1.2` 可被 `ezmk.toml` 读回。
- Lua/i18n：`lua_pushlstring` 保留内嵌 NUL；`json_decode` 深层嵌套报 Lua 错误而非栈溢出；权限 glob 允许项锚定项目根；`ezmk-lua` 主程序捕获异常。
- 配置：语言范围界按年份序号比较（`C++98..C++11` 不再被误拒）；`resolve_link_path` 实现链式解析 + 循环检测；已知布尔键 / `[workspace]` 键类型错误 fail-fast；`normalized_lang` 补默认版本。
- import/export/workspace：`is_target_keyword` 补 debug/optimized/general/BEFORE，OBJECT 库显式标注；`-std=c++2a/2b` 正确映射；导出的 CMake 路径引号化、写失败报错；workspace 重复成员拒绝、test-less 依赖仍构建、绝对 `--report` 路径拒绝。
- project/CLI：`project new` 名称校验/净化；`--glob` 显式生效并拒绝与 `--no-glob` 冲突；`git init` 与 editor 命令在 Windows 使用 MSVCRT 引号。
- util：`$CXX` 探测路径引号化；`resolve_relative_path_flags` 不再误伤 `/INCREMENTAL` 等；Windows 下载拆分 `host:port`；`safe_extract_path` 接受 `.`/尾分隔符；`extract_targz` 校验 gzip CRC32/ISIZE。

### 行为收紧

- 未知顶层命令、`pkg remove/update`、`repo remove/update/info` 未找到目标时**退出非零**（此前打印错误但返回 0）。
- 损坏的 gzip 归档、超深 JSON、含 shell 构造的受限 `ezmk.run` 从「静默通过」变为明确报错。

### 已知限制

- `workspace watch` 仍缓冲成员输出至进程结束（本轮裁定为已知限制，不做流式改造）。
- `project new` / `example` 中途失败仍可能留下半成品目录（低危延后）。

### 发布

- Release：run `39023022027` success；7 资产（`macos-x64` skipped），digest：`ezmk-windows-x64.zip` `24ea622e…`、`ezmk-linux-x64.tar.gz` `ada8740b…`、`ezmk-macos-arm64.tar.gz` `ee1a2a7d…`。
- Homebrew：`publish/homebrew/ezmk.rb` 与 tap 同步 1.4.11（linux / macos-arm64 真实 sha256）；tap commit `d448e2c`。
- pacman：`eazymake 1.4.11-1`（sha256 `33ea7425…`，含 4 页 man + `_ezmk`）。
- winget：1.4.11 三件套已通过 `winget validate`；PR [#454711](https://github.com/microsoft/winget-pkgs/pull/454711) 已开启（`license/cla` pass；CI / 版主审批为发布后跟进项）。

---

## 1.4.10 (2026-10-13) — 可选递归源文件查找（`src_dirs` / `[test].dirs` 的 `/**`）

> **状态：✅ 已发布（2026-10-13，tag `v1.4.10`；Release run `38416035316` success，7 资产 digest 核对一致、`macos-x64` skipped）。** 阶段一~五实现与文档全部落地；全量 **1156 用例 / 6675 断言 / 5 跳过 / 0 失败**。三渠道：Homebrew tap `4a3ff91` / pacman `eazymake-1.4.10-1-x86_64.pkg.tar.zst`（sha256 `1874c925…`，含 4 页 man + `_ezmk`，`ezmk version` → 1.4.10）/ winget PR [#451759](https://github.com/microsoft/winget-pkgs/pull/451759)（CI/版主审批为发布后跟进项）。 —— 设计见 [plans/1.4.x/1.4.10.md](docs/plans/1.4.x/1.4.10.md)，阶段见根 [plan.md](plan.md)。**默认行为零变化；公共 API 无破坏性变更。**

### 新增

- **`[compile].src_dirs` / `[test].dirs` 支持 `/**` 后缀**：条目以 `/**` 结尾即递归收录该目录整棵子树（逐条目生效、可混用）；不带后缀的条目保持原有「只扫描顶层」语义。
  - 不是 glob：`src/**/*.cpp`、`src/**/` 之类按字面目录名处理（缺失时仅告警）。
  - 递归模式按**项目根相对路径**去重（不同子目录的同名文件都会编译）；非递归模式沿用按**文件名**去重 + 重复告警。
  - 递归扫描跳过 `.` 前缀目录与任意深度的 `build/`（与 `project pack` 的剪枝集一致），不跟随目录符号链接，结果按路径排序（承接 1.4.6 Q-19）。
- **底层原语 `util::list_files_recursive()`**（`include/ezmk/util.hpp` / `src/util.cpp`）；`build::collect_sources` 新增 index-aligned flags 重载，旧签名保留（等价全 flat）。
- **全路径统一走递归感知收集**：项目 build、`ezmk test`、包编译、`utils` 包门控、Lua `ezmk.list_sources()`、workspace 测试探测、`compile_commands.json`。
- **`project export cmake` 对齐**：flat 条目改用 `GLOB`、`/**` 条目用 `GLOB_RECURSE`；混合时输出 `GLOB` + `GLOB_RECURSE` + `list(APPEND ...)`。此前所有条目一律 `GLOB_RECURSE`，导出的 CMake 会编译 `ezmk build` 不编译的子目录文件——本版消除该分叉。

### 已知限制

- **Linux/macOS 的 `ezmk watch` 仍只监视目录自身**：递归目录里新增的嵌套文件不会触发重建（Windows 走子树监视，正常）。文件监视真递归沿用 1.4.2 §3.9 / 1.4.7 §3.6 的裁定，另立版本。
- **降级不兼容**：≤1.4.9 读到 `"src/**"` 会把它当字面目录名（缺失时 warn，最终可能 `no_source_files` fatal）。

### 后续（2.0.0）

- 默认创建（`ezmk project new` 的 `write_default_config()`）与默认扫描语义在 1.x 保持 `src` **扁平**，本版不改；**2.0.0 起改为 `src/**`（递归默认化）**——已登记为 [`plans/2.0.x/removals.md`](docs/plans/2.0.x/removals.md) 的决策项 **D-10**（方向已定）。

### 文档

- `docs/{zh,en}/config_file.md`（递归语法 + 规则边界）、`docs/{zh,en}/faq.md`（子目录源文件未编译）、`docs/{zh,en}/glossary.md`、`tutorial/{zh,en}/basic/03-config.md` + `tutorial/{zh,en}/dev/03-test.md`、`man/ezmk.toml.5`。

---

## 1.4.9 (2026-10-07) — 构建钩子 profile 解析修复 + 按 profile 导出对象归档

> **状态：✅ 已发布（2026-10-07，tag `v1.4.9`；Release run `37591083442` success，7 资产 digest 核对一致、`macos-x64` skipped）** —— 阶段零~四落地；全量 **1137 用例 / 6622 断言 / 4 跳过 / 0 失败**（立项基线 1133/6541）；i18n **418** 键三向一致；`check-man-sync.py` + groff 零告警 + docs-sync 通过。**零命令新增、公共 API 无破坏性变更。** 三渠道：Homebrew tap `d839e9d` / winget PR [#448100](https://github.com/microsoft/winget-pkgs/pull/448100) / pacman `eazymake-1.4.9-1-x86_64.pkg.tar.zst`（sha256 `2f14ce05…`）。

### 构建钩子

- **`ctx.profile` 现在返回解析后的生效 profile**（`src/build.cpp`）：`pre_build` / `post_build` / `on_failure` 三钩子此前只拿到 CLI 原始 `--profile`，未回填 `[compile].default_profile`——无 `-p` 时钩子看到空串而实际按默认 profile 编译。现在解析结果经 `AppliedProfile::active_profile` → `BuildState::active_profile` 传递，与 `project export cmake` 传给 `ezmk-lua` 的值一致；新增共享 `config::resolve_profile_name()`（CLI > default）供 `apply_profile` / `export` / 测试共用，消除重复兜底。
- **行为修正**：依赖 `ctx.profile == ""` 判断“未指定 profile”的既有钩子应改为判断具体文件名。

### 对象归档导出（`[compile.profile.<name>].export_objs`，1.4.9+）

- **新配置项** `export_objs`（bool 或归档路径字符串）：该 profile 构建在编译成功后、链接之前，把项目全部源文件对象打包为单个归档。`true` → 默认 `build/obj_files.zip`；字符串路径的后缀决定格式（`.zip` / `.tar.gz` / `.tgz`），非法后缀配置期报错。
- **实现**（`src/build.cpp` `export_object_archive()`）：临时 staging 只收录本次 `compile_phase` 的对象 → 复用 `util::create_zip` / `create_targz`（1.3.5/1.3.6，原子写）→ 移除 staging。归档条目镜像源码目录结构（`src/main.o`）；因只收录本次对象，已删除源文件的陈旧对象不会残留。
- **默认模板启用**：`ezmk project new`（`write_default_config`）与 `project import` 生成的 `release` profile 默认 `export_objs = true`——`ezmk build --profile release` 即产出 `build/obj_files.zip`；`default_profile = "debug"` 不变，裸构建不导出。
- **i18n**：新增 6 键（`obj_export_written` / `obj_export_failed` / `obj_export_empty` / `obj_export_skipped_outside_root` / `config_err_profile_export_objs_{type,ext}`）→ 412 → **418**。

### 文档

- `docs/{zh,en}/config_file.md`（profile 字段表 + 说明 + 示例 + 钩子 `ctx.profile` 语义）、`docs/{zh,en}/default-create.md`、`docs/{zh,en}/cli.md`、`man/ezmk.toml.5`。
## 1.4.8 (2026-10-04) — 内嵌依赖与 CI 依赖更新

> **状态：已发布（2026-10-04，tag `v1.4.8`；Release run `37165812937` success，7 资产 digest 核对一致，`macos-x64` skipped）** —— 阶段零~五全部落地；全量 **1133 用例 / 6525 断言**，失败集合与立项基线**完全一致**（9 个 `test_integration_git.cpp` 环境性失败：ezmk 生成的 `file:///D:/...` URL 被 MSYS2 git 当 POSIX 路径，与本版无关）；`check-man-sync.py` 通过、groff 4 页零告警、i18n **412** 键三向一致、docs-sync（en↔zh 文件配对）通过。**零功能新增、公共 API 无破坏性变更。**
>
> 来源：1.4.7 发布后的依赖盘点——内嵌库普遍落后上游，CI action 落后 3 个大版本（Node 20 → Node 24 运行时迁移）。

### 内嵌依赖

- **miniz 2.2.0 → 3.1.2**（`src/vendor/miniz*.c` 4 个 + `include/vendor/miniz*.h` 5 个；保持既有 CRLF 与手写 `miniz_export.h` 静态桩）。跨 3.0.x / 3.1.x 两条线，落地了与 ezmk 直接相关的修复：读 zip 头时中央目录偏移溢出、`tinfl_decompress` 的 `code_len==0` 死循环、Windows `mz_utf8z_to_widechar` 缓冲区溢出、`MZ_ZIP_GENERAL_PURPOSE_BIT_FLAG_UTF8` 未设置、MinGW32 Unicode 路径、`miniz_tdef.c` 强制 C++ 编译（本仓用 g++ 编译 `.c`）。相较 2.2.0，解包对外部归档更健壮（`pkg install` 解 zip 的路径）。
- **Lua 5.4.7 → 5.4.9**（32 个 `.c` + 27 个 `.h`）。5.4 线的终版（官网明确不再发 5.4）：修 5.4.7 中的 4 个 bug（含 `Wrong code generation for indices with comparisons`、panic 状态缺失）与 5.4.8 中的 2 个（all-weak 表新元表可骗过 GC 等）。**重新施加 `src/vendor/lua/linit.c` 的 `io`/`os` 移除沙箱补丁**（本仓对 vendor 的唯一本地改动）。Lua 5.5（破坏性变更）不在本版。
- **Catch2 3.8.0 → 3.16.0**（官方 `catch_amalgamated.hpp/.cpp` → `include/vendor/catch2.hpp` / `src/vendor/catch2_impl.cpp`；仅测试依赖，不进 `ezmk` 产物）。

### CI

- `actions/checkout` v4 → **v7**（8 处）、`actions/upload-artifact` v4 → **v7**（2 处）、`softprops/action-gh-release` v2 → **v3**（4 处）；`msys2/setup-msys2@v2` 保持浮点主标签。三者主版本升级的实质是 **Node 20 → Node 24** 运行时（+ESM），入参 schema 未变；`release.yml` 的运行验证随正式发布进行。

### 行为收紧 / 变更

- **Catch2 ≥ 3.16 的 `--order` 默认值从 `decl` 改为 `rand`**：本套件多个 `[lua]` 用例共享进程级 `lua_State`（unrestricted 路径会把 `io`/`os` 载入同一状态），随机顺序下实测 10 个用例失败。`build.sh` 的两个测试调用补 `--order decl`，恢复 3.16 之前的确定性与可复现门槛。
- miniz 3.x 会为 zip 设置 UTF-8 general purpose flag → `project pack --format zip` 的产物字节与 1.4.7 不同（`.sha256` 边车按产物现算，不受影响）；解包对畸形归档更严格。
- `docs/{zh,en}/technical.md` 依赖表版本串同步（Lua 5.4.9 / miniz 3.1.2 + `MZ_VERSION` 11.3.2 / Catch2 v3.16）。

### 测试

- 全量 `bash build.sh test-all`：**1133 用例 / 6525 断言**，失败集合与基线逐一比对且完全一致（9 个 git 集成环境失败，无新增）；`[lua]` 在 `--order decl` 下 110 用例全过。
- 每阶段一次全量回归（miniz / Lua / Catch2 各一次），失败集合逐一与基线比对。

### 已知限制 / 延后项

- `test_integration_git.cpp` 的 9 个用例在本机 MSYS2 环境失败（`file:///D:/...` 被当 POSIX 路径）——环境问题，非本版引入；CI（ubuntu）不受影响。
- `[lua]` 用例的顺序独立性（共享全局 `lua_State`）未重构，本版以 `--order decl` 固定顺序；顺序独立性重构归后续代码质量审计。
- `release.yml` 的 `macos-x64` job 仍用 `macos-13`（官方 2025-09-19 公告该镜像关闭）；该 job 默认由 `ENABLE_MACOS_X64` 跳过，本版未改行为。
- Lua 5.5 与官方仓库 `ezmk-repo` 的 `packages/` 版本更新不在本版范围。

### 明确不做

- 破坏性 API 变更 / 弃用面移除（归 2.0.0）。
- `ezmk-repo` 的包版本更新（分发内容，另立计划）。

### 发布与分发（2026-10-04）

- **Release**：tag `v1.4.8`（`b2903f2`），Release run `37165812937` success（`macos-x64` skipped）；7 资产、digest 与 `assets[].digest` 逐一一致；Linux/macOS tar 含 `man/` 4 页且无 BOM、Windows zip 不含；`ezmk.exe.sha256` 与 `ezmk.exe` digest 一致，产物 `ezmk.exe version` → 1.4.8。
- **CI**：push 触发的 CI run `37166102625` success（Windows / Ubuntu / man pages / zsh completions 全绿，含升级后的 `actions/checkout@v7`）。
- **Homebrew**：tap `3667808244/homebrew-eazymake` commit `e02f45f`（`Formula/ezmk.rb` version 1.4.8 + 真实 digest：macos-arm64 `82d64632…`、linux-x64 `8647c6e6…`）。
- **pacman**：`publish/arch/PKGBUILD` pkgver 1.4.8 + tag 源码 tarball digest `a86e96a4…`；本机 MSYS2 `makepkg -fd` 出包 `eazymake-1.4.8-1-x86_64.pkg.tar.zst`（sha256 `ea9c8839…`；含 `ezmk.exe` / `ezmk-lua.exe` / `_ezmk` / man 4 页，包内 `ezmk.exe version` → 1.4.8）。
- **winget**：`microsoft/winget-pkgs#446349`（3 个 split manifest，`InstallerSha256` = `ezmk-windows-x64.zip` digest `5c49c84c…`；本机 `winget validate` 通过；其 CI 与版主审批为发布后跟进项）。


## 1.4.7 (2026-10-03) — MSVC 工具链支持修复 + 工具链优先级调整

> **状态：已发布（2026-10-03，tag `v1.4.7`）** —— 三阶段全部落地，全量 **1133 用例 / 6541 断言零失败**（基线 1.4.6 收口态 1130/6536，+3 用例 / +5 断言）；i18n 412 键三向一致、man / groff / docs-sync 门槛通过。**公共 API 无破坏性变更**（仅新增 `toolchain::msvc_env` / `util::merge_env`）；唯一“新面”是验证用环境变量 `EZMK_TOOLCHAIN`。
>
> 来源：1.4.6 Q-20 的真实 MSVC 验证发现 **MSVC 支持实际上从未可用**——Build Tools 探测、vcvars 命令引用、MSVC 环境注入三处缺陷使该路径成为死代码。本版把它修好，并落实用户裁定的优先级：**g++/clang++ 优先，MSVC 回退**。

### 修复

- **M-01 Build Tools 探测**：`find_vcvars64()` 的 vswhere 查询补 `-products *`（默认过滤会排除 VS Build Tools，实测无输出），硬编码回退补 `2022\BuildTools`（Program Files 两处）。
- **M-02 vcvars 命令引用**：探测与 `load_msvc_env()` 从 `cmd /c "call \"...\""`（cmd 收到字面 `\"`，探测恒失败）改为 `cmd /c call "..."`；并**剥离 `set` 输出行尾的 CR**——原先每个环境变量值都带尾部 `\r`，使 `TMP` 成为非法路径（cl 报 D8037）。
- **M-03 MSVC 环境注入**：新增 `toolchain::msvc_env()`（进程内缓存一次）+ `util::merge_env()`，把 vcvars 环境注入编译 / 链接 / 归档 / 测试 / 包编译子进程；并按 vcvars 的 `PATH` 解析 **cl.exe / link.exe / lib.exe 的绝对路径**（`CreateProcessW` 只用父进程 `PATH` 查找可执行文件，不看子进程 env block），使 MSVC 无需“开发者命令行”即可工作。
- **M-05 缓存失效**：确认工具链切换（`compiler_version` 变化）使整份缓存失效并补确认用例。

### 行为收紧 / 变更

- **M-04 工具链优先级反转**：探测顺序由“MSVC 优先 → MinGW”改为 **`$CXX`/`$CC` → 系统 g++/clang++ → MSVC 回退**。本机/CI 的 MinGW 工作流不变；装了 Build Tools 的机器不再默认切 MSVC。
- **M-06 显式覆盖**：新增 `EZMK_TOOLCHAIN=gcc|clang|msvc`（大小写不敏感；非法值明确报错；指定但不可用时报错而非静默回退）。`$CXX`/`$CC` 仍最优先。
- MSVC 现在真正可用（此前即便装了 Build Tools 也无法用）；`pkg` 归档命令改用调用方工具链的 archiver（`build_archive_command` 新增 `tc` 参数）。

### 测试

- `test/test_integration.cpp`：新增 3 个用例——`EZMK_TOOLCHAIN` 非法值报错、`=gcc` 用 g++ 构建、`=msvc` 在**含空格路径**构建可执行文件（MSVC 不可用时 SKIP；本机实测运行并通过）。
- `test/test_pkg.cpp`：归档命令断言更新为 MSVCRT 引号后的 `\"lib.exe\" /OUT:`。
- 本机 VS 2022 Build Tools 实测：`cl` 编译、`link.exe` 可执行与 DLL、`lib.exe` 静态库全部成功且产物可运行——**未从开发者命令行启动**。

### 明确不做

- 破坏性 API 变更 / 弃用面移除（归 2.0.0）。
- MSVC 开发者命令行的完整文档重写（仅补“Windows 工具链选择与 MSVC 回退”一段）。


## 1.4.6 (2026-10-03) — 代码质量审计修复（第三轮）

> **状态：已发布（2026-10-03，tag `v1.4.6`）** —— 七阶段全部落地，全量 **1130 用例 / 6536 断言零失败**（基线 1.4.5 发布态 1113/6491，+17 用例 / +45 断言）；严格告警零告警；i18n **412** 键三向一致、man / groff / docs-sync 门槛通过。**公共 API 无破坏性变更，零功能新增。**

### 修复

- **内存/数据完整性（Q-01/Q-02/Q-04）**：`extract_zip` 错误路径对同一 `FILE*` 二次 `fclose`（UB）；`pkg install` 目录/git/仓库目录源**成功**后仍回滚自动安装的依赖（事务提交点现覆盖全部 `Ok` 返回）；`atomic_rename` 复制兜底失败仍删除源文件。
- **编译正确性与确定性（Q-03/Q-19/Q-30/Q-31）**：GCC/Clang 响应文件参数未转义（含空格/引号/结尾反斜杠 → 参数被拆分或宏值静默改变）；目录遍历未排序导致 `-I`/链接顺序依赖文件系统；并行构建对新增文件误报 include 结构变化；仅 `[link.profile.*]` 的 profile 被误判为 unknown。
- **归档与下载健壮性（Q-05/Q-06/Q-22/Q-24/Q-25/Q-26）**：tar size 字段非八进制/溢出绕过越界保护、截断 gzip 被当部分成功；Windows 下载查询/读取失败被当成功、`curl` 缺 `--fail`、URL 末段文件名未净化且临时归档不清理；gzip 头 FEXTRA/FNAME 越界；`create_zip` 改原子写；tar 解包检查 `ofstream` 成败；`mz_deflateInit2`/`CreatePipe` 返回值检查。
- **pkg 事务与 lockfile 校验（Q-11~Q-13/Q-15~Q-18）**：用户取消未向上传播（误计成功并重写 lockfile）；`verify` 漏检缺失产物、header-only git 包绕过 commit 校验；`<pkg>.new` 暂存路径可能误删同名合法包；超长版本串 `std::stoul` 裸抛；注册表/lockfile 写入失败不可见；损坏 `list.json` 被当空注册表覆盖；`pkg info/update` 缺名字校验。
- **watcher 与 workspace（Q-09/Q-10/Q-28/Q-29）**：macOS 补挂失败后重复 `close` 同一 fd；`[workspace.options].stop_on_error` 从不生效；workspace 写回边界（`[workspace]` 无结尾换行）与 `default_jobs` 无上限；Linux inotify `EAGAIN` 被当致命；Windows 清理期未排空 OVERLAPPED。
- **导出/CLI/跨平台（Q-07/Q-08/Q-14/Q-20/Q-21/Q-23/Q-27）**：`--precompiled` 标记在带注释/其它首节的文件里落到根级；`--report` 格式串未转义（POSIX 注入面）；`detect_toolchain` 静态缓存非线程安全；Windows 路径统一 MSVCRT 引用（`quote_windows_arg`/`quote_cli_arg`）；POSIX 重定向临时路径引号化；`toml_quote` 全控制字符转义；`file_write` 目录创建异常不再违背 bool 契约。

### 行为收紧（升级注意）

- 损坏/截断的归档与断流的下载现在**明确报错**，不再静默产生部分结果。
- 损坏的仓库注册表（`list.json`）现在**读取即报错**，不再被当作空注册表（此前下一次 `repo add` 会覆盖并丢失全部登记）。
- `lockfile::verify` 对缺失产物与 header-only git 来源漂移会报 mismatch。

### 测试

- 全量 `bash build.sh test-all`：**1130 用例 / 6536 断言，0 失败**（4 跳过；基线 1113/6491）。
- 每阶段新增定向回归（Q-01/Q-02/Q-03/Q-04/Q-05/Q-07/Q-12/Q-15/Q-17/Q-18/Q-19/Q-22/Q-23/Q-24/Q-25/Q-28）。

### 明确不做

- 破坏性 API 变更 / 弃用面移除（归 2.0.0）。
- Linux/macOS 文件监视真递归（另立版本）。
- `build.cpp` / `pkg.cpp` 全面重构。

## 1.4.5 (2026-10-02) — 生成物格式统一（lockfile / 仓库注册表 JSON 化）

把两个「ezmk 全权生成、用户不该手改」的文件从 TOML 改为 JSON：`ezmk.lock` → **`ezmk.lock.json`**、`list.toml` → **`list.json`**（全局 / 用户 / 项目三作用域），并顺带把这两个仓储里少数**非原子写**的生成物升级为原子写。旧格式**继续可读**，首次成功写入时**自动迁移**（写新文件 → 删旧文件），因此**升级无感、无需手动操作**。**公共 API 无破坏性变更**（只新增函数，`repo::list_toml_path()` 保留为别名）；lockfile 的**字段语义完全不变**（`sha256` 别名继续双写、`version` 仍为 1、`--locked` / `deterministic` 判定逻辑不变）；不放宽也不移除任何弃用面。

### 变更

- **`ezmk.lock` → `ezmk.lock.json`**：`lockfile::save()` 改用 `nlohmann::ordered_json`（`dump(2)` + 2 空格缩进）序列化，形状与旧 TOML 一一对应（`metadata` 对象 + `packages` 数组，键名逐字一致）；`ordered_json` 让字段顺序 = 写入顺序，便于在版本库里 review diff。空的可选字段（`lib_sha256` / `archive_sha256` / `commit`）不写出——"缺失"与"未知"仍是同一件事。
- **`list.toml` → `list.json`**（三作用域）：`save_repo_list()` 写 `{"version": 1, "repos": [...]}`，键名与旧 `[[repos]]` 一致；`type = "local"` 的条目不写 `branch`（读取时回落到 `main`）。
- **原子写**：两个文件此前是直写（`util::file_write`），现在走新增的 `util::atomic_write_text()`（tmp → rename，二进制模式）——半截 lockfile 在 `deterministic = true` 下是致命错误，值得防。`ezmk-workspace.toml` 的写入也收敛到同一实现。
- **缓存签名跟随"当前生效的 lockfile"**：`deterministic = true` 时 lockfile 的**内容**哈希是编译签名的一部分，共三处（`src/build.cpp`、`src/cache.cpp`、`src/pkg.cpp`）——全部改用新增的 `lockfile::active_path()`，不再硬编码文件名。修复的是"某一侧取不到文件 → 签名缺少 lock 段 → 两侧永不等 → 每次构建全量重编"这一缺陷形态（1.4.2 曾修过同类问题）。迁移因换格式改变内容，带来**恰一次**全量重编。
- **注册表读取的安全约束不因回退路径放宽**：两条读取路径（JSON 与旧 TOML）共用同一份入口校验，1.4.2 F-24 的"名字不得逃出缓存树"在旧格式文件上同样生效。
- **zsh 补全**：`_ezmk_repo_names()` 同时识别 `list.json` 与旧 `list.toml`（补全脚本静态安装在用户机上，不随升级自动更新）。`--locked` / `--no-lock` 的补全描述同步改名。

### 迁移

- **无需手动操作**：升级后第一次读取旧文件会给出一条 info（"检测到 1.4.5 之前的 ezmk.lock（TOML）…"），下一次写入（`ezmk pkg install` / `ezmk repo add|remove|update`）即写入新文件并删除旧文件。`ezmk build` 只读校验，**不会**改盘上文件。
- **git 视角**：`ezmk.lock` 的删除 + `ezmk.lock.json` 的新增应在同一次 commit 里完成。请勿继续保留旧文件（双文件共存时以 `ezmk.lock.json` 为准，并对陈旧文件给出警告）。
- **降级注意**：1.4.4 及更早版本只识别 `ezmk.lock` / `list.toml`。回退到旧版本时，`deterministic = true` 的项目会因"缺少 lockfile"报**致命错误**（从版本库里取回 TOML 文件即可），注册表会显示为空（已安装的包不受影响，重新 `ezmk repo add` 可恢复）。

### 新增 API

- `ezmk::lockfile::lockfile_path()` / `legacy_lockfile_path()` / `active_path()`
- `ezmk::repo::repo_list_path()` / `legacy_repo_list_path()`（`list_toml_path()` 保留为旧路径别名，2.0.0 移除）
- `ezmk::util::atomic_write_text()`

### 文档

- `docs/{en,zh}` 7 个文件（`config_file.md` 的 Lockfile 小节整块换成 JSON 示例 + 迁移/降级说明 + 补 `scope` 语义、`repo.md` 注册表 JSON 示例 + 迁移说明、`cli.md`、`technical.md`、`glossary.md`、`pkg.md`、`package-authoring.md`）、`tutorial/{en,zh}/packages/02-version-lockfile.md`、`README.md` / `README_ZH.md`、`man/ezmk.1` 与 `man/ezmk.toml.5`、`.claude/skills` 5 个文件。
- `source` 的文档口径修正为"**来源类型**（`repo` / `url` / `local` / `archive` / `git`），具体来源（仓库名或 URL）在 `source_url`"（与 `src/pkg.cpp` 实现一致）。
- [`plans/2.0.x/removals.md`](docs/plans/2.0.x/removals.md) 登记 **R-03**（旧格式读取回退 → 2.0.0 移除并给明确迁移报错）与 **R-04**（`repo::list_toml_path()` → 2.0.0 删除）。

### 测试

- **全量回归零失败**：`bash build.sh test-all` → **1113 用例 / 6491 断言**（0 失败，4 跳过；基线 1.4.4 发布态 1099/6349 → **+14 用例 / +142 断言**）。
- **双格式对拍（本版关键用例）**：同一份 lockfile 的 TOML 文本与 JSON 文本分别过两条读取路径，`metadata` 6 字段 + 每个 package 的 12 字段**逐字段相等**，并对 `depends_changed` 断言行为一致——任何"只有一个读取器学会的新字段"都会在这里失败。
- **缓存签名用例**：旧 TOML 状态下命中 → 迁移到 JSON 后旧签名失效（**恰一次**重编）→ 按新文件重新签名后再次命中。
- **双读回退 / 迁移写入 / 双文件共存 / 空字段不写出 / 损坏 JSON** 各有用例；注册表侧 F-24 在**两条路径**都有覆盖。
- **夹具纪律**：`test/test_integration.cpp` 的旧 TOML lockfile 夹具**刻意保留**（strict 模式读旧格式的端到端回归，不得"顺手统一"为 JSON）。
- **附加门槛**：`python scripts/check-man-sync.py` 通过；`groff -man -Tutf8 -z -ww` 4 页零告警；i18n **412** 键三向一致；`bash scripts/check-docs-sync.sh` 通过（docs 15/15、tutorial 16/16）。

### 发布门槛

- ⛔ ① 阶段清单全部完成或明确收口 ② 公共 API **无破坏性变更**（纯新增 + 生成物格式）③ 全量测试**零回归**（1113/6491，基线 1099/6349）④ 附加门槛：`check-man-sync.py` / groff 4 页 / i18n 412 键 / docs-sync 全通过。

### 发布（2026-10-02，tag `v1.4.5`）

> **⚠️ tag 曾在同日回退一次（首次发布作废）**：首次定稿 commit `e29ae82` 用 PowerShell（Windows PowerShell 5.1 的 `Set-Content -Encoding UTF8`）改 4 页 man 的 `.TH` 日期时写入了 **UTF-8 BOM**。CI 的 man 静态 lint 抓到（本地 `groff -z -ww` 与 `scripts/check-man-sync.py` 都不报），且实测 `groff -man` 渲染会在标题前多出一行 `ï»¿`——即已发布 tar 包 / pacman 包里的 `man ezmk`（及另 3 页）会带一行乱码。按 workflow §3.5「任一不满足 → 回退 tag 并修复，禁止带病发布」，删除 Release + tag，在修复 commit `65c7af3`（4 页 man 去 BOM，LF 与其他字节不变；本地按 CI 的 6 项 grep 复现全部 0 命中，CI run `36996122783` 全绿）上重建 tag 并**重做三渠道**（产物 digest 全部变化）。**下表 digest / sha 均为回退后的最终产物。**
>
> 根因是流程顺序：首次先建 Release、后查 CI（§3.1 要求在 tag 前确认最近一次 push 的 CI 为绿）。后续发布应把「CI 绿」作为打 tag 的前置检查。

- **版本定稿**：`build.sh` 的 `EZMK_VERSION` fallback 与 `include/ezmk/version.hpp` 置 1.4.5（实测 `./build/ezmk version` → `EazyMake 1.4.5`）；4 页 `.TH` 日期 = 2026-10-02；`docs/{en,zh}/config_file.md` 的 `EZMK_VERSION` 示例与 `README.md` / `README_ZH.md` 的 winget `-Version` 示例同步 1.4.5（对照 1.4.4 发布 commit 先例）。定稿 commit `e29ae82`，定稿后全量 `test-all` **1113 / 6491 零失败**；BOM 修复 commit `65c7af3`。
- **tag / Release（回退后）**：annotated tag `v1.4.5` 指向 `65c7af3`（tag 对象 `68e214d`）已推送；GitHub Release 已重建，`release.yml`（run `36997151873`）**success**——`version` / `linux-x64` / `macos-arm64` / `windows-x64` 全绿，`macos-x64` **skipped**（预期，未设 `ENABLE_MACOS_X64`），产出 **7 个资产**。（首次发布 run `36993548272` 亦为 success，对应已作废的 `e29ae82`。）
- **资产核对**（`gh release download` 全量下载后逐字节核对，与 `assets[].digest` **全部一致**）：
  - `ezmk-windows-x64.zip` `a2b45465e17f0889ca2a4879731cdb31111e048e7083062b3fb91d10f1abcf72`（4890864 字节）
  - `ezmk-linux-x64.tar.gz` `faca50230e13637d90a42078b722760db6f208a87cda580fff24c37b478db813`（5320963）
  - `ezmk-macos-arm64.tar.gz` `66c827702c939bdb42c9e3aa1ebd758f1989970ae4f1470caaff5d89a7a2feca`（2754010）
  - `ezmk.exe` `0b2c4c4a5a71823576fc5adb5df52b4e5df725f8f7af1c88438c04ac43a9c295` / `ezmk-lua.exe` `4bdfdcf2acda9078348a648fd5c70f8ef99f5298e8ce85ffe9d774668319a1a8`，两个 `.sha256` 边车内容与对应 digest 一致
  - **产物内容核对**：linux / macos 压缩包含 `ezmk`、`ezmk-lua`、`_ezmk` 与 **`man/` 4 页**——4 页首 3 字节均为 `2e 5c 22`（`.\"`，**无 BOM**）、`groff -man -Tutf8 -z -ww` 零告警、渲染首行即标题（`EZMK(1)`）、ELF 版本串 `1.4.5`；**Windows zip 仅 `_ezmk` + 两个 exe，不含 `man/`**；下载的 `ezmk.exe version` → `EazyMake 1.4.5`
- **pacman（回退后重做）**：`publish/arch/PKGBUILD` 更新至 v1.4.5（**回退后**源码 tarball digest `0849809f6284596f8ab12036db8d1fde3ce0313076aea0e19046d0e3d0404458`，1985753 字节；codeload 与 archive 两端点字节一致）；本机 MSYS2 MINGW64 `makepkg -fd` 出包 `eazymake-1.4.5-1-x86_64.pkg.tar.zst`（sha256 `fb4980ebb67382f2220ee965b0e18226c3d702a3bb0f2e49dd955f722b450dc4`，`sha256sums` 校验通过），包内 `usr/bin/{ezmk.exe,ezmk-lua.exe}` / `usr/share/man/man{1,5}/` 4 页（makepkg 自动 gzip；**去 BOM 后** groff 零告警）/ `usr/share/zsh/site-functions/_ezmk` 落位，包内 `ezmk.exe version` → **1.4.5**。（首次出包 `25bbabf7…` 对应已作废的 tag。）
- **Homebrew（回退后重做）**：tap `3667808244/homebrew-eazymake` 公式更新至 1.4.5（commit `206a4e4`；macos-arm64 `66c82770…` / linux-x64 `faca5023…` 真实 digest，含 `man1.install` / `man5.install`），仓库副本 `publish/homebrew/ezmk.rb` 同步且内容一致；`brew install` 真机冒烟需 macOS，本机为 Windows，未执行（与 1.4.x 前例一致）。（tap 的首次 1.4.5 commit `09b304c` 已作废。）
- **winget（回退后重做）**：split manifests（`publish/winget/e/ezmk/1.4.5/`，`InstallerType: zip` + `NestedInstallerType: portable`）本机 `winget validate` 通过（「清单验证成功」），已提交 `microsoft/winget-pkgs#445627`；回退后 installer manifest 的 `InstallerSha256` 已更新为 `a2b45465…`（同分支推送，PR CI 重跑），`license/cla` **pass**；`07 Installers Scan` / `08 Installation Validation` / `09 Installer Metadata Validation` 为长跑项（约 5~40 分钟），版主审批为发布后跟进项，不阻塞发布。
- **发布记录**：Release notes 正文见 [`publish/release-notes-1.4.5.md`](res/publish/release-notes-1.4.5.md)。

### 明确不做

- `index.toml`（仓库侧索引，作者手写、生态已固化）、`ezmk.toml` / `ezmk-workspace.toml`（人写配置保留 TOML，`toml++` 依赖不退役）。
- lockfile 字段语义（`sha256` 别名、`version = 1`、`lib_sha256` / `archive_sha256` 分工）——`sha256` 别名的存废仍归 2.0.0 决策（[`plans/2.0.x/removals.md`](docs/plans/2.0.x/removals.md) D-01）。
- `pkg remove` 不重写 lockfile 的既有行为；两处硬编码英文解析失败消息的 i18n 化（留作后续收口）。

---

## 1.4.4 (2026-09-26) — 历史遗留清理（安装器 / 告警 / 工具链卫生）

1.4.3 发布后对仓库做了一次全量「历史遗留」扫描，本版取其中**不需要新功能即可收口**的五类：用户可见缺陷（`install.ps1 -DryRun`）、质量口径缺口（`test/` 编译告警）、仓库卫生（`.gitignore`）、过期承诺（`cli.cpp` TODO）、流程僵尸与未接线检查（`macos-x64` job、`check_docs_sync`）。**零功能新增、零 CLI 行为变更、零配置语义变更、公共 API 无破坏性变更**；不放宽也不移除任何弃用面（`[test].flags` / `ezmk utils cc` 等留 2.0.0）。

### 修复

- **`install.ps1 -DryRun`（M-01）**：README 与脚本 comment-based help 都记载 `-DryRun` 可预览，实际必然中止——`Main` 在 dry-run 下把 `$tempDir` 留空，`Invoke-BinaryDownload` 首行 `Join-Path $DestDir …` 抛 `ParameterArgumentValidationErrorEmptyStringNotAllowed`，在 `$ErrorActionPreference = "Stop"` 下退出码 1、且在打印任何 `[DRY RUN] Would …` 之前。改为**两种模式都计算展示路径、仅非 dry-run 创建目录**；`Test-DryRun` 分支前移到 `Register-OfficialRepo` / `Preinstall-OfficialUtils` / `Confirm-Installation` 三处 `Test-Path $ezmkBin` 早退之前（dry-run 下目标二进制必然不存在，原先会误报「跳过」），并让校验预览走 `Test-Checksum` 的 dry-run 分支；`Invoke-BinaryDownload` 补空 `DestDir` 断言。行为契约：`-DryRun`（含 `-Version <tag> -DryRun`）**退出码 0、零副作用、零网络、完整打印计划**；真实安装的路径 / 顺序 / 文案零变化（dry-run 分支在非 dry-run 下均为不可达）。
- **Windows CI 冒烟锁定（M-07）**：`ci.yml` windows job 新增 `shell: pwsh` 步骤 `install.ps1: -DryRun smoke`，断言退出码 0、目标目录**未被创建**、输出含 `Would download to` / `Would install` / `Would add to user PATH` / `Would run` 关键行——防止预览契约再度悄悄退化。

### 卫生

- **`test/` 7 条编译告警清零（M-02）**：`test_build.cpp:73` 补齐 `BuildOptions` 聚合初始化（C++17 位置初始化，不用 C++20 designated initializers，避免重蹈 1.4.2 F-10）；`test_cache.cpp:711` 的 `//` 注释行尾反斜杠改写（`-Wcomment` 续行）；`test_integration.cpp` 四处 `const std::string&` 循环变量改 `std::string_view`（`-Wrange-loop-construct`，并补 `<string_view>`）；删除 `test_lua.cpp` 已无调用点的 `lua_dostring_safe`。严格旗标（`-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2`）下**首方代码（`src/` + `include/ezmk/` + `test/`）零告警**，剩余告警全部来自 vendor（Lua computed goto 与 `-Wformat-nonliteral`）。
- **`.gitignore`（M-03）**：删除对已跟踪文件无效的 `plan.md`、`include/ezmk/version.hpp` 两条与已不存在的 `stdout_in_linux_vm.txt`，去重 `.claude/*` + `!.claude/skills/`，按「生成物 / 构建产物 / 本地临时·工具桥 / IDE·OS」分组重排；`git check-ignore` 复核 `plan.md`/`version.hpp` 不再命中，生成物与 `.dsh/` 仍被忽略。
- **过期 TODO（M-04）**：`src/cli.cpp` 的「完整防御归 1.2.0（TODO）」（1.2.0 早已发布）改为不挂版本的已知限制——OS 不会传入含嵌入 NUL 的 argv，故无需防御，明确它不是待办；全仓扫 `归 1.` / `将在 1.` / `TODO(1.` / `待 1.` 无其余命中。历史溯源注释（如 `// 1.2.0-dev.11: …`）按要求保留。

### CI 与发布流程

- **`release.yml` 的 `macos-x64` 默认跳过（M-05）**：加 `if: vars.ENABLE_MACOS_X64 == 'true'`。该 job 声明 `runs-on: macos-13`，而 free tier 长期不分配该 runner，常驻会让**整轮 Release 长期 `queued`**（v1.2.x~v1.4.3 均如此，24h 后被取消），发布者与 `gh run watch --exit-status` 都被假信号干扰。未设变量 → skipped，run 正常结束；需要 Intel 包时把仓库变量设为 `true`。资产集合不变（本就无 x64 资产）。
- **docs-sync 接入 CI（M-06）**：ubuntu job 在 man 漂移闸门之后新增 `Docs: en/zh file parity` → `bash scripts/check-docs-sync.sh`（秒级；当前 `docs` 15/15、`tutorial` 16/16）；`CONTRIBUTING.md` 把该检查从人工清单改为「CI 已接线、本地可预检」，并把 windows `-DryRun` 冒烟写入测试说明。

### 文档

- `.claude/skills/ezmk-publish`（§2.3 + 坑位表 #9）、`publish/homebrew/ezmk.rb` 头部注释、`.claude/skills/ezmk-workflow` §3.3 同步「`macos-x64` 默认 skipped，需要时开 `ENABLE_MACOS_X64`」口径；`plans/1.4.x/README.md`、`plans/README.md`、根 `plan.md` 状态与索引更新。

### 测试

- **全量回归零失败**：`bash build.sh test-all` → **1099 用例 / 6349 断言**（0 失败，4 跳过）。文档记录的 1.4.3 基线为 1099/6348；把 `test/` 回退到 1.4.3 状态在本机复跑同样得到 **6349**（4 跳过：2 个符号链接相关、2 个网络相关集成用例），即 ±1 来自运行环境的条件断言，**非本版引入**；本版用例数与断言数均未改变。
- **严格旗标零告警**：`CXXFLAGS='-std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2' bash build.sh test` → 首方代码 0 告警（唯一非 vendor 命中为 `test_workspace.cpp:301` 的 Catch2 运行期 `WARN`，刻意保留）。
- **附加门槛**：`python scripts/check-man-sync.py` 通过；`groff -man -Tutf8 -z -ww` 4 页零告警；i18n **406** 键三向一致（`scripts/check-i18n.py`）；新增 docs-sync 检查本地通过（`docs` 15/15、`tutorial` 16/16）。

### 已知限制 / 明确不做

- `locale/zh-TW.json` 的未译键补齐（变体继承是既定设计，缺键回落基础语言）、`[install].sharedir`（新功能或 2.0.0 决策项）、2.0.0 弃用面与兼容垫片（见 [`plans/2.0.x/removals.md`](docs/plans/2.0.x/removals.md)）、本地残留文件清理（未被跟踪，不属仓库内容）、`test_file_watcher.cpp` 的 7 处环境相关 SKIP、`test_workspace.cpp:301` 的运行期 `WARN`——均不在本版（详见 [`plans/1.4.x/1.4.4.md`](docs/plans/1.4.x/1.4.4.md) §3.8）。

### 发布门槛

- ⛔ ① 计划清单全部完成或明确收口 ② 公共 API **无破坏性变更**（唯一 CLI 相关改动是源码注释）③ 全量测试**零回归**（基线 1.4.3 发布态 1099/6348）④ 附加门槛：`check-man-sync.py` 通过、`groff` 4 页零告警、i18n 406 键三向一致、新增 docs-sync CI 步通过。

### 发布（2026-09-26，tag `v1.4.4`）

- **版本定稿**：`build.sh` 的 `EZMK_VERSION` fallback 与 `include/ezmk/version.hpp` 置 1.4.4（实测 `./build/ezmk version` → `EazyMake 1.4.4`）；4 页 `.TH` 日期 = 2026-09-26；`docs/{en,zh}/config_file.md`（`EZMK_VERSION` 默认值 / lockfile `generated_by`）与 `README.md` / `README_ZH.md` 的 winget `-Version` 示例同步 1.4.4（对照 1.4.3 发布 commit 先例）。
- **tag / Release**：annotated tag `v1.4.4` 已推送；GitHub Release 已发布，`release.yml`（run 36236733247）**success**，产出 **7 个资产**——`ezmk-windows-x64.zip` / `ezmk-linux-x64.tar.gz` / `ezmk-macos-arm64.tar.gz` + 独立 `ezmk.exe` / `ezmk-lua.exe` 与各自 `.sha256` 边车。
- **`macos-x64` 默认跳过已在生产验证（阶段五成果）**：该 job 在本次 run 中为 **skipped（0s）**，整轮 run 正常结束——v1.2.x~v1.4.3 的 Release run 均因该 job 排队 24h 后被取消（`cancelled 24h0m6s`），本版起 `gh run watch --exit-status` 才真正代表发布结果。
- **资产哈希**（取 `assets[].digest`，与本地下载逐一核对**逐字节一致**）：`ezmk-windows-x64.zip` `06115d53a7278ca257db69a6dcb64520f44f65e467bae1f07f919d927157314e`、`ezmk-linux-x64.tar.gz` `8b8f9d5c4265fa438fc68a963a78a16f9f7ac49f7f984e8e30704d68d0b9eead`、`ezmk-macos-arm64.tar.gz` `5048221f9310064d67a1fc25496821d2205c0186320c505e056d0cbd626ec9b7`、`ezmk.exe` `442ec5d9ac82f828a8fb5baac08942facb435bd30e399a0883286f90558dbe3c`、`ezmk-lua.exe` `1b0f92761bfa12c16a8f468145be592ccc0b6b046c3be9b84c5f05b2211f9ff2`
  - 两个 `.sha256` 边车内容与对应资产 digest 一致（`install.ps1` 依赖该边车）。
  - **产物内容核对**：linux / macos 压缩包含 `ezmk`、`ezmk-lua`、`_ezmk` 与 **`man/` 4 页**（tar 内 `groff -man -Tutf8 -z -ww` 零告警；ELF 版本串 `1.4.4`）；**Windows zip 仅 `_ezmk` + 两个 exe，不含 `man/`**（与设计 §3.7/§3.8 一致）。
- **pacman**：`publish/arch/PKGBUILD` 更新至 v1.4.4（源码 tarball 真实 digest `bd52470ce9825ae7bd2541125bd61a8c4a6baf604f603e55354481f9dbad5b3a`，1949019 字节；codeload 与 archive 两端点字节一致）；本机 MSYS2 MINGW64 `makepkg -fd` 出包 `eazymake-1.4.4-1-x86_64.pkg.tar.zst`（sha256 `1f67b69b243d941c4fa6781c9d7fe43b035c004d61dcc8b6600c10686dcf0fc8`），包内 `usr/bin/ezmk.exe` / `ezmk-lua.exe` / `usr/share/man/man{1,5}/` 4 页（makepkg 自动 gzip）/ `usr/share/zsh/site-functions/_ezmk` 落位，包内 `ezmk.exe version` → **1.4.4**（源 tarball 下载一度被重置，改用已验证的本地 tarball 预置后 `sha256sums` 校验通过）。
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.4.4（commit `1128c8b`；macos-arm64 `5048221f…` / linux-x64 `8b8f9d5c…` 真实 digest，含四条 `man1.install` / `man5.install`），仓库副本 `publish/homebrew/ezmk.rb` 同步且内容一致；`brew install` 真机冒烟需 macOS，本机为 Windows，未执行（与 1.4.x 前例一致）。
- **winget**：split manifests（`InstallerType: zip` + `NestedInstallerType: portable`，`InstallerSha256` = `06115d53…`）本机 `winget validate` 通过（「清单验证成功」），已提交 `microsoft/winget-pkgs#441646`；CI 校验 + 版主审批为发布后跟进项，不阻塞发布。
- **发布记录**：Release notes 正文见 [`publish/release-notes-1.4.4.md`](res/publish/release-notes-1.4.4.md)。

---

## 1.4.3 (2026-09-19) — 离线 man 手册 + 防漂移闸门

为 `ezmk` 补上 Unix 惯例的离线手册：手写 man 页 + 构建期防漂移校验 + 三渠道分发。**零 CLI 行为变更、零功能新增、公共 API 无破坏性变更**（唯一 CLI 相关改动是 `ezmk help` 末行新增一行 See also 文案）。

### 新增

- **手册页（`man/`，手写 roff，共 4 页）**：`ezmk(1)`（12 节：命令表、选项组、scope flags、28 个简写、GNU 选项语法、环境变量、退出码、FILES、SEE ALSO）、`ezmk.toml(5)`（13 个小节字段表 + 版本约束 + 确定性构建 + 示例）、`ezmk-workspace.toml(5)`（`[workspace]` / `[workspace.options]` 字段表、成员依赖与产物注入规则）与 `ezmk-lua(1)`（独立钩子运行时：选项、`run(ctx)` 契约、无沙箱环境的边界与退出码）。仅英文，定位为"精简速查"，细节仍以 `docs/` 为准。
- **防漂移闸门 `scripts/check-man-sync.py`（零依赖 Python 3）**：从 `src/cli.cpp` / `src/config.cpp` / `src/workspace.cpp` / `src/ezmk_lua_main.cpp` / `src/*.cpp` 提取长/短选项、简写、顶层别名、命令、环境变量、配置键、workspace 键与 `ezmk-lua` 选项，与 4 份 man 双向比对；含"提取基线断言"（提取数低于基线即失败并提示更新提取器），环境变量做三分法（文档化 / 内部 / 未归类即失败）。`CONTRIBUTING.md` 新增「Man pages」流程。
- **CI 闸门**：ubuntu job 增装 `groff man-db`，新增静态 lint（`groff -z -ww` + CRLF / 未转义 `-` / 裸 `^`~` / 宏参数 `\\` / `\"` / 标签内裸引号 6 条 grep 陷阱）与 CLI 漂移检查，插在构建前快速失败；新增 `man pages (1.4.3)` job（渲染 4 页 + 分发断言 + 安装冒烟：临时 `PREFIX` 后 `man ezmk` / `man 1 ezmk-lua` / `man 5 ezmk.toml` / `man 5 ezmk-workspace.toml` 均可命中）。
- **三渠道分发**：`install.sh` 安装 4 页到 `$PREFIX/share/man/man{1,5}`（新增 `EZMK_NO_MAN=1` 跳过，非标准前缀打印 `MANPATH` 提示）；`publish/arch/PKGBUILD` 四条 `install -Dm644 man/…`；Release 的 linux-x64 / macos-arm64 资产含 `man/`（Windows zip 不含），`publish/homebrew/ezmk.rb` 经四条 `man1.install` / `man5.install` 安装。

### 行为变更

- **`ezmk help` 末行新增 See also**：`See also: man ezmk (man 5 ezmk.toml for the config file)`（新 i18n 键 `help_see_also_man`，405 → 406 键，en / zh 双语，`zh-TW` 按变体惯例继承）。非公共 API，无需迁移。

### 文档

- `README.md` / `README_ZH.md`（安装选项表与自定义说明补 `EZMK_NO_MAN`）、`docs/{en,zh}/cli.md`（安装节补手册页位置、环境变量表补 `EZMK_NO_MAN`）、`docs/{en,zh}/technical.md`（新增 Man Pages 一节：路径、三渠道、`MANPATH` 提示、离线定位、防漂移）、`CONTRIBUTING.md`（man 改动流程 + `.TH` 日期随发布 commit 更新）。

### 已知限制

- **仅英文**：man 不做 i18n（`EZMK_LANG` 不影响手册页）；`man/zh_CN` 等多语言留待后续评估。
- **Windows 无 man**：原生 Windows 无 `man` 命令，`install.ps1` 与 Windows 压缩包不含手册页；MSYS2 用户经 `install.sh` 获得。
- **无 `ezmk man` 子命令**：CLI 面保持不变。

### 发布（2026-09-19，tag `v1.4.3`）

- **版本定稿**：`build.sh` 的 `EZMK_VERSION` fallback 与 `include/ezmk/version.hpp` 置 1.4.3（dev 阶段保持 1.4.2 的补丁惯例）；4 页 `.TH` 日期 = 2026-09-19；定稿后复跑全量 **1099 用例 / 6348 断言零失败**
- **tag / Release**：annotated tag `v1.4.3` 已推送；GitHub Release 已发布，`release.yml` 产出 **7 个资产**——`ezmk-windows-x64.zip` / `ezmk-linux-x64.tar.gz` / `ezmk-macos-arm64.tar.gz` + 独立 `ezmk.exe` / `ezmk-lua.exe` 与各自 `.sha256` 边车（`macos-x64` 仍无资产——`macos-13` runner 在 free tier 长期不分配，与 1.2.x ~ 1.4.2 相同）
- **资产哈希**（取 `assets[].digest`）：`ezmk-windows-x64.zip` `32012a279b5400ae2b624ef5238422591eabff3209383d954b448d9afcfe05d4`、`ezmk-linux-x64.tar.gz` `72b5ec018774835c708c46397917ae980ce80dd055013b3a82761cab66085466`、`ezmk-macos-arm64.tar.gz` `b82608f27e26d6db43b09b7fa25bee174ba05c45d8dfad435442ea1e7545816a`、`ezmk.exe` `e85aad74853add2d9b496b0a09227c092a088c046187ab234054532030ae0248`、`ezmk-lua.exe` `1665589d110d998a8bbb412671261f1a9b3f9fd91019615ff0d8474c6a91ea9b`
  - 一致性核对：三个压缩包完整下载后本地 sha256 与 API digest **逐字节一致**；两个 `.sha256` 边车内容与对应资产实际 digest 一致（`install.ps1` 依赖该边车）
  - **产物内容核对（本版新增项）**：linux / macos 压缩包含 `ezmk`、`ezmk-lua`、`_ezmk` 与 **`man/` 4 页**（tar 内 `groff -man -Tutf8 -z -ww` 零告警；按 formula 的 `man1.install`/`man5.install` 落位后 `man 1 ezmk` / `man 1 ezmk-lua` / `man 5 ezmk.toml` / `man 5 ezmk-workspace.toml` 全部命中；tar 内 ELF 含版本串 `1.4.3`）；**Windows zip 仅 `_ezmk` + 两个 exe，不含 `man/`**（与设计 §3.7 一致）
- **pacman**：`publish/arch/PKGBUILD` 更新至 v1.4.3（源码 tarball 真实 digest `0ab1488d1a0139122743872ae59023c9f255f0610b987cf6486e1a3dad42da30`，codeload 与 archive 两端点字节一致、1924119 字节）；本机 MSYS2 MINGW64 `makepkg -fd` 直接拉取 v1.4.3 tag 源码出包 `eazymake-1.4.3-1-x86_64.pkg.tar.zst`，包内 `usr/bin/ezmk.exe` / `ezmk-lua.exe` / `usr/share/man/man{1,5}/` 4 页（makepkg 自动 gzip）/ `usr/share/zsh/site-functions/_ezmk` 落位，`ezmk.exe version` → **1.4.3**，包内 man 页 `MANPATH` 命中 4/4
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.4.3（macos-arm64 `b82608f2…` / linux-x64 `72b5ec01…` 真实 digest，含四条 `man1.install`/`man5.install`；仓库副本 `publish/homebrew/ezmk.rb` 同步），线上内容与仓库副本 sha256 **逐字节一致**
- **winget**：split manifests（`InstallerType: zip` + `NestedInstallerType: portable`，`InstallerSha256` = `32012a27…`）已提交 `microsoft/winget-pkgs#437604`；本机 `winget validate` 通过（「清单验证成功」），`license/cla` 已 pass；PR 的 **8 项 Azure 校验全部通过**（含 `Installation Validation` 32m30s），**已获版主批准并合并**（标签 `Moderator-Approved` + `Publish-Pipeline-Succeeded`，上游 `manifests/e/EazyMake/EazyMake/1.4.3/` 三文件已在 master）——`winget install EazyMake.EazyMake` 自此安装 1.4.3（1.4.2 的 `#434086` 亦已合并）
- **安装器回归**：`install.sh` 以 `EZMK_REF=v1.4.3` + 临时 `PREFIX` 实跑——克隆 tag → 构建 → 安装成功，`ezmk version` → **v1.4.3**，4 页 man 落位 `$PREFIX/share/man/man{1,5}` 且 `man` 四页全部命中，非标准前缀的 `MANPATH` 提示按预期打印（本机 `github.com:443` 当时不可达，clone 传输层以本地 bare 镜像替代，其余流程未改动）；`install.ps1` 的下载路径受同一网络问题未能端到端复跑——已改用 `gh release download` 完整取回 `ezmk.exe` / `ezmk-lua.exe`（12702064 / 12629349 字节）并核对本地 sha256 与 `assets[].digest`、`.sha256` 边车三者一致
- **三渠道收口**：Release 资产（含 `man/`）→ Homebrew tap / pacman 出包 / winget 上线 **全部完成，无遗留跟进项**
- **文档补记（发布后）**：`README.md` / `README_ZH.md` 与 `docs/{en,zh}/cli.md` 的安装节补 **winget** 渠道（此前只在开发向的 `ezmk-publish` skill 中记录），使用户文档与三条分发渠道一致

---

## 1.4.2 (2026-09-13) — 代码质量审计修复（第二轮）

1.4.1 发布后对 v1.4.1 全量代码的**六路并行逐行审计 + 独立核查**的修复落地（对照 1.4.0-dev.6 / 1.3.6 审计收口先例）。审计覆盖 `src/` 全部首方模块，结论：无 zip-slip / SHA 绕过 / 可利用内存破坏（除 F-01 一处 Lua UB），但发现 5 项 P0（崩溃 / 缓存正确性失效）、10 项 P1、7 项 P2、8 项 P3、6 项 P4 与一批低危健壮性问题（F-37 组）。本版把 P0~P4 全部落地，低危项择优随附、余者明确延后。**零功能新增、公共 API 无破坏性变更**（纯缺陷修复 + 内部签名调整；破坏性变更仍仅归 2.0.0）。

### 崩溃 / 正确性（P0）

- **Lua 报错对象 UB（F-01，src/lua_api.cpp）**：`lua_tostring` 对非字符串错误对象返回 `NULL`（`error({...})` / `assert(false, {...})` / `error(42)`），11 处报错路径直接 `std::string(lua_tostring(L,-1))` → 崩溃。统一走安全的 `error_message()` 提取：数字保留文案、其余降级为 `unknown Lua error`，栈形态与 pop 次数不变。另修 `init()` 预扩 Lua 栈（4096 槽）——json ↔ Lua 递归期间 Lua 栈重分配会堆损坏（≥36 层嵌套必崩，基线预存缺陷）
- **`workspace watch` 成员饿死（F-02，src/workspace_build.cpp）**：`run_watch` 原用固定 `jobs` 大小的线程池投递全部成员，成员数 > jobs 时后续成员永不启动，Ctrl+C 后还会从队列拉起新 watcher。改为**每选中成员一个 `std::thread`**（层序仅定启动次序）
- **MSVC 依赖跟踪失效（F-03，src/cache.cpp）**：`/showIncludes` 注解改从 `res.out` 解析（原先读 stderr → MSVC 依赖集恒空、头文件改动永不失效）；`parse_show_includes` 本地化无关化（en / zh-CN 半/全角前缀 + 「冒号后为路径形态」兜底，普通诊断行不误吞）。**首次修复后 MSVC 缓存全量重编一次属预期**
- **`--locked` 哈希语义冲突（F-04，src/lockfile.cpp / pkg.cpp）**：`LockedPackage` 拆分 `archive_sha256`（安装源归档，`--locked` 重装校验）与 `lib_sha256`（产物哈希，verify 用），`sha256` 保留为 `lib_sha256` 的旧别名；安装时写 `.ezmk-archive-source` 标记（url/local/repo + 归档哈希）。此前两侧共用一个字段，编译型包的 `--locked` **必然失败**；旧 lockfile 无新字段仍可解析（lockfile `version` 保持 1）
- **watcher 静默死亡（F-05，src/file_watcher.cpp / main.cpp）**：新增 worker 错误通道（`worker_error_` + 消息），`run()` 观测到 worker 死亡即告警返回；`ezmk watch` 等待循环改为等「SIGINT 或 watcher 自行结束」，异常结束打印 `file watcher stopped unexpectedly; leaving watch mode` 并 **exit 1**（此前界面看似在监视、实际无任何监视）

### 语义 / CLI / 导入（P1）

- **`[test].framework` 缺省（F-06，src/config.cpp）**：缺省值未归一化，与分发处的大写比较不一致 → 省略该键的 `ezmk test` 必然 fatal。`parse_test` 与分发处统一 `normalize_lang`
- **`import` 的 `add_library`（F-07，src/import.cpp）**：关键字感知收集源码（跳过 `STATIC`/`SHARED`/`INTERFACE`/`MODULE`/`EXCLUDE_FROM_ALL`/`ALIAS`/`IMPORTED` 等），无关键字默认 `static`（原为 executable），`INTERFACE` → header-only，`MODULE` → shared + TODO
- **`import` 未求值条件反转（F-08）**：`else`/`elseif` 对 `nullopt`（条件不可求值）帧保持跳过并加 TODO——原先 `value_or(false)` 取反会把未知分支当作真而采纳
- **`--disable-cache` 未真正全停（F-09，src/build.cpp）**：既不写缓存对象也不合并 record 条目，并保存**空** record（逃离坏增量状态）；此前会静默写回缓存，反而为下一次构建重新武装缓存
- **C++17 标准性（F-10）**：`TestRunContext` 去 C++20 designated initializers（改逐成员赋值），`-std=c++17 -Wpedantic` 下不再依赖 GCC 扩展
- **`ezmk test` 链接缺依赖包（F-11）**：抽出 `collect_package_archives` 供 build/test 复用，`run_tests` 链接纳入依赖包归档 + link flags/dirs/system targets（复用 `prepare_build_state` 解析）
- **子目录调用相对路径（F-12，src/util.cpp）**：新增 `resolve_relative_paths`/`resolve_relative_path_flags` 与 `cwd_is`；`link_dirs` 及 `-I`/`-L`/`-include`/`-isystem`（MSVC `/I`、`/LIBPATH:`）按项目根绝对化——子目录调用安全，项目根调用命令行保持字节不变
- **`clean -w` spec 错位（F-13，src/cli.cpp）**：重定向首轮解析对齐 `workspace_cmd_spec()`（工作区专属 flag 复活专用拒绝分支，不再是 `unknown option`）
- **位置参数（F-14）**：`project install/pack/test` 补 `reject_positionals`
- **Windows 参数装配（F-15，src/util.cpp / main.cpp）**：新增 `quote_windows_arg`（MSVCRT 规则）/`quote_cli_arg`（平台分派），`run_executable` 与 workspace `run_member` 的 `--report` 值改用——原先 POSIX `escape_shell_arg` 会把 Windows 路径反斜杠翻倍并保留 `$`/反引号
- **`ezmk example` 解析（F-16）**：从 index 2 起按 spec 解析（唯一单层命令组）：`-h/--help` 打印用法 + 示例列表、`-o/--output <dir>`、名称作唯一 positional、`list` 拒多余参数、`output_dir` 缺省 `"."`
- **watch 失败文案（F-17）**：新增 i18n 键 `watch_watching`（en/zh/zh-TW），watch 构建失败路径不再打印 `Build succeeded.`

### pkg / repo / lockfile（P3）

- **repo 路径信任边界（F-23，src/repo.cpp）**：新增 `util::is_path_within`，`index.toml` 的 `file` 与 `[platform]` 前缀必须位于 repo 目录内（add 与 `read_pkg_from_index` 双侧），`repo update` 拉取后重跑校验
- **repo 名字校验（F-24）**：`repo remove/update/info` 入口 `validate_pkg_name`；`load_repo_list` 跳过名字不安全的条目（手改 `list.toml` 不能借 `cache_dir/name` 逃逸后 `remove_all`）
- **preinstall 钩子 cwd（F-25，src/pkg.cpp）**：改到存在的暂存包根（原用尚未创建的 `dest_dir/pkg_name` → 全新安装必然失败）；`-y`/非交互下不再打开编辑器
- **lockfile `platform` 字段（F-26）**：新增 `toolchain::platform_key`（三元 + 二元），lockfile 按真实 `os_arch_toolchain` 写入（原恒写 `windows_x86_64_*`）
- **预发布平局 tie-break（F-27）**：新增 `compare_version_precedence`（核心版本相等时 release 优先，预发布之间字典序），repo 选择与 update 的 up-to-date 判定均改用——消除 `index.toml` 条目顺序依赖（`1.0.0-rc.1` 不再遮蔽 `1.0.0`）
- **lockfile verify 盲点（F-28）**：header-only 校验 `include/` 清单哈希（新增 `payload_manifest_hash`，写入侧同步 pin）、git 源校验 `.ezmk-git-source` 与 commit 一致、无哈希条目告警而非误判
- **`pkg update` 流程（F-29）**：`-y/--yes` 透传；`install` 返回三态 `InstallOutcome{Ok,Cancelled}`，`update_all` 分别计数（取消不计 updated）并在失败时 **exit 1**
- **`update_all` 回滚（F-30）**：迭代前快照包名（install 会重命名交换目录）；自动安装的依赖纳入事务记录，最外层失败/取消时 best-effort 回滚；`is_url` 仅在存在明确 scheme 时判定为 URL（不存在的本地路径不再被拼成 `https://`）；URL 下载临时名改为唯一名

### Windows / 路径 / 编码（P2）

- **窄 API 非 ASCII 乱码（F-20）**：统一 UTF-8 ↔ UTF-16（CP_UTF8）转换层 `utf8_to_wide`/`wide_to_utf8`；`run_command` 改 `CreateProcessW` + 宽 cwd/环境块（配 `CREATE_UNICODE_ENVIRONMENT`，缺它会报 `ERROR_INVALID_PARAMETER 87`）；`get_exe_dir` 改 `GetModuleFileNameW`；file_watcher 的 `CreateFileW`/事件名改真转换（原为逐字节强转）；miniz zip 改自开宽路径 `FILE*` + `*_cfile` API
- **MSVC 标准映射（F-21，src/toolchain.cpp）**：`-std=` 移出映射表改由 `map_std_value` 归一化——不再输出非法的 `/std:c++98`、`/std:c++11`，`c++03`→`c++14`，`c++23`/`c++26`/`c++2a`→`latest`，`gnu*` 剥前缀 + 新增 `FlagTranslation::warnings`（告警「MSVC 无 GNU 方言」）
- **MSVC 工具链探测（F-22）**：改 `cl /Bv`（exit 0 + banner 版本解析），弃「裸 cl exit==0」判据（无输入时 cl 按 D8003 非零退出，已装 MSVC 会被判为不可用）

### watcher / workspace 文件层（P4）

- **目录消失补挂（F-31，src/file_watcher.cpp）**：运行中目录消失 → 每 2 秒修复轮询（Windows 重开句柄重挂 IOCP 读 / Linux 清理 `IN_IGNORED` 的 wd 映射后重 `add_watch` / macOS 标记 lost 后重开 fd 重注册），每次丢失仅一次告警、恢复后 info 提示
- **自触发重建（F-32）**：flush 前真实 `fs::exists` 过滤（删除事件不再触发重建）+ `add_ignore_prefix`/`add_ignore_suffix` API（事件侧与 flush 双重过滤）；`main.cpp` 注册忽略 `build/`、`.ezmk/` 前缀与 `.o`/`.d`/`.tmp` 后缀
- **members 数组拼接（F-33，src/workspace.cpp）**：改为 TOML 感知定位数组结尾（跟踪字符串/转义/`#` 注释/括号深度）——多行数组、注释内 `]`、成员名内 `]` 不再截断文件；数组后同行尾注释保留（CRLF 下剔除尾 `\r`，不拼出 `\r\r\n`）
- **符号链接环（F-34）**：`scan_dir` 维护已访问 canonical 目录集合，自指/祖先符号链接环终止并计入 skipped（新增键 `workspace_scan_skip_loop`）
- **校验顺序依赖（F-35）**：`validate_ws_deps` 失效传播迭代至不动点；`topo_layers` 的 unresolved 分支改为可解释的成员错误（`workspace_err_dep_invalid`/`workspace_err_dep_unknown`），不再是 `internal error`
- **macOS kevent 槽（F-36）**：注册/事件数组按监视数动态分配（去固定 32 槽截断/溢出）

### 低危随附（F-37 组，择优）

- **时间戳线程安全**：新增 `util::iso_time_now` / `local_time_string`（`localtime_r`/`localtime_s`），替换 cache/repo/import/pkg 四处重复的 `std::localtime`——共享静态 `std::tm` 在 `-jN` 下可被并发格式化而撕裂；越界 `time_t` 返回空串而非解引用空指针
- **POSIX `run_command` 双 `close`（src/util.cpp）**：父进程原先在 fork 后与函数末尾各 `close` 一次同一对 fd（`-jN` 下第二次可能关掉被其它线程复用的描述符），改为只在 fork 后关闭一次
- **超时杀进程组**：带超时的命令在子进程 `setpgid` 自成进程组，超时改 `kill(-pid, SIGKILL)`（回退单杀）——此前只杀 `sh`，`sh -c "a | b"` 的孙进程存活并继续持有输出临时文件
- **`get_home_dir` 策略**：Windows 仅接受**原生** `HOME`（MSYS2 导出的 `HOME=/home/<user>` 会让用户级安装落到「当前盘符:\home\<user>\.local\ezmk」——静默写错目录），POSIX 风格 HOME 回退 `USERPROFILE`；POSIX 侧 HOME 缺失时改用 `getpwuid` 而非 `/tmp`
- **cache record 版本校验**：`record.json` 的 `version` 高于本版本支持（2）时整份忽略并告警（`cache_record_newer`，en/zh）——降级后只信任部分字段可能跳过必要重建
- **`pack --precompiled` 标记拼接（src/build.cpp）**：新抽出可单测的 `inject_precompiled_marker`——按文件自身行尾插入整行（CRLF 项目不再混行尾、`[project]` 为末节时保留分隔换行）；项目已声明 `precompiled = true` 时不再重复注入（重复键会使安装侧 TOML 解析失败）
- **scaffold 写失败检查（src/project.cpp）**：`ezmk project new` 的 5 处 `file_write` 结果原先被忽略，磁盘满/只读目标会留下残缺骨架并照样打印「项目已创建」；现统一 `util::fatal`
- **打包体积上限（src/util.cpp）**：`collect_stage_entries` 按 `file_size` 预检 + 累计校验 1 GiB（与解压侧上限一致），超出给出明确错误——否则 `ezmk pack` 会产出 ezmk 自己都装不上的包
- **进度序号（src/build.cpp）**：并行编译的 `[n/total]` 序号改在**完成**时取号（原先在任务启动时取号，源文件数 > 并行度时序号倒跳，像是丢失/重复了工作）

### 测试

- 全量回归：**1099 用例 / 6342 断言零失败**（1.4.1 发布态基线 1020/5970，**+79 用例 / +372 断言**；5 跳过为既有环境限制——符号链接不可用与 MSYS2 GCC 无法在非 ASCII 路径创建目标文件）
- 每阶段独立 commit + 阶段间全量回归（阶段一 1028/5990 → 二 1034/6006 → 三 1048/6068 → 四 1062/6133 → 五 1071/6177 → 六 1084/6239 → 七 1089/6279 → 八 1099/6342）
- 每个修复均配单测/集成锁定（防「单测锁死错误行为」重演）；F-20 非 ASCII 目录集成测试在 MSYS2 GCC 下显式 SKIP 编译段（已用直接 `g++` 复现确认与 EazyMake 无关）
- 告警门：`-Wall -Wextra -Wpedantic -Wshadow -Wformat=2` 下**首方代码零告警**（`src/*.cpp`、`include/ezmk/`）；剩余告警全部来自第三方 vendor（Lua 的 `-Wpedantic` computed goto 与 `-Wformat-nonliteral`），vendor 不修改
- i18n 三向一致：`scripts/check-i18n.py` 通过（键数 402 → **405**：`watch_watching` / `workspace_scan_skip_loop` / `cache_record_newer`；zh-TW 继承 zh）

### 已知限制 / 跟进项

- **明确不做**（见设计 §3.9）：Linux/macOS 文件监视**真递归**（`recursive` 参数在非 Windows 平台不生效——`include/ezmk/file_watcher.hpp` 已文档化；inotify 子目录发现 / FSEvents 另立版本）、`pkg update` 对 git 源的自动刷新（保持 1.4.1 语义）、破坏性 API 变更（归 2.0.0）
- **F-37 组中未随附者**：watcher Linux/macOS 补挂深度策略、`parse_show_includes` 彻底本地化（改宽松解析）、编译命令响应文件跨盘符细节、全面 i18n 文案收口（归 1.5.x 前评估）
- **行为修正需注意**（非破坏性，但用户可见）：`--locked` 从「必失败」变可校验重装；`--disable-cache` 语义收严（不再回写缓存）；MSVC 构建首次获得正确头文件失效（一次全量重编）；Windows 上 POSIX 风格 `HOME` 不再被采信（用户级安装目录可能变化）；`[test].framework` 缺省从 fatal 变正常执行

### 发布门槛

- ⛔ ① 计划清单全部完成：`plan.md` 阶段一~阶段八全部落地（低危项择优随附、余者明确延后）② 公共 API **无破坏性变更**（新增仅内部 helper 与 i18n 键）③ 全量测试**零回归**（1099/6342 零失败，基线 1020/5970）

### 发布（2026-09-13，tag `v1.4.2`）

- **版本定稿**：`build.sh` 的 `EZMK_VERSION` fallback 与 `include/ezmk/version.hpp` 置 1.4.2（dev 阶段保持 1.4.1 的补丁惯例收尾；定稿后复跑 test-all 1099/6342 零失败）
- **tag / Release**：tag `v1.4.2` 已推送；GitHub Release 已发布，`release.yml` 产出 **7 个资产**——`ezmk-windows-x64.zip` / `ezmk-linux-x64.tar.gz` / `ezmk-macos-arm64.tar.gz` + 独立 `ezmk.exe` / `ezmk-lua.exe` 与各自 `.sha256` 边车（`macos-x64` 仍无资产——`macos-13` runner 在 free tier 长期不分配，与 1.2.x ~ 1.4.1 相同）
- **资产哈希**（取 `assets[].digest`）：`ezmk-windows-x64.zip` `f44ae1a6596443d9c0ccf203d5550f336dc5bc2c2706bfe75c3cc493c05e71c5`、`ezmk-linux-x64.tar.gz` `a4cb650614a982ca1fa10b76020063fab0a8774e83fbde44c28cdd86b50ce2df`、`ezmk-macos-arm64.tar.gz` `a6df63ff0b31621a4bad171d82dcba095abb9c85734ff8d0a9f10693a8c1f5b4`、`ezmk.exe` `52f9e7b53ad6416277d4142d460a682997d0873d84682fcbb4529541a74b7f2d`、`ezmk-lua.exe` `a31edb3c54b1913d1952654c4df4f8d47d8e8cb96d778bcd0d1d4356e39df893`
  - 一致性核对：两个 `.sha256` 边车内容与对应资产真实 digest 一致（`install.ps1` 依赖该边车）；`ezmk-macos-arm64.tar.gz` 完整下载后本地 sha256 与 API digest **逐字节一致**
- **pacman**：`publish/arch/PKGBUILD` 更新至 v1.4.2（源码 tarball 真实 digest `beeaade01036217cc0e6f26e7feca32394b54b4f54903b0d9692312a9f0560e0`）；本机 MSYS2 MINGW64 `makepkg -fd` 生成 `eazymake-1.4.2-1-x86_64.pkg.tar.zst` 并验证（`usr/bin/ezmk.exe`/`ezmk-lua.exe`/`usr/share/zsh/site-functions/_ezmk` 落位，`ezmk version` → 1.4.2）
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.4.2（macos-arm64 `a6df63ff…` / linux-x64 `a4cb6506…` 真实 digest；仓库副本 `publish/homebrew/ezmk.rb` 同步，提交 `ezmk 1.4.2 — 代码质量审计修复（第二轮）`）
- **winget**：split manifests（`InstallerType: zip` + `NestedInstallerType: portable`，`InstallerSha256` = `f44ae1a6…`）已提交 `microsoft/winget-pkgs#434086`；本机 `winget validate` 通过（「清单验证成功」）。CI 校验 + 版主审批为发布后跟进项，不阻塞发布（1.3.3 `#423828` / 1.3.6 `#424481` / 1.4.1 `#428792` 仍在队列）

---

## 1.4.1 (2026-09-03) — pkg install 支持 git 仓库 URL

1.4.0 正式发布后的**首个补丁版本**（单主题：`ezmk pkg install` 支持 git 仓库 URL）。主题来自 1.4.0 发布后收集到的用户需求：`git@github.com:user/repo.git` / `https://github.com/user/repo.git` 此前无法作为包来源安装。本版把「git 仓库作为包来源」落地为完整链路：识别 → 克隆 → ref 定位 → 复用目录安装链路 → lockfile 记录。**公共 API 无破坏性变更**（纯增量：新来源 + 新可选 flag `--branch` + 新可选 lockfile 字段）。

### 新增 / 行为变更

- **git 来源检测（src/pkg.cpp）**：安装参数按「本地目录 → git URL → 归档 URL → 名称搜索」顺序判定；严格判定 = `git@`（SSH scp）前缀 / `git://`·`file://` 协议 / 剥 `#ref` 后以 `.git` 结尾——归档 URL（`.zip` / `.tar.gz`）零误伤。`is_git_url` 启发式提取到 `util`（repo add 与 pkg install 共享同一实现，repo 宽松语义不变）
- **克隆安装链路**：克隆到唯一临时目录 → 复用目录安装全链路（校验 → 钩子 → 依赖 → 编译 → 拷贝 → postinstall → lockfile）；克隆目录不携带 `.git` 元数据；`git_head_commit()` helper 解析锁定 commit
- **ref 定位**：URL 片段 `#<ref>` + 新可选 flag `--branch <ref>`（优先级：flag > 片段 > 默认分支）；分支/标签/默认分支浅克隆 `--depth 1`，commit SHA 全量克隆 + 检出
- **lockfile 记录 git 源**：`LockedPackage` 新增可选 `commit` 字段（旧 lockfile 无字段正常解析，`lockfile version` 保持 1）；git 源记录 `source = "git"` + `source_url` + `commit`（sha256 留空，commit 为指纹）；`--locked` 按记录的 source_url + commit 重新克隆，克隆后 HEAD 与 lockfile commit 不一致 → fatal（`lock_commit_mismatch`，防分支/标签 force-push 漂移）；`--locked` 不重写 lockfile（既有约束保持）
- **完整性语义**：git 源以 commit SHA 为指纹，无 sha256 归档校验；显式 `--sha256` 提示跳过；`git://` 明文协议警告 + 确认（`-y` 跳过）
- **i18n 三向**：5 个新 key（`pkg_git_cloning` / `pkg_git_not_available` / `pkg_git_sha256_skipped` / `pkg_git_plain_confirm` / `lock_commit_mismatch`），`check-i18n.py` 通过（键数 397 → 402）

### 测试

- 判定表单测：`git@` / `git://` / `file://` / `.git` / `.git#ref` 命中；`.zip` / `.tar.gz` / `foo.zip#x` / 本地路径不误判
- lockfile 单测：commit 字段 round-trip + 旧格式（无 commit）兼容解析
- 集成测试（离线本地 git fixture）：`file://` 端到端安装（lockfile 记录 `source = "git"` + commit）、`#tag` / `#<sha>` / `--branch` / 默认分支四形态（`--branch` 胜 `#ref`）、`--locked` commit 匹配成功 / 篡改后失败、`--sha256` 跳过提示、`git://` 明文确认（取消 / `-y` 跳过）
- 全量回归：**1020 用例 / 5970 断言零失败**（1.4.0 基线 1003/5835，+17 用例/+135 断言；3 跳过为既有环境限制）
- i18n 三向一致（`check-i18n.py`，402 键 × en/zh + zh-TW 变体）

### 已知限制 / 跟进项

- **明确不做**（见设计文档 §3.8）：子模块递归（`--recurse-submodules`）、仓库子目录选择（git 仓库根即包根）、`pkg update` 的 git 版本语义（提示用 `pkg install <git-url>` 重新安装）、`git+https://` 等 scheme 别名、`[depends]` 声明中的 git URL
- 1.4.0 裁定表「收口 1.5.x」项不受影响，继续按原归宿

### 发布（2026-09-03，tag `v1.4.1`）

- **GitHub Release**：windows-x64 zip + linux-x64 / macos-arm64 tar.gz + 独立 `ezmk.exe`/`ezmk-lua.exe`（含 `.sha256` 边车）已上传（`macos-x64` 仍无资产——`macos-13` runner 在 free tier 不分配，与 1.2.x/1.3.x/1.4.0 相同）；边车一致性已验证（`ezmk.exe.sha256` 内容 = `ezmk.exe` 资产真实 digest `d95ff14a…`）
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.4.1（macos-arm64 `e7c2ca87…` / linux-x64 `debcc1f3…` 真实 digest；仓库副本 `publish/homebrew/ezmk.rb` 同步）
- **pacman**：`publish/arch/PKGBUILD` 更新至 v1.4.1（pkgver + 源码 tarball 真实 digest `2bfc4917…`）；本机 MSYS2 `makepkg` 验证通过（`usr/bin/ezmk.exe`/`ezmk-lua.exe`/`_ezmk` 落位，`ezmk version` → 1.4.1）；`makepkg -si` 自取
- **winget**：split manifests（`InstallerSha256` = `ezmk-windows-x64.zip` 真实 digest `604c41b0…`）已提交 `microsoft/winget-pkgs#428792`；`license/cla` pass（历史签署仍有效），CI 校验 + 版主审批为发布后跟进项，不阻塞发布（1.1.3 `#416835` ~ 1.4.0 `#426317` 仍在队列）

---

## 1.4.0 (2026-08-30) — 调试配置自动化 + 语言标准收尾 + workspace scan

1.4.0 是 1.3.x 全部补丁收口后的**首个功能 minor**，按 dev（功能）→ pre（收口）两阶段推进。dev.1 ~ dev.7 落地两大主线（**调试配置自动化** + **语言标准收尾**）与功能收口 / 质量审计 / 插队功能，pre.1 完成用户触达打磨、全量文档检查与发布门槛预核对。**公共 API 无破坏性变更**（纯增量：新命令 / 配置字段 / 行为语义增强；破坏性变更仍仅归 2.0.0）。

### 新增 / 行为变更（dev 汇总）

- **调试配置自动化（dev.1）**：`ezmk project export vscode` 一键生成 `.vscode/` 三件套（launch/tasks/settings）；per-platform 调试器（Windows+MSVC → `cppvsdbg`；gcc/clang → `cppdbg` + `miDebuggerPath`；macOS → `lldb`）；`preLaunchTask` 触发增量构建；与 `[compile.profile.*]` / `default_profile` 联动；`--overwrite` 覆盖保护；settings 优先 `compile_commands.json`，否则 C_Cpp includePath/defines 回退（复用 EZMK_* 宏）
- **语言标准收尾（dev.2 ~ dev.4）**：工具链能力表 `max_supported_std`（gcc/clang/msvc 分段，保守表）+ `[pkg] strict_std_check` 校验严格化开关（warn → fatal）；**编译协商（语义 B）**——源码包按 `max(包min, 消费者min)` 重编、cap 到能力表与包上界、缓存签名自动失效；CMake 互操作补全——`import` 读 `CXX_STANDARD`/`C_STANDARD` → 区间 language、`export` 超能力注释
- **功能收口（dev.5）**：`watch --run -- <args>` 透传；`workspace watch`（`-w` 重定向扩展 + `ww` 简写 + `--run` 转发）；`pack --format tgz` 别名；sha256 边车自动校验（本地归档自动读 `<archive>.sha256`，显式哈希优先）
- **代码质量审计（dev.6）**：8 路并行审查修复 8 项 P0 + 高价值 P1（确定性缓存签名对称 / `--locked` 真锁版本 / 依赖名与 repo 名路径穿越 / git branch 注入 / MSVC 本地化解析 / CMake 括号注释 / Lua 根路径重注册 / 句柄泄漏与 mkstemp 误判）+ 4 个恒真测试修复
- **workspace scan（dev.7，用户确认插队）**：`ezmk workspace scan [<dir>] [--dry-run] [-y]` 一键采纳现有目录树——递归收集含 `ezmk.toml` 的子目录为成员、生成/合并 `ezmk-workspace.toml`（文本级拼接保留注释与 options）、`ws` 简写、跳过规则（隐藏/嵌套根/符号链接逃逸）

### pre.1 收口

- **用户触达打磨**：顶层别名总表三处核对（kAliases vs 文档简写表 vs `--help`）；`--help` 输出复核（workspace 长行排版、zh help 英文残留 i18n 化、`--verbose` 措辞统一）；README（zh/en）命令速览补 `export vscode` / `workspace watch` / `tgz`
- **全量文档检查**：docs（zh/en）路径/锚点/版本号/配置节引用整仓核对（faq install.sh 用法、README_ZH 跨语言链接、package_authoring 协商公式下限保护等）；tutorial zh/en 显示文本与锚点修正；i18n 三向一致（396 键 + zh-TW 变体）
- **skill 文档一致性**：12 个 skill 全面核对并修复 37 项（6 P0：不存在的子命令/flag/字段、手工编译命令缺源文件、双 main 等）
- **缺陷修复（代码）**：`[compile].language` 超能力配置期警告、跨盘符 cache 键碰撞、`extract_zip` 解压大小上限、`lua_to_json` 循环表检测、export C 侧能力比较修正
- **API 稳定性承诺扩展**（本条目上方）：1.4.0 全部新增 API 纳入永久稳定

### 测试

- 全量回归：**1003 用例 / 5835 断言零失败**（dev.7 基线 988/5770，pre.1 +15 用例/+65 断言；2 跳过为既有环境限制）
- i18n 三向一致（`check-i18n.py`，397 键 × en/zh + zh-TW 变体）

### 已知限制 / 跟进项

- **收口 1.5.x**：launch 参数透传 / 多配置调试（test 目标）/ 语义 C（自动协商到能力上限）/ `[test]` 场景协商 / CMake features 全量映射 / `CXX_STANDARD_REQUIRED` 严格化 / `workspace watch --run` 的 `--` 成员级透传 / watch profile 热切换 / 测试链接缺依赖包归档 / watcher 事件风暴 / import `add_library` 类型误判 / `scan --prune` / build.cpp·pkg.cpp 重构 / Catch2 结构化解析
- **收口 2.0.0 前**：cli.cpp 命令组拆文件
- **明确不做**：`project cc`/`export cmake` 改造、`--resolve`/`--glob`/`-o` 对 vscode 目标、CLI `--strict`、成员依赖自动推断

### 发布（2026-08-30，tag `v1.4.0`）

- **GitHub Release**：windows-x64 zip + linux-x64 / macos-arm64 tar.gz + 独立 `ezmk.exe`/`ezmk-lua.exe`（含 `.sha256` 边车）已上传（`macos-x64` 仍无资产——`macos-13` runner 在 free tier 不分配，与 1.2.x/1.3.x 相同）；边车一致性已验证（`ezmk.exe.sha256` 内容 = `ezmk.exe` 资产真实 digest `9472e929…`）
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.4.0（macos-arm64 `7b2d481a…` / linux-x64 `9f9f0e73…` 真实 digest；仓库副本 `publish/homebrew/ezmk.rb` 同步）
- **pacman**：`publish/arch/PKGBUILD` 更新至 v1.4.0（pkgver + 源码 tarball 真实 digest `b399ef1a…`）；`makepkg -si` 自取
- **winget**：split manifests（`InstallerSha256` = `ezmk-windows-x64.zip` 真实 digest `37749869…`）已提交 `microsoft/winget-pkgs#426317`；`license/cla` 已回复，CI 校验 + 版主审批为发布后跟进项，不阻塞发布（1.1.3 `#416835` / 1.3.6 `#424481` 仍在队列）

---

## 1.4.0-dev.1 (2026-08-27) — 调试配置生成（VS Code 三件套）

1.4.0 第一个开发子版本，主题为**调试配置生成**：`ezmk project export vscode` 从 `ezmk.toml` 一键生成 `.vscode/` 三件套（`launch.json` + `tasks.json` + `settings.json`），**per-platform 调试器**（Windows/MSVC → `cppvsdbg`；Linux/Windows GCC/Clang → `cppdbg` + `miDebuggerPath` 按检测工具链取 `gdb`/`lldb`；macOS/Clang → `lldb`），`preLaunchTask` 触发 `ezmk build` 增量构建，与 `[compile.profile.*]` / `[compile].default_profile` 联动。**公共 API 无破坏性变更**（`export` 命令组纯新增 `vscode` 子形态，`cmake` 目标全部现有 flag/行为不变）。

### 新增 / 行为变更

- **`ezmk project export vscode [--overwrite] [--profile <name>]`**（`cli.cpp` + `export.cpp` + `main.cpp`）：`export` 命令组新子形态；`--overwrite`/`--profile` 语义与 `export cmake` 完全复用；cmake 专属 flag（`-o`/`--output`、`--resolve`、`--glob`/`--no-glob`）在 vscode 目标下**显式报错**（新 i18n key `export_flag_target_mismatch`，三向同步）
- **`export_vscode()` 生成器**（`include/ezmk/export.hpp` + `src/export.cpp`）：三文件统一 nlohmann `dump(2)` 序列化（杜绝手拼 JSON 转义坑）；`select_vscode_debugger(platform, family, name)` 纯函数 + per-platform 调试器表（`cppvsdbg`/`cppdbg`+`miDebuggerPath`/`lldb`，`program` = `build/<name>`，Windows 带 `.exe`）
- **launch.json**：`version 0.2.0`，`program` = `${workspaceFolder}/build/<name>`，`cwd` = `${workspaceFolder}`，`externalConsole` false，`preLaunchTask` = `ezmk-build`；`cppdbg` 时注入 `miDebuggerPath` + `setupCommands`（pretty-printing）
- **tasks.json**：`version 2.0.0`，`ezmk-build` shell 任务（`ezmk build`，`--profile <name>` 仅 `--profile`/`default_profile` 时追加）+ `group.build.isDefault`；依赖包 include/宏**不硬编码**（构建侧由 `ezmk build` 注入，单一数据源）
- **settings.json**：优先 `compile_commands.json`（`[compile].compile_commands = true` 或文件已存在）→ `clangd.arguments: ["--compile-commands-dir=${workspaceFolder}"]`；否则回退 `C_Cpp.default.includePath`（`[compile].include_dirs` + `-I` flag + 已安装依赖包 include，均解析为绝对路径）+ `C_Cpp.default.defines`（EZMK_* 标准宏 + `[compile].macros` + `-D` flag，复用 `generate_ezmk_macros`）
- **profile 联动**：`--profile` 为空时回退 `[compile].default_profile`（与 `export cmake` 语义对齐）；未知 profile → fatal（与 `effective_compile` 一致）
- **覆盖保护**：三文件逐个 `export_exists_refuse`（无 `--overwrite` 时 fatal）+ 原子写（temp → rename）
- **CLI help**：`ezmk project export <cmake|vscode> [flags]` 行更新 + `help_project_export` 文案（en/zh/zh-TW）

### 文档

- `docs/en|zh/cli.md`：`project export vscode` 节（命令/flag/三件套说明/per-platform 调试器表/坑位——`cppvsdbg` 依赖 VS Code C++ 扩展或 VS）
- `CHANGES.md` 本条目；`plan.md` 1.4.0-dev.1 执行计划（详见 `plans/1.4.x/1.4.0-dev.1.md`）

### 测试

- 新增 5 个 CLI 单测（`test_cli.cpp`）：vscode 目标解析、`--overwrite`/`--profile`（含 `--profile=` 形态）、cmake 专属 flag 拒绝、未知 target 仍 fatal
- 新增 12 个生成器单测（`test_export.cpp`）：per-platform 调试器表 5 行（cppvsdbg/cppdbg+gdb/cppdbg+lldb/lldb/Windows+GCC）、launch/tasks/settings 关键字段（nlohmann 反序列化断言）、tasks `--profile` args、未知 profile fatal、compile_commands 优先、C_Cpp 回退（include 绝对路径/-D/macros/EZMK 宏）、依赖包 include、覆盖保护（拒绝 + `--overwrite` 全量写出）
- 新增 1 个集成测试（`test_integration.cpp`）：真实临时项目 `project export vscode` → 三件套存在 + JSON 合法 + 关键字段 + 重复导出拒绝/`--overwrite` 通过
- 快速测试：**855 用例 / 4857 断言零失败**（1.3.6 基线非集成子集 841/4800，+14 用例；2 跳过为既有环境限制）

### 已知限制 / 跟进项

- **launch 参数透传（`--`）**、**多配置（test 目标调试）**：1.4.0 后续或 1.5.x 评估。
- **`project cc`/`export cmake` 改造**：settings 仅复用 compile_commands 产物，不改 `cc` 本身。
- **`--resolve`/`--glob`/`-o` 对 vscode 目标**：不引入（vscode 输出固定 `.vscode/`）。
- **dev.2 依赖**：工具链能力表 / 校验严格化与调试配置主线独立，可并行。

---

## 1.4.0-dev.2 (2026-08-27) — 工具链能力表 + 标准校验严格化

1.4.0 第二个开发子版本，收口 1.3.1 的两个遗留点：① **工具链能力表** `toolchain::max_supported_std(family, version)`——给定编译器（gcc/clang/msvc + 版本）返回实际支持的最高 `-std=`（规范形 `CPP<n>`，未知版本保守回退 `CPP11`），语义 C（"支持多高用多高"）与 dev.3 编译协商的前置；② **校验严格化开关** `[pkg] strict_std_check`——1.3.1 标准兼容校验从 warn 升级为 fatal（默认仍 warn，严格失败会破坏现有包生态，仅显式开启）。**1.3.1 语义 A（编译取 min）不变**；**公共 API 无破坏性变更**（内部工具函数 + 纯新增配置节）。

### 新增 / 行为变更

- **`toolchain::max_supported_std(family, version)`**（`toolchain.cpp` + `toolchain.hpp`）：版本号取 major 比较（复用 `first_version_major` 溢出防护）；**GCC** 分段（<5→CPP11、5–6→CPP14、7→CPP14 保守、8–10→CPP17、11–12→CPP20、≥13→CPP23）、**Clang** 分段（<4→CPP11、4→CPP14 保守、5–10→CPP17、≥11→CPP20，16+ 的 C++23 部分支持保守取 20）、**MSVC** 走 `_MSC_VER` 分段（1910–1919→CPP17、≥1920→CPP20，1930+ 的 C++23 视配置保守取 20）；每张表注释标注来源（gcc/clang cxx-status、MSDN 版本表）与实测日期；返回 C++ 主轴规范形，C 侧同代上限（C17/C11）在头注释注明
- **共享 cl 版本解析**：`msvc_toolset_tag` 的「Version <major>.<minor>」解析抽取为 `parse_msvc_cl_version`，新增 `msvc_msc_ver()`（cl 版本行 → `_MSC_VER`），两表共用不复制逻辑
- **`[pkg]` 配置节**（`config.hpp` `PkgSection` + `config.cpp`）：`strict_std_check` 布尔默认 `false`（纯新增可选节/字段，既有配置零影响）
- **`check_std_compat` 两态**（`pkg.cpp`）：`consumer_std_min()` 重构为 `consumer_std_ctx()`（min + strict + 消费者声明语言一次解析，不再二次 parse）；不匹配时 strict → `util::fatal`（新 i18n key `pkg_fatal_std_mismatch`），非 strict → 现状 warn（`pkg_warn_std_mismatch*` 保留）
- **i18n**：新增 `pkg_fatal_std_mismatch`（en/zh/zh-TW 三向一致，`check-i18n.py` 通过）

### 文档

- `docs/en|zh/config_file.md`：`[pkg]` 节（`strict_std_check` 字段 + 「仅 CI/严格要求时开启」说明 + 与 1.3.1 校验的关联 + 示例）
- `CHANGES.md` 本条目；`plan.md` 1.4.0-dev.2 执行计划（详见 `plans/1.4.x/1.4.0-dev.2.md`）

### 测试

- 新增 4 个能力表单测（`test_toolchain.cpp`）：GCC 分段（4.8/5/6/7/8/10/11/12/13/16 MSYS2 版式）、Clang 分段（3.4/3.8/4/5/10/11/16/Apple 15）、MSVC `_MSC_VER` 分段（19.00/19.10/19.16/19.20/19.29/19.30/19.43）、未知/异常版本保守回退（空串/无 Version/非 19.x/溢出不抛）
- 新增 4 个严格化单测（`test_pkg.cpp`）：strict on + 源码包超消费者 → fatal、strict on + 预编译包 → fatal、strict on + 兼容包 → 静默、strict off（默认）→ warn 文案不变（不含 fatal 措辞）
- 快速测试：**863 用例 / 4903 断言零失败**（dev.1 非集成子集 855/4857，+8 用例；2 跳过为既有环境限制）

### 已知限制 / 跟进项

- **dev.3 前置**：编译协商（语义 B）按 `max(包min, 消费者标准)` 重编——能力表用于确认「协商后的标准是否被编译器支持」。
- **语义 C（"支持多高用多高"）**：本版只建表，启用归 dev.3/后续评估。
- **`[compile].language` 超能力校验**（配置期拒绝超能力标准）：dev.4 或后续。
- **CLI `--strict`**：不引入（配置字段即可，1.4.0 最小面）。

---

## 1.4.0-dev.3 (2026-08-27) — 编译协商（语义 B）

1.4.0 第三个开发子版本，落地**编译协商（语义 B）**：源码包不再按自身声明的 min 独立编译，而是按 `effective = min( max(包min, 消费者min), 能力表, 包max )` 重编——消费者标准更高时直接利用（包 C++11、消费者 C++17 → 按 C++17 编译），cap 到 dev.2 能力表与包声明区间上界（元数据承诺，超上界行为未验证）。**1.3.1 语义 A（编译取 min）为基线，本版扩展而非替换**；预编译包不参与（无编译，ABI 由发布方决定）。**公共 API 无破坏性变更**（纯增量：内部协商 + 新纯函数 `pkg::negotiate_package_std`）。

### 新增 / 行为变更

- **`pkg::negotiate_package_std(pkg_lang, consumer_min, tc)`**（`pkg.hpp` + `pkg.cpp`，纯函数）：协商公式单点实现——无消费者 / 消费者能力不足 / 任一 cap 把结果拉回包 min 以下 → 返回原声明（不协商）；否则返回替换 `std_flag`/`min_ver`/`normalized_lang`（含 GNU 前缀）的 `LanguageInfo`，与 `parse_language` 构造逐字节一致
- **`compile_package()` 接入**：`check_std_compat` 改接 `ConsumerStdContext` 参数（与协商共享一次 `consumer_std_ctx()`，不再二次 parse 消费者配置）；协商后的 `lang` 构造 `CompileInput`；预编译路径不变（`select_precompiled_archive` 的 warn/fatal 逻辑原样）
- **1.3.1 校验与协商共存**：校验在协商前（基于**声明**标准）；协商值 ≥ 包 min → 自然不再 warn；包 min > 消费者能力 → 1.3.1 warn/fatal 保留
- **包级缓存签名修复**：`compile_options_signature` 的 std_flag 从 `""` 改为协商后的 `lang.std_flag`——此前包级签名从不含 std_flag，与含 std_flag 的逐源签名永不匹配，**包缓存从不命中（每次安装全量重编）**；现在命中恢复，且协商值变化（消费者标准变更）自动失效——与项目构建路径（`build.cpp`）对齐
- **缓存语义**：协商标准参与签名，消费者标准变化 → 自动重编；同一 scope 内协商值一致才复用包缓存（文档注明）

### 文档

- `docs/en|zh/config_file.md`：区间语法节补「编译协商（1.4.0-dev.3+）」——公式、区间 max 为承诺边界、完整语义指向包编写指南
- `docs/en|zh/package-authoring.md`：新增「编译协商」小节——公式、触发条件、cap 到能力表/包上界、预编译不参与、缓存/共享语义
- `CHANGES.md` 本条目；`plan.md` 1.4.0-dev.3 执行计划（详见 `plans/1.4.x/1.4.0-dev.3.md`）

### 测试

- 新增 8 个协商公式单测（`test_pkg.cpp`）：消费者更高→协商（std_flag/normalized/min_ver 断言）、无消费者→原声明、消费者更弱→原声明、能力表 cap（gcc 4.8→不协商 / gcc 8→cap 到 17）、包上界 cap（`C++11..C++17` 消费者 20→17）、C 语言协商（`-std=c17`/`C17`）、GNU 扩展保留（`-std=gnu++17`/`GNUCPP17`）
- 新增 1 个集成测试（`test_integration.cpp`）：C++17 消费者 + C++11 声明包（源码含 C++17 结构化绑定）→ 协商编译成功且无 1.3.1 warn；同消费者重装 → `1 cached, 0 compiled`（签名修复锁定）；消费者降级 C++11 → 编译失败（证明此前成功确为协商生效）
- 快速测试：**871 用例 / 4926 断言零失败**（dev.2 非集成子集 863/4903，+8 用例；2 跳过为既有环境限制）

### 已知限制 / 跟进项

- **语义 C**（"支持多高用多高"自动协商到能力上限）：1.4.0 后续或 1.5.x 评估。
- **`[test]` 场景协商**（测试编译用消费者标准）：1.4.0 后续或 1.5.x。
- **共享缓存注意**：同一 scope 内协商值一致才复用包缓存（`--locked`/确定性构建下协商值固定）。
- **包缓存行为变化**：升级到本版后首次安装会全量重编一次（签名从 `""` 变为含 std_flag）——一次性开销，此后命中恢复。

---

## 1.4.0-dev.4 (2026-08-27) — CMake 互操作补全

1.4.0 第四个开发子版本，收口 CMake 互操作两处 1.3.x 预留缺口：① **导入读标准**——轻量解析器不再对 `LANGUAGES CXX` 硬编码 `C++17`，改为扫描 `set_target_properties` 的 `CXX_STANDARD`/`C_STANDARD` 与 `target_compile_features` 的 `cxx_std_N`/`c_std_N`，映射为 ezmk **区间** language（`">=CPP<N>"`，语义 A 兼容，dev.3 协商自动惠及导入项目）；② **导出能力确认**——`CXX_STANDARD`/`C_STANDARD` 与 dev.2 能力表联动，导出标准超目标工具链能力时生成注释警告（不静默改值，CMake 项目可自行决定）。**公共 API 无破坏性变更**（解析增强 + 新纯函数 `std_capability_note`）。

### 新增 / 行为变更

- **导入读 `CXX_STANDARD` / `C_STANDARD`**（`src/import.cpp`）：`set_target_properties` 的 `PROPERTIES` 键值对扫描——`CXX_STANDARD N` → `language = ">=CPP<N>"`、`C_STANDARD N` → `">=C<N>"`；`CXX_EXTENSIONS`/`C_EXTENSIONS` 显式 ON → GNU 前缀（`>=GNUCPP<N>` / `>=GNUC<N>`）；`CXX_STANDARD_REQUIRED`（信息性，ezmk 区间语义天然"达不到就警告"，无需映射）；标准以最后出现为准
- **导入双路径扫描**（坑 1）：`target_compile_features` 的 `cxx_std_N` / `c_std_N` 同样提取；非数字/变量未解析 → 忽略（回退现状不报错）
- **缺省回退不变**：无任何标准声明 → `LANGUAGES` 决定（`CXX` → `C++17`、`C` → `C17`，现状）
- **`std_capability_note(std_kind, std_ver, tc)`**（`export.hpp` + `export.cpp`，纯函数）：导出的 `CXX_STANDARD`/`C_STANDARD` 超 `max_supported_std`（dev.2）→ 返回 `# CXX_STANDARD <n> exceeds the target toolchain capability (<max>)` 注释；未超或工具链版本未知（`compiler_tag` 为空，坑 3 保守）→ 空
- **`build_cmake_text` 接入**：`CXX_STANDARD`/`C_STANDARD` 发射前调用（`toolchain::detect_toolchain()` 静态缓存）；正常导出输出逐字节不变

### 文档

- `docs/en|zh/cli.md`：import 节补「语言标准随导入保留」（映射规则 + 缺省回退）、export 节补「能力确认」说明
- `docs/en|zh/config_file.md`：区间语法节补「CMake 导入」引用（`CXX_STANDARD N` → `">=CPP<N>"`）
- `CHANGES.md` 本条目；`plan.md` 1.4.0-dev.4 执行计划（详见 `plans/1.4.x/1.4.0-dev.4.md`）

### 测试

- 新增 6 个导入单测（`test_import.cpp`）：`CXX_STANDARD` → `>=CPP17`（非硬编码）、`CXX_EXTENSIONS OFF` + `REQUIRED ON` → 非 GNU、`CXX_EXTENSIONS ON` → `>=GNUCPP17`、`target_compile_features` → `>=CPP20`、`C_STANDARD` → `>=C11`、无标准 → `C++17` 回退
- 新增 5 个导出能力单测（`test_export.cpp`）：能力内空（gcc 13 + 17/20/23）、超能力注释（gcc 4.8 + CXX/C 17 → 含 `CPP11`）、MSVC 分段（19.43 → 23 超/20 内）、未知版本保守空、正常导出无注释（输出不变）
- 快速测试：**882 用例 / 4946 断言零失败**（dev.3 非集成子集 871/4926，+11 用例；2 跳过为既有环境限制）

### 已知限制 / 跟进项

- **`target_compile_features` 全量语义映射**（`cxx_std_*` 的 PUBLIC/INTERFACE 传播）：1.4.0 后续或 1.5.x。
- **`CXX_STANDARD_REQUIRED` 严格化映射**（ON → ezmk 侧 fail-fast）：1.4.0 后续或 1.5.x。
- **导出能力注释基于导出时检测的工具链**：生成的 CMake 可能在另一工具链上运行——注释仅提示，不阻断。

---

## 1.4.0-dev.6 (2026-08-29) — 代码质量审计（全量）

1.4.0 第六个开发子版本，对**当前使用的全部代码**做系统审计并修复正确性（P0）与健壮性（P1）缺陷：8 路并行审查覆盖 ~19k 行核心代码 + include + test，`-Wall -Wextra` 严格编译零警告。多数缺陷为历史遗留且**静默出错**（无报错、无回归测试锁定）：确定性构建缓存永久失效、非英文系统 MSVC 探测失败、`--locked` 不锁版本还改写 lockfile、git branch 命令注入、Lua 钩子根路径钉死 CWD 等。**公共 API 无破坏性变更**（纯修复 + 3 个新 i18n 键）。

### 新增 / 行为变更

- **确定性构建缓存签名对称**（`src/cache.cpp`）：`check_cache` 校验侧按 `record.deterministic` 补 lock 哈希——保存侧（build.cpp）一直把 `ezmk.lock` 哈希并入签名而校验侧不含，两侧永不等 → deterministic 项目**每次构建全量重编**，缓存形同虚设；修复后恢复正常增量（首次构建重编一次）
- **`--locked` 真正锁版本**（`src/pkg.cpp`）：旧实现只比较 direct-dep 规格（不含解析版本）后照常安装**最新版**并静默改写 `ezmk.lock`——正是该特性要防的漂移。现改为从 lockfile 取该包记录版本 → `search_package(name, scopes, Exact)` 锁定，找不到/版本不可得 → fatal（新 i18n 键 `lock_locked_pkg_not_in_lockfile` / `lock_locked_version_unavailable`）；`--locked` 强制不重写 lockfile
- **pkg 依赖名安全校验**（`src/pkg.cpp`）：`[depends]` libs/want 的依赖名来自包 ezmk.toml（不可信输入），直接拼 `dest_dir/<name>` 会被用于解析/编译/写产物——`..`/盘符/分隔符可越出安装目录。两处入口补 `validate_pkg_name`（与根包名同口径，1.1.3 S2）
- **repo 名安全校验**（`src/repo.cpp`）：`repo add` 的 repo 名（`--name` 或 URL 末段）拼进 `cache_dir` 并被 `repo remove` 递归删除——恶意/巧合 URL 末段（如 `..`）可删缓存目录外内容。add 处校验 `validate_pkg_name`；配套修复 `name_from_url` 支持 Windows 反斜杠路径（`C:\pkgs\my-repo` → `my-repo`，原 npos 哨兵比较 bug 导致整路径被当名）
- **MSVC 版本解析语言无关**（`src/toolchain.cpp`）：`parse_msvc_cl_version` 原锚定英文字面量 "Version"——zh-CN 系统 cl 横幅（"…优化编译器 19.44.35208 版"）不含该词 → 探测静默失败（预编译包选错 ABI 段 / 能力表回退 CPP11 / 导出能力检查跳过）。改为扫描第一个 `<digits>.<digits>` 序列（跳过 "x64" 平台标签），英文系统结果不变
- **git branch 命令注入**（`src/util.cpp`）：`git_clone`/`git_pull` 的 branch 未加引号（`escape_shell_arg` 不覆盖 `; & |` 等）——POSIX `sh -c` 下可注入，含空格合法分支名被拆词。branch 与 url/dest 一致补双引号
- **CMake `#[[...]]` 括号注释**（`src/import.cpp`）：`skip_comment` 只到行尾，跨行括号注释体被当真实命令解析——注释含 `add_custom_command` 误拒绝合法 CMakeLists，含 `add_executable` 静默污染导入结果。检测 `#[[`/`#[=` 前缀复用 `parse_bracket` 跳过整个括号注释
- **Lua 钩子根路径修正**（`src/lua_api.cpp`）：`register_api` 守卫只查 `ezmk` 全局是否 nil——`init()` 启动即注册、恒非 nil，守卫是死代码 → `g_project_root` 钉死启动 CWD，从子目录运行钩子时 `ezmk.project_root()/file_write 限制` 等作用在错误根。改为根路径变化即重注册（同时失效配置缓存）
- **`run_watch` SIGINT handler 恢复**（`src/workspace_build.cpp`）：等待循环后恢复旧 handler（与 ProjectWatch 一致），删除死标志——复用进程（测试）中 Ctrl+C 不被永久劫持
- **`run_command` 健壮性**（`src/util.cpp`）：Windows `CreateProcessA` 失败分支补关 hWriteOut/hWriteErr（原泄漏 2 句柄/次失败）；POSIX `mkstemp` 失败置 `exit_code=1`（原为 0 → 调用方如 `git_available()` 误判成功）
- **`SOURCE_DATE_EPOCH` 容错**（`src/build.cpp`）：坏环境变量裸 `std::stoull` 抛异常崩溃 → try/catch 警告降级（与 cache.cpp 1.1.3 C1 修复对齐）
- **缓存写失败感知**（`src/cache.cpp`）：`save_record` 忽略 `file_write` 失败 → 磁盘满时静默不持久 + record.json 陈旧。检查返回值，失败 warn
- **config 类型误判报错**（`src/config.cpp`）：非数组节点（`flags = "-Wall"`）原被静默置空，`include_dirs` 非数组误走旧字段 fallback，depends 非字符串元素被静默丢弃——拼写错误无声失效。整体类型错误抛新键 `config_err_array_field_type`，depends 元素抛 `config_err_array_type`（三向 i18n）

### 测试

- **修复 4 个恒真/无断言测试**（回归无法被捕获）：hooks `ctx.output`（`rc==0\|\|rc==1` + 未定义 Lua 全局 `EXPECTED`）→ Lua 内重建期望路径断言；toolchain `load_msvc_env` 恒真式 → 断言空 map；crypto `finalize_raw` 的 `REQUIRE(true)` → 与 hex 摘要比对；repo round-trip 从未调用被测函数 → CwdGuard 切临时目录走真实 save/load 往返
- **修复 dev.5 新测试脆弱点**：workspace watch 集成测试加 RAII 进程清理（失败路径不再泄漏 orchestrator + 成员 watcher）+ 保留预构建产物避免初始构建竞态（依赖成员先于 lib 就绪的坑 1）；`watch --run skips on build failure` 的 kill 提前到断言前；sidecar "显式 --sha256 优先" 测试改为**矛盾 sidecar**（先写错误哈希再传正确显式哈希，真实验证优先级——原测试重跑时重新打包生成正确 sidecar，无论实现先信哪个都过）
- **新增用例**：MSVC 本地化 banner（zh-CN 含 x64）解析断言；`name_from_url` Windows 反斜杠路径行为
- 全量 `test-all`：**968 用例 / 5612 断言零失败**（dev.5 基线 968/5588，+24 断言来自强化断言；3 跳过为既有环境限制）

### 已知限制 / 跟进项（P2 延后，记录在案）

- **跨盘符 `fs::relative` 空路径** → cache 键碰撞 + 对象覆盖（Windows 绝对 src_dirs 指向其他盘符）
- **测试链接缺依赖包归档/链接参数**（`run_tests` 未复用 `prepare_build_state` 的 pkg_archives 等）；`ezmk test --profile` 未转发内层 `build_project`
- **`extract_zip` 无解压总大小上限**（zip-bomb 防护不一致）；`extract_targz` 不校验 gzip footer CRC32/ISIZE
- **watcher 事件风暴**（ERROR_NOTIFY_ENUM_DIR）退出 + 关闭期 OVERLAPPED 竞态
- **`lua_to_json` 循环表无界递归** → C 栈溢出崩溃（恶意钩子可打崩工具）
- **export C 侧 `std_capability_note` 用 C++ 能力表比较**（C_STANDARD 99 误报/17 漏报）
- **import `add_library` 无类型形态误判**（默认 STATIC 被当 executable + 内联源不收集）；**export CMake 字面路径/名称不引号化**（含空格路径）
- 死代码/重复/硬编码英文等 P2（`load_msvc_env` 死代码、`FlagMapEntry::is_prefix` 未用、`lua_api_*` 死 i18n 键、watch 回调无类型过滤、`project.cpp` 写失败静默等）

---

## 1.4.0-dev.7 (2026-08-30) — workspace scan（现有项目一键采纳）

1.4.0 第七个开发子版本（**用户确认插队**：dev.6 收口后重新打开 dev 阶段，唯一新增功能项），为 workspace 补齐**棕地采纳路径**：`ezmk workspace scan` 递归扫描目录树收集 ezmk 项目，一键生成 / 合并更新 `ezmk-workspace.toml`——省去手写 `members`，与 `project new`（绿地）和 `project import`（单项目采纳）互补。**公共 API 无破坏性变更**（纯增量：新命令 + 新 flag + 13 个新 i18n 键）。

### 新增 / 行为变更

- **`ezmk workspace scan [<dir>] [--dry-run] [-y]`**（`src/workspace_build.cpp` + `src/cli.cpp` + `src/main.cpp` + `include/ezmk/cli.hpp`）：`Command::WorkspaceScan` + `WorkspaceScanOptions`（dir / dry_run / assume_yes）；positionals ≤ 1（>1 → `cli_too_many_args`）；scan 不接受 `-w`（非重定向目标）
- **扫描语义**（`src/workspace.cpp` `scan_projects()`）：递归收集含 `ezmk.toml` 的子目录为成员，相对路径 `/` 分隔 + 排序（确定性输出）；跳过规则——隐藏目录（`.` 前缀）/ **嵌套 workspace 根**（含自身 `ezmk-workspace.toml` 的整棵子树）/ 符号链接逃逸（复用 canonicalize + is_within），跳过项记录原因；扫描根自身即使有 `ezmk.toml` 也不是成员；成员目录继续下钻（嵌套项目允许）
- **定位**：`locate_workspace_root(<dir>)` 命中（自身或向上）→ 以该根为扫描根（成员子目录内执行 scan 更新根文件）；未命中 → `<dir>` 为新根创建
- **写盘 / 合并**：新文件 `[workspace] members = [...]`；已有文件走**文本级拼接合并**——只替换 `[workspace]` 节内的 members 数组行（单行数组输出），`name` / `[workspace.options]` / **注释** / 格式逐字节保留（选型依据：toml++ v3.4 AST 不存储注释，formatter 往返会静默丢注释），原子写（temp + `util::atomic_rename`）；`merge_members()` 规范化去重（`\`→`/`、去尾 `/`）、保留现有顺序、只追加缺失成员、不删除
- **确认流**：合并前交互确认（[y/N]，复用 pkg confirm 模式 + `auto_yes`），`-y` 跳过，`--dry-run` 只预览；无成员 → `workspace_scan_none` 不写盘；无新增 → `workspace_scan_no_change`；取消 → `workspace_scan_aborted`
- **`ws` 简写**：`ws` → `workspace scan`（kAliases 加一行，与 wl/wb/wt/wc/ww 简写族一致，仅命令位置生效）
- **CLI help**：`ezmk workspace scan [<dir>] [--dry-run] [-y]` 行 + `help_workspace_scan` 文案（en/zh；zh-TW 变体缺键回退 zh）
- **i18n**：新增 13 键（`workspace_scan_*` × 11 + `workspace_err_scan_dir` + `help_workspace_scan`），X-macro 三向一致

### 文档

- `docs/en|zh/cli.md`：workspace 节补 `scan` 命令行 + 语义段（定位 / 跳过规则 / 合并 / 确认 / 简写）；简写表补 `ws`
- `README.md` / `README_ZH.md` 命令速览补 `ezmk workspace scan [<dir>]`
- 教程 05（en/zh）新增「采纳现有项目：`ezmk workspace scan`」小节
- `CHANGES.md` 本条目；`plan.md` 1.4.0-dev.7 执行计划（详见 `plans/1.4.x/1.4.0-dev.7.md`）

### 测试

- 新增 8 个单测（`test_workspace.cpp`）：扫描（多深度排序 / 隐藏 / 嵌套根含子树排除 / 根自身非成员 / 空目录 / `/` 分隔 / POSIX 符号链接逃逸）+ merge（去重 / 顺序 / 追加 / 反斜杠与尾斜杠规范化 / 重复折叠）+ 写盘往返（新文件 load_from 可加载；更新保留 name/options/注释 + 成员合并）
- 新增 4 个 CLI 单测（`test_cli.cpp`）：scan 缺省值 / dir+flags / `ws` 简写展开（含 `ws → workspace scan` 记录与命令位置限定）/ 坏输入拒绝（>1 positional、未知 flag、`-w`）
- 新增 5 个集成测试（`test_integration_workspace.cpp`）：扫描生成 → `workspace list`/`build` 端到端（含依赖注入与运行输出）；合并保留 options+注释 + 重扫 up-to-date；`--dry-run` 不写盘；空目录不写；成员子目录定位向上更新根文件
- 全量 `test-all`：**988 用例 / 5770 断言零失败**（dev.6 基线 968/5612，+20 用例 / +158 断言；2 跳过为既有环境限制）

### 已知限制 / 跟进项

- **`scan --prune`（移除已消失成员）**：不进入本版本（移除是手工操作，避免扫描误删）。
- **成员依赖自动推断**（`[depends] workspace`）：不进入本版本（用户意图，扫描不猜测）。

---

## 1.4.0-dev.5 (2026-08-27) — 功能收口（watch `--` 透传 / workspace watch / tgz 别名 / sha256 边车）

1.4.0 第五个开发子版本，集中收口 1.3.x 各补丁明确延后的四项"小而独立"功能：① **`watch --run -- <args>` 参数透传**（1.3.4 延后）；② **`workspace watch` 命令组**（1.3.0 延后，`-w` 重定向扩展到 watch）；③ **`--format tgz` 别名**（1.3.5 延后）；④ **sha256 边车自动校验**（1.3.5 延后，`pkg install` 本地归档自动读取同目录 `.sha256`）。每项独立、低风险、互不依赖；**公共 API 无破坏性变更**（纯增量：新命令 + flag 别名 + 行为增强）。

### 新增 / 行为变更

- **`watch --run -- <args>` 透传**（`src/main.cpp` + `src/cli.cpp`）：watch 不再拒绝 positionals——`--` 后的参数在**每次**运行透传给被监视产物（复用 1.3.6 `run_executable` 的 `program_args` 通道，`warn_on_nonzero=true` 保持 watch 循环语义）；无 `--` 时行为不变
- **`workspace watch` 命令组**（`src/workspace_build.cpp` + `src/cli.cpp` + `src/main.cpp` + `include/ezmk/cli.hpp`）：`Command::WorkspaceWatch` + `WorkspaceOptions.watch_run`；成员级 watch——每个成员跑 `ezmk watch` 子进程（复用 `run_member` cwd 模型 + `print_prefixed` 前缀聚合），拓扑层顺序启动（依赖先，初始构建产物先就绪），`-j` 限流并行、`--stop-on-error` 沿用（成员 watch 非零退出 → 停止派发新成员）、Ctrl+C 各成员自行处理 SIGINT 后一起退出
- **`watch -w` 重定向**：`ezmk watch -w` ≡ `ezmk workspace watch`（watch 加入 build/test/clean 的 `-w` 家族；`--stop-on-error`/`--member` 无 `-w` 时按既有规则报错）
- **`ww` 别名**：`ww` → `workspace watch`（workspace 简写族，与 1.3.3 一致，仅命令位置生效）
- **`workspace watch --run`**：转发 `--run` 给 **executable** 成员（`static` 成员 watch 不带 `--run`——1.3.4 config-time gate 对库无意义）；`--` 透传归成员级（workspace 层拒绝 positionals）
- **`--format tgz` 别名**（`src/cli.cpp`）：`tgz`（大小写不敏感）归一化为 `tar.gz`，归档名仍 `name-version.tar.gz`；`tar.gz`/`zip` 行为不变
- **sha256 边车自动校验**（`src/pkg.cpp`）：`pkg install` 本地归档且无显式 `--sha256`/index 哈希时，自动读取同目录 `<archive>.sha256`（`<hash>  <filename>`，1.3.5 产出）并校验；**显式 `--sha256`/index 哈希始终优先**；URL 安装不信任伴生边车；边车缺失/格式非法（非 64 位十六进制）→ 跳过校验不阻断（新 i18n key `pkg_sha256_sidecar`，三向同步）
- **CLI help**：`workspace watch` 行 + `help_workspace_watch` 文案；`-w` 帮助文案扩展为 build/test/watch/clean（en/zh）

### 文档

- `docs/en|zh/cli.md`：watch 节补 `--` 透传、workspace 节补 `watch` 命令 + `-w` 扩展 + 并发注意（坑 1：依赖成员重建期间依赖者可能短暂读到半成品兄弟产物，拓扑先启动 + `--member` 缓解）、pack 节补 `tgz` 别名、pkg 节补边车自动校验（优先级/安全边界）
- `CHANGES.md` 本条目；`plan.md` 1.4.0-dev.5 执行计划（详见 `plans/1.4.x/1.4.0-dev.5.md`）

### 测试

- 新增 4 组 CLI 单测（`test_cli.cpp`）：watch `--` 透传（含 positionals 捕获、空缺省）、`workspace watch` 解析（`-j`/`--member`/`--run`/`-r`/`--stop-on-error`/positionals 拒绝）、`watch -w` 重定向（含 workspace-foreign flag 拒绝）、`ww` 别名；pack `--format` 补 `tgz`/`TGZ`/`Tgz` 归一化断言
- 新增 1 个 workspace watch 集成测试（`test_integration_workspace.cpp`）：后台启动 → orchestrator 起始行 → 三成员初始构建产物齐备 → touch 源文件 → 产物 mtime 更新（变更重建生效）→ kill 进程树
- 新增 3 个边车集成测试（`test_integration_report.cpp`）：边车存在自动校验（日志含 sidecar + 安装产物）、篡改边车 → `SHA-256 mismatch` 阻断、缺失/格式非法跳过 + 显式 `--sha256` 优先
- 快速测试：**887 用例 / 4995 断言零失败**（dev.4 非集成子集 885/4986，+2 用例）；全量 `test-all`：**968 用例 / 5588 断言零失败**（dev.4 基线 959/5492，+9 用例/+96 断言，3 跳过为既有环境限制）

### 已知限制 / 跟进项

- **`workspace watch --run` 的 `--` 成员级透传**：1.4.0 后续或 1.5.x。
- **watch 的 profile 热切换**：1.4.0 后续或 1.5.x。
- **workspace watch 并发**：依赖成员重建期间依赖者可能短暂读到半成品兄弟产物（下次重建自愈）；拓扑先启动缩小窗口，必要时 `--member` 只监视子集。

---

## 1.3.6 (2026-08-26) — 代码质量收口（技术债清理）

1.3.6 是 1.3.0 发布后的**补丁版本**，主题为**代码质量收口**（承接 1.3.5 后的质量分析结论）：`-Wall -Wextra` 清零、错误文案与实现一致、校验去噪、归档/运行逻辑去重、`run_tests` 机械拆分、测试文件按主题拆分。**纯重构零新功能**——不引入新 flag/配置/命令/i18n key；每个重构都有既有测试锁定（等价性/集成/全量回归）。**公共 API 无破坏性变更**。

### 变更

- **`-Wall -Wextra` 清零**：`detect_catch2` 删除未用参数 `depends`（同步唯一调用点）；`export.cpp` 的 `&&`/`||` 表达式补括号（逻辑本正确，纯可读性）
- **错误文案与实现一致**：`parse_language` 的 unknown-version 报错改为从 `ver_map` 键生成支持列表（旧硬编码文案缺 `98/03/26`，误导用户以为不支持）
- **校验去噪**：`consumer_std_min` 在消费者 `[project].language` 非法时**每进程只 warn 一次**（多包安装不再刷屏；首次语义不变）
- **归档遍历共享**：新增 `util::collect_stage_entries()`，`create_targz`/`create_zip` 复用同一遍历（相对路径/`/` 分隔/排序），两种归档布局保持逐文件一致（1.3.5 等价性测试锁定）
- **运行逻辑共享**：新增 `run_executable(exe, args, warn_on_nonzero)`，`project run` 与 `watch --run` 复用（running key/参数组装/阻塞运行/回显；`run` 转发退出码、watch 警告不退出）
- **`run_tests` 机械拆分**（~550 行单函数）：提取 `TestRunContext` + `run_catch2_tests`/`run_ezmk_tests`，`run_tests` 变薄调度（前置组装 + 按框架分发）；纯搬运，`git diff -w` 复核 + 全量回归锁定
- **测试文件按主题拆分**：新增 `test/test_integration_helpers.hpp`（共享 helper，`namespace ezi`）+ `test_integration_workspace.cpp` + `test_integration_report.cpp`（1.3.2/1.3.4/1.3.5）；`test_integration.cpp` 3757 → 2610 行；用例/断言数完全不变

### 文档

- `CHANGES.md` 本条目（无 cli.md/README 变更——零新功能）

### 测试

- 新增 3 个单测：unknown-version 文案含 `98/03/26`、`collect_stage_entries`（子目录/空文件/排序/斜杠）、`consumer_std_min` 去噪（双包安装只 warn 一次）
- 全量 **911 用例 / 5302 断言零回归**（1.3.5 基线 908/5283，+3 用例/+19 断言）；测试拆分后用例/断言数不变

### 已知限制 / 跟进项

- **build.cpp/pkg.cpp 全面重构**、**Catch2 结构化解析**：归 1.4.0。
- **cli.cpp 命令组拆文件**（`parse_*` 1272 行单文件）：2.0.0 前评估。
- **1.3.1~1.3.5 延后功能项**（`--run` 参数透传 / `workspace watch` / `tgz` 别名 / sha256 边车自动校验）：归 1.4.0。
- **旧二进制（<1.3.6）**：本版零新功能，无兼容差异。

### 发布（2026-08-26，tag `v1.3.6`）

- **GitHub Release**：windows-x64 zip + linux-x64 / macos-arm64 tar.gz + 独立 `ezmk.exe`/`ezmk-lua.exe`（含 `.sha256` 边车）已上传（`macos-x64` 仍无资产——`macos-13` runner 在 free tier 不分配，与 1.2.x/1.3.0/1.3.3 相同）
- **winget**：split manifests 已提交 `microsoft/winget-pkgs#424481`（`InstallerSha256` 取 Release 资产真实 digest `0d677b9a…`；`license/cla` 已 pass，CI 校验进行中，版主审批为发布后跟进项，不阻塞发布）
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.3.6（macos-arm64 `c889c5ee…` / linux-x64 `a98f5b75…` 真实 digest；仓库副本 `publish/homebrew/ezmk.rb` 同步）
- **pacman**：`publish/arch/PKGBUILD` `pkgver=1.3.6` + 源码 tarball 真实 digest `84d06d6a…`（2026-08-26 实测下载）；AUR 仍延后

---

## 1.3.5 (2026-08-25) — pack 多格式输出（`--format zip|tar.gz`）+ SHA-256 边车

1.3.5 是 1.3.0 发布后的**补丁版本**（1.3.x 系列最后一个规划补丁；与 1.3.1 ~ 1.3.4 相互独立、可并行）：`ezmk project pack --format zip|tar.gz` 产**多格式归档**（缺省 `tar.gz` 现状不变；zip 走 vendored miniz）——内容与 tar.gz **逐文件等价**（同一 stage 流程，仅归档器不同），`pkg install` 消费路径（`extract_archive`）早已支持 zip，端到端闭环。附带 **`.sha256` 边车**（两种格式统一）。**公共 API 无破坏性变更**（纯新增 flag + util + i18n key）。

### 新增 / 行为变更

- **`ezmk project pack --format <tar.gz|zip>`**：`zip` 产 `name-version.zip`（缺省 `tar.gz` 行为完全不变）；大小写不敏感；非法格式（如 `deb`）→ fatal（`cli_err_invalid_format`）
- **`util::create_zip`**：miniz `mz_zip_writer_*`；条目名与 `create_targz` 完全一致（相对 stage、`/` 分隔符统一——Windows 不产生反斜杠条目，坑 1；组件级路径安全校验防 `..` 逃逸，坑 2；遍历排序一致）
- **`.sha256` 边车**：pack 成功后写 `<archive>.sha256`（`<hash>  <filename>`，tar.gz 与 zip 统一；纯新增文件不影响既有消费）；与 `--precompiled` 可组合（预编译包也可选 zip）

### 文档

- `docs/cli.md`（zh/en）：pack 节补 `--format` 标志表 + `.sha256` 边车说明；命令表更新
- `README`（en/zh）：命令速览 pack 行补 `--format zip|tar.gz`
- `CHANGES.md` 本条目

### 测试

- CLI 解析：`--format zip`/`ZIP`/`tar.gz`/缺省 + 非法（`deb`/`tgz`）拒绝
- 集成：① zip 端到端（`pack --format zip` → `pkg install <zip>` 消费者侧编译成功）② 等价性（同项目 tar.gz/zip 解包后文件清单 + 内容 sha256 一致）③ 默认回归（无 `--format` → `.tar.gz`，不产 `.zip`）④ 非法格式 fatal ⑤ 边车（两种格式 `.sha256` 与 `crypto::sha256_file` 一致、含文件名）
- i18n：新增 `cli_err_invalid_format` 三向一致；`check-i18n.py` 通过（374 keys）

### 已知限制 / 跟进项

- **`.deb` / `.rpm` 等包管理器格式**：明确不做（`fpm` + `ezmk project install --prefix <staging>` 配方覆盖，non-goals 方向）；发布自动化不进 CLI。
- **`--format` 扩展其他归档（`tgz` 别名等）**与 **sha256 边车纳入 `pkg install --sha256` 自动校验**（与 index.toml 联动）：归 1.4.0 或后续评估。
- **旧二进制（<1.3.5）**：不认识 `--format` → 报 unknown option；新 flag 需 ≥1.3.5。

---

## 1.3.4 (2026-08-25) — watch 重建后自动运行（`ezmk watch --run`）

1.3.4 是 1.3.0 发布后的**补丁版本**（与 1.3.1 语言区间、1.3.2 测试报告、1.3.3 简写相互独立、可并行）：`ezmk watch --run` / `-r` —— 每次**成功**重建后**阻塞运行**产物，程序退出后 watch 继续监听（"改代码自动重跑"）。watcher 线程阻塞 = 程序运行期间天然暂停变更检测，退出后自动恢复——零进程管理。**公共 API 无破坏性变更**（纯新增 flag + i18n key）。

### 新增 / 行为变更

- **`ezmk watch --run` / `-r`**：每次成功重建后在 watcher 线程阻塞运行新产物；复用 `running` key / `run_command` / stdout-stderr 回显（与 `ezmk run` 的 I/O 行为一致）
- **生命周期（定死边界）**：阻塞运行，程序自行退出 → watch 恢复；非零退出 → `watch_run_exit_nonzero` **警告不退出**（watch 是循环非一次性 run）；Ctrl+C 与子进程同前台进程组一起终止（用户意图"全停"）；**拒绝** kill-重启 / detached 启动 / 仅缓存未命中时运行
- **类型门禁**：仅 `executable` 项目；`static`/`shared`/`utils` + `--run` → 启动 fatal（`cli_err_run_needs_executable`）
- **构建失败不运行**：只在 try 成功分支运行（绝不运行旧产物），catch 分支继续 watch
- **首次运行发生在第一次变更后**：初始构建不运行，与 `--no-build-on-start` 正交
- **默认行为完全不变**：无 `--run` 时与现状一致（`build_project()` 返回值本已存在，watch 不再丢弃）

### 文档

- `docs/cli.md`（zh/en）：watch 节补 `--run` 标志表 + 语义/生命周期说明（阻塞运行/非零退出警告/Ctrl+C 同进程组/长驻程序暂停检测）
- `CHANGES.md` 本条目

### 测试

- CLI 解析：`watch --run` / `-r` / 默认关闭 / 与 `--no-build-on-start` 正交
- 集成：① executable + `--run`：改源 → 轮询断言标记输出出现（两次变更 → 运行两次；初始构建不运行）② 编译错误 → 不运行、watch 存活、修复后恢复运行 ③ 非 executable + `--run` → 启动 fatal ④ 无 `--run` → 只有构建输出、无程序输出
- i18n：新增 `cli_err_run_needs_executable` / `watch_run_exit_nonzero` 三向一致；`check-i18n.py` 通过（373 keys）

### 已知限制 / 跟进项

- **`--run` 的 `--` 参数透传**（watch 现 `reject_positionals`）与 **`workspace watch` 命令组**：归 1.4.0 或后续评估。
- **kill-重启 / detached 启动 / 仅缓存未命中时运行**：§3.2 决策记录，定死边界不做。
- **旧二进制（<1.3.4）**：不认识 `--run`/`-r` → 报 unknown option；新 flag 需 ≥1.3.4。

---

## 1.3.3 (2026-08-25) — workspace 双字母命令简写

1.3.3 是 1.3.0 发布后的**补丁版本**（与 1.3.1 语言区间、1.3.2 测试报告相互独立、可并行）：为 1.3.0 的 **`workspace` 命令组**补齐双字母简写——`wl`/`wb`/`wt`/`wc` → `workspace list/build/test/clean`（`kAliases` 表加 4 行，沿用「组首字母 + 子命令首字母」规则，与 p/k/r 一致；无任何 `w*` 键冲突，与 `-w` 重定向 flag 正交）。**公共 API 无破坏性变更**（纯增量别名）。

### 新增 / 行为变更

- **workspace 简写**：`wl`/`wb`/`wt`/`wc` 在命令位置展开（`ezmk wb` ≡ `ezmk workspace build`），下游 `Command::Workspace*` 分发与 `--verbose` 展开记录（`wb → workspace build`）自动生效
- **命令位置限定不变**：`ezmk workspace wb` 仍报未知子命令（简写只在 `argv[1]` 生效）
- **workspace 命令接受 `-v`/`--verbose`**（1.3.3 附带）：此前 workspace 命令组（与 `-w` 重定向）会拒绝 `-v`——与其他命令组不一致，也使简写展开提示无法展示；现接受并忽略（workspace 无逐命令 verbose 语义）。纯增量（原报错输入现可解析）

### 文档

- `docs/cli.md`（zh/en）：命令简写表补 workspace 4 个 + workspace 简写说明（与 `-w` 正交、`w` 单字母与 `example` 组刻意不做）
- `CHANGES.md` 本条目
- **无新 i18n key**（全部复用既有错误消息）——`.def`/JSON/`locale_data.cpp` 零改动

### 测试

- CLI 解析：4 个展开断言（→ `Command::WorkspaceList/Build/Test/Clean`）+ flag/positional 透传（`--report`/`--member`/`-j`）+ 命令位置限定（`workspace wb` 报错）+ `--verbose` 展开记录 + 既有 p/k/r/u/h/v 简写回归
- i18n：三向一致性零改动（`check-i18n.py` 仍通过，371 keys）

### 已知限制 / 跟进项

- **刻意不做**：`completions/_ezmk` 加简写（与既有设计决定一致）、`w` 单字母（workspace 有子命令，单字母歧义）、**`example` 组简写（定死边界，不留后续评估）**。
- **`-w` 与 `w*` 简写组合的文档示例**：归 1.4.0 或后续评估。
- **旧二进制（<1.3.3）**：不认识 `wl`/`wb`/`wt`/`wc` → 报未知命令；新简写需 ≥1.3.3。

### 发布（2026-08-25，tag `v1.3.3`）

- **GitHub Release**：windows-x64 zip + linux-x64 / macos-arm64 tar.gz + 独立 `ezmk.exe`/`ezmk-lua.exe`（含 `.sha256` 边车）已上传（`macos-x64` 仍无资产——`macos-13` runner 在 free tier 不分配，与 1.2.x/1.3.0 相同）
- **winget**：split manifests 已提交 `microsoft/winget-pkgs#423828`（`InstallerSha256` 取 Release 资产真实 digest `e9a152c4…`；`license/cla` 已 pass，CI 校验进行中，版主审批为发布后跟进项，不阻塞发布）
- **Homebrew**：tap `3667808244/homebrew-eazymake` 公式已更新至 1.3.3（macos-arm64 `c74424b5…` / linux-x64 `a92f2264…` 真实 digest；仓库副本 `publish/homebrew/ezmk.rb` 同步）
- **pacman**：`publish/arch/PKGBUILD` `pkgver=1.3.3` + 源码 tarball 真实 digest `f67602c7…`（2026-08-25 实测下载）；AUR 仍延后

---

## 1.3.2 (2026-08-24) — 单元测试机器可读报告（`ezmk test --report`）

1.3.2 是 1.3.0 发布后的**补丁版本**（与 1.3.1 语言区间相互独立、可并行）：`ezmk test --report <fmt>[:<path>]` 产**机器可读测试报告**（JUnit XML 写文件，交给已有仪表盘/CI 渲染）——non-goals「原生单元测试仪表盘」条款（形态 A/B 拒绝）的**形态 C 替代方案**，文档与实现互相引用。**只做发射不做 UI**：历史/图表/HTML 渲染明确不做。**公共 API 无破坏性变更**（纯新增 flag）。

### 新增 / 行为变更

- **`ezmk test --report <fmt>[:<path>]`**：JUnit XML 写文件；缺省路径 `<proj_root>/.ezmk/test-results/junit.xml`（项目级、可 gitignore），自定义相对路径按项目根解析
- **Catch2 路径**：透传 vendor 自带 reporter（`-r <fmt>::out=<file>`，`junit`/`json`/`xml`/`sonarqube`…均可）；控制台 reporter 保持默认 → 现有摘要文本解析零回归；`--filter` 与 `--report` 可组合（报告只含过滤后用例）
- **EZMK 内置框架路径**：最小 JUnit 发射器——每测试文件一个 `<testsuite>`/`<testcase>`，失败/超时 → `<failure>`，编译/链接失败 → `<error>`（语义区分）；stdout/stderr 摘要**截断**（4KB/条）+ **全量 XML 转义**（`& < > " '`）；temp → rename 原子写；报告在失败门禁**之前**写出（CI 能看到失败详情）
- **格式门禁**：EZMK 仅支持 `junit`；`json` 等格式显式报错并提示改用 Catch2 框架（避免"换框架丢格式"的隐形陷阱）
- **`ezmk workspace test --report` 透传**（P1）：成员子进程透传 flag，每成员写自己的 `.ezmk/test-results/junit.xml`；成员失败汇总语义不变；build/clean/list 下 `--report` 明确拒绝
- **报告是附加产物**：`ezmk test` 退出码语义（失败门禁）完全不变

### 文档

- `docs/cli.md`（zh/en）：test 命令新增 `--report` 标志说明（格式/缺省路径/两框架差异/workspace 透传）；`workspace test` 命令行补 `--report`
- `docs/zh|en/non-goals.md`「原生单元测试仪表盘」条款：替代方案（形态 C）即本版（1.3.2 已引用，核对一致）
- `CHANGES.md` 本条目

### 测试

- CLI 解析：`--report junit` / `--report junit:路径` / 空格式拒绝 / `-w` 透传 / build/clean 拒绝
- EZMK 发射器单测：PASS/FAIL/TIMEOUT/编译失败/链接失败 → XML 内容断言；转义（`& < > " '`）；4KB 截断；原子写（无 `.tmp` 残留）；文件名转义
- 集成：EZMK 框架 `--report junit`（含失败用例 → 报告先于失败门禁写出 + 控制台摘要不变）、全过、自定义路径、非 junit 报错提示；Catch2 路径（离线跳过）；workspace 双成员各写各的报告
- i18n：新增 `cli_err_invalid_report` / `cli_report_test_only` / `test_report_not_supported` 三向一致；`check-i18n.py` 通过（371 keys）

### 已知限制 / 跟进项

- **历史 / 耗时对比 / 抖动分析 / HTML 渲染**：形态 B，non-goals 拒绝；外部工具。
- **`[test]` 配置字段**（声明式报告路径）与 **EZMK 侧 JSON 格式**：归 1.4.0 或后续评估。
- **旧二进制（<1.3.2）**：不认识 `--report` → 报 unknown option；新语法需 ≥1.3.2。

---

## 1.3.1 (2026-08-24) — 区间语言标准 + 包/消费者标准兼容校验

1.3.1 是 1.3.0 发布后的**补丁版本**，围绕 `[project].language` 的区间语法与安装期标准兼容校验。语义定死为 A（元数据 + 校验）：区间只表达**最低要求**（可选上界仅元数据），编译仍用单一精确标准（取 min）；**工具链能力表 + 编译协商（语义 B/C）预留 1.4.0**。**公共 API 无破坏性变更**（新语法 + 新字段 + 新警告，纯增量）。

### 新增 / 行为变更

- **区间语言标准**：`parse_language()` 支持 `">=C++11"`（单边下界）与 `"C++11..C++17"`（双边区间）；`LanguageInfo` 新增 `min_ver` / `max_ver`，`std_flag` 语义变为**生效标志**（取 min，与精确写法完全一致——`EZMK_LANG` 宏、缓存签名对精确/区间写法定点不变，改 max 不触发重建）
- **非法区间拒绝**：`C++17..C++11`（max < min）、`>C++11`（只支持 `>=`）、`C++11+`（不支持 `+` 后缀）、空区间端、`>=X..Y`、跨语言族区间（`C11..C++17`）
- **安装期标准兼容校验**：源码包（`compile_package`）与预编译包（`select_precompiled_archive`，ABI 措辞加强）在安装前比对包 `min_ver` 与消费者项目 `min_ver`，包最低要求更高 → **警告不 fail**（信息性，避免破坏现有包生态；严格化开关预留 1.4.0）；无消费者 `ezmk.toml`（全局/用户级安装）跳过；消费者 language 非法 → 警告并跳过
- **CMake 导出修复**：区间 `normalized_lang` 裸数字提取 bug（`"CPP11..CPP17"` → `CXX_STANDARD 1117`）改为直接读 `lang.min_ver`（→ `CXX_STANDARD 11`；CMake 语义「至少 N」与 min 天然对齐）

### 文档

- `docs/config_file.md`（zh/en）：`language` 新增「区间语法」小节（语法表 + 语义 + 非法形式）；`language` 字段说明更新
- `docs/package-authoring.md` / `docs/pkg.md`（zh/en）：包作者应声明**最低**兼容标准（区间写法）
- `docs/faq.md`（zh/en）：「invalid language format」补区间正例与语义；修正无版本号写法（`"C++"` → C++17 / `"C"` → C11 按默认值）
- `CHANGES.md` 本条目

### 测试

- 解析层：区间合法/非法/精确值回归单测（含 `>=GNUCPP11` / `>=C` 默认 11 / `C++03` min=3）
- 安装校验：高/低/无消费者项目三态 + 区间声明参与 + 预编译 ABI 措辞（stderr 捕获断言）
- 导出：区间导出 `CXX_STANDARD 11`（防 1117）+ 精确值导出不变回归
- i18n：新增 `config_err_invalid_lang_range` / `pkg_warn_std_mismatch` / `pkg_warn_std_mismatch_precompiled` 三向一致 + `config_err_invalid_lang` 文案更新；`check-i18n.py` 通过

### 已知限制 / 跟进项

- **工具链能力表**（`max_supported_std(family, version)`，语义 C 铺路）与**编译协商（语义 B）**（包按 `max(包min, 消费者标准)` 重编）：**预留 1.4.0**，本版明确收口不实现
- **标准校验严格化开关**（warn → error 可配）与 **import.cpp `CXX_STANDARD` 映射**（`src/import.cpp:446-447` 硬编码 C++17）：预留 1.4.0
- **`+` 后缀别名 / 双边区间「验证到 max」（CI 矩阵）/ header-only 包标准声明**：1.4.0 或后续评估
- **旧二进制（<1.3.1）读区间配置** → 报 invalid language：可接受（新语法需 ≥1.3.1）

---

## 1.3.0 (2026-08-21) — Workspace 工作区 + i18n 语言变体 + 消费命令总是自动构建

1.3.0 是 1.2.x 收官后的**首个功能 minor**（延续 1.0.0 → 1.1.0 → 1.2.0 的节奏），按 dev（功能）→ pre（收口）两阶段推进。dev.1 ~ dev.5 落地三大主题，pre.1 完成用户触达文档与发布门槛预核对。**公共 API 无破坏性变更**（新增命令组 / 配置文件 / 字段 / 变体标签均为纯增量，单项目路径零改动；`test`/`pack --precompiled` 行为收敛为总是增量构建属修复性变更）。

### 新增 / 行为变更（dev 汇总）

- **Workspace（工作区）**：`ezmk-workspace.toml`（`[workspace] members` + `[workspace.options]`）声明成员集合；`ezmk workspace list/build/test/clean` 批量管理；Kahn 拓扑分层 + 层内并行；`-w` 重定向（`ezmk build -w` ≡ `ezmk workspace build`）、`--member` 含依赖闭包、`--stop-on-error` 停派发；成员 `[depends] workspace` 声明**单向非循环依赖**，构建时兄弟产物**自发现注入**（`-I/-L/-l` 存在性门控、零环境变量）；编译/链接命令 >16K 走 GCC 响应文件兜底；跨成员增量（库 `.cpp` → 依赖者只重链、库 `.h` → 依赖者经 depfile 重编）
- **i18n 语言变体**：BCP 47 标签归一化（`zh_CN`/`zh-CN`/`zh_CN.UTF-8` → `zh-CN`）；`locale/zh-TW.json` 繁体变体（继承式，只写差异键）；回退链 变体 → 基础 → 英文；`check-i18n.py` 变体校验（子集合法 / 多余键报错 / extends 校验）
- **消费命令总是自动构建**：`ezmk test` / `pack --precompiled` 移除产物存在性门控，一律先增量构建再消费（消除陈旧产物陷阱）
- 各 dev 子版本的详细条目见下（dev.1 ~ dev.5）

### pre.1 文档收口

- `docs/cli.md`（zh/en）：新增 `workspace` 命令组节（命令表 + `-w`/`--member`/`--stop-on-error`/`-j` 语义 + 注入与增量说明 + 纯容器根提示）；`EZMK_LANG` 变体标签与回退链说明；`test`/`pack --precompiled` 总是先构建说明
- `docs/config_file.md`（zh/en）：`[depends] workspace` 字段与约束说明
- README（zh/en）：命令速览补 workspace；高级特性表新增工作区批量管理
- 教程（zh/en）：新增第 15 章「工作区：批量管理一组项目」+ 索引
- non-goals「多项目工作区」条款复核（`e25232d` 已落地，与实现一致）
- **API 稳定性承诺扩展**（本条目上方）：workspace 命令组 / `ezmk-workspace.toml` / `[depends] workspace` / `EZMK_LANG` 变体标签纳入永久稳定

### 测试

- 全量回归：**863 用例 / 5007 断言零失败**（dev.5 基线；3 跳过为既有环境限制）；i18n 三向一致（`check-i18n.py`，365 键 × en/zh + zh-TW 变体）
- dev 各子版本测试汇总：workspace 单测 42 用例（解析/定位/校验/拓扑/注入/响应文件）+ 集成 15 用例 + i18n 变体 8 用例 + 陈旧产物陷阱 2 用例

### 已知限制 / 跟进项

- **shared 运行时成员依赖 / 成员级过滤（按标签）/ `cc` 批量生成**：归 2.0.0 或后续评估
- **完整构建图**（环 / 版本约束 / 平台矩阵 / 可编程图）：non-goals，明确拒绝（见 `docs/zh|en/non-goals.md`）
- **更多语言变体**（`en-GB`/`en-US`）与完整 BCP 47（脚本/地区扩展）：机制就绪，按需添加
- **产物新鲜度时间戳校验**：本版采用「总是构建」语义，不引入时间戳比较；归 2.0.0 评估
- **AUR**：新账户注册未开放，`publish/arch/PKGBUILD` 自取 + `makepkg -si` 为主；账户开通后补 AUR 提交
- **winget**：1.3.0 PR（`microsoft/winget-pkgs#422754`）已提交，待 CI + 版主人工审批（1.2.1 `#419171` / 1.2.4 `#420487` / 1.2.5 `#421464` 仍在队列，为发布后跟进项）
- **macOS Intel（x64）**：仍无预编译产物（`macos-13` runner 在 free tier 不分配）——与 1.2.x 相同；Homebrew 公式仅 arm64 + Linux

---

## 1.3.0-dev.1 (2026-08-19) — Workspace 配置、定位与依赖校验

1.3.0（Workspace 工作区）第一个开发子版本，落地工作区功能的**配置与定位层**：定义独立于 `ezmk.toml` 的 `ezmk-workspace.toml`（`[workspace]` 的 `name` 可选 / `members` 必填非空 + `[workspace.options]` 的 `default_jobs` / `stop_on_error`），`locate_workspace_root()` 从任意子目录最多向上 5 层定位工作区根（与 `locate_project_root` 对称、互不干扰），并在配置期完成**成员校验**（路径逃逸 / 存在性+ezmk.toml / 嵌套）与**成员依赖校验**（`[depends] workspace` 引用解析、DFS 环检测含自环、被依赖成员类型须 `static`）。**公共 API 无破坏性变更**（新配置文件 + `config.hpp` 新可选字段，均为纯增量；不暴露 CLI，命令组归 dev.2）。

### 新增 / 行为变更

- **`include/ezmk/workspace.hpp` + `src/workspace.cpp`**：独立于单项目解析的 workspace 模块——`Options` / `Member` / `Workspace` 结构；`locate_workspace_root()`（5 层上溯）；`load_from()`（定位 + 解析 + 成员校验 + 依赖校验一站式）；`validate_member()`（路径安全违规抛错，存在性/嵌套标记 `valid=false`）；`validate_ws_deps()`（引用解析按「完整相对路径或唯一末段」，歧义末段报错要求全路径；三色 DFS 环检测含自环，错误携带环路径如 `a -> b -> a`；被依赖成员非 `static` → 配置期报错；依赖无效成员 → 引用方标记无效）
- **`ezmk-workspace.toml` 解析**（`src/workspace.cpp`）：复用 toml11；`[workspace]`（`name` 可选、`members` 必填非空字符串数组）+ `[workspace.options]`（`default_jobs` 非负整数缺省 0、`stop_on_error` 布尔缺省 false）；非法格式（缺/空 members、非字符串数组、负 jobs、未知节/键）→ 明确报错（含文件路径与字段名）
- **成员安全校验**：相对路径、无 `..` 逃逸、无绝对/盘符/UNC；`weakly_canonical` 解析后仍在根内（符号链接出根 → 拒绝）；成员目录不存在 / 无 `ezmk.toml` / 内含 `ezmk-workspace.toml`（嵌套）→ 标记 invalid（执行时跳过不阻断）
- **`[depends] workspace` 新字段**（`include/ezmk/config.hpp` `DependsSection` + `src/config.cpp`）：成员 `ezmk.toml` 可声明对兄弟成员的依赖（末段或完整相对路径）；未声明时为空向量，既有解析/构建零影响
- **i18n**：新增 `workspace_err_*` 16 键（X-macro 三向一致，`check-i18n.py` 通过）

### 测试

- 新增 `test/test_workspace.cpp` **28 用例 / 89 断言**：解析（members/options/缺省/非法格式）+ 定位（0/5 层/无文件/与项目根互不干扰）+ 成员校验各拒绝分支（缺失目录 / 无 ezmk.toml / 嵌套 / `../` / 绝对路径 / 盘符 / 符号链接出根）+ 依赖（basename/完整路径引用、未知引用、自环、A→B→A 环、非 static 被依赖、依赖无效成员、同名末段歧义）
- 全量回归：**822 用例 / 3922 断言零失败**（基线 794 / 3769，+28 用例；3 跳过为既有环境限制）

### 已知限制 / 跟进项

- **`ezmk workspace` 命令组未落地**（`list`/`build`/`test`/`clean` 与拓扑构建、并行执行、兄弟产物注入归 **dev.2**）：本版仅提供配置/定位/校验能力，`Workspace` 结构由 dev.2 消费
- **dev.2 依赖本版**：命令执行消费 `Workspace` 结构与校验结果；拓扑排序消费 `ws_deps`；环与类型在配置期 fail-fast 已由本版保证

---

## 1.3.0-dev.2 (2026-08-21) — workspace 构建命令与并行

1.3.0（Workspace 工作区）第二个开发子版本，落地工作区功能的**命令与执行层**：`ezmk workspace` 命令组（`list`/`build`/`test`/`clean`）+ 成员依赖图的拓扑执行（Kahn 分层、层内并行）+ **兄弟产物注入（成员自发现，零环境变量）** + 命令行长度兜底（响应文件）。至此「共享基础库 + 多个可执行文件」的 monorepo 可一次命令全量构建，增量语义正确（改库 `.cpp` → 依赖者只重链；改库 `.h` → 依赖者经 depfile 自动重编）。**公共 API 无破坏性变更**（新命令组 + `-w` 重定向 + 新 flag 均为纯增量，单项目路径零改动）。

### 新增 / 行为变更

- **`ezmk workspace` 命令组**（`src/workspace_build.cpp` + `src/main.cpp`）：
  - `list`：打印根路径与每成员（name/type/deps），invalid 成员标 `(invalid: <原因>)`
  - `build` / `test`：`[-j N] [--stop-on-error] [--member <name>...]`；`test` 无测试的成员跳过（不报错）
  - `clean`：按拓扑逆序逐成员 `ezmk clean`（不支持 `--stop-on-error`，parse 期拒绝）
  - **`--member` = 目标成员 + 依赖闭包**（按拓扑先构建依赖保证产物新鲜）；单成员不构建闭包 → `cd <member> && ezmk build`
  - **`-w` / `--workspace` 重定向**（附在 `build`/`test`/`clean` 上）：`ezmk build -w` ≡ `ezmk workspace build`；非「项目 + workspace 叠加」
  - 纯容器根（有 `ezmk-workspace.toml` 无 `ezmk.toml`）`ezmk build` → 提示改用 `ezmk workspace build`
- **Kahn 拓扑分层**（`src/workspace.cpp` `topo_layers`）：依赖层先构建、同层互相无依赖可并行；环已在 dev.1 配置期拒绝，此处仅防御断言
- **子进程执行模型**：每成员独立 `<ezmk> build/test/clean` 子进程（cwd = 成员目录，缓存/Lua 状态/输出天然隔离）；层内 `util::ThreadPool` 并行；输出带成员前缀；摘要含 succeeded/failed/skipped；**`--stop-on-error` 精确语义**：失败后停派发（本层未启动 + 后续层 skipped）、在跑成员自然结束不 kill、`clean` 不支持
- **兄弟产物注入 = 成员自发现**（`src/build.cpp` `resolve_ws_injection`）：成员 `[depends] workspace` 非空时，构建进程自行 locate/load workspace → 注入 `-I <ws>/<m>/include`（存在才加）+ `-L <ws>/<m>/build -l<m>`（`lib<m>.a` 存在才加；MSVC 走完整 `<m>.lib` 路径）；**零环境变量**（长度与 workspace 规模无关，大型项目不炸，坑 1）；注入 `-I` 进入 `extra_includes` → **编译签名含注入参数**（注入变化 → 依赖者自动重编）；兄弟产物缺失 → 提示「先 `ezmk workspace build`」后继续（链接失败自然报错）
- **命令行长度兜底**（`src/cache.cpp` `join_args_with_response_file`）：编译/链接命令 >16K 字符 → 改写为 GCC 响应文件 `@<rsp>`（参数逐行写入 `<tmp>/ezmk-<n>.rsp.tmp`，一行一个参数、含空格路径天然安全）；`<compiler> @<rsp>` 保持命令短小；使用后删除、残留由既有 stale-temp 清理兜底；MSVC 侧不触发（其响应文件语法不同，见 dev.2 §3.5）
- **增量语义验证**（2.6）：库 `.cpp` 变 → 库重编 + 依赖者**重新链接**（main.o 缓存命中不重编）；库 `.h` 变 → 依赖者**重新编译**（注入 `-I` 进入预处理器，depfile `-MD` 自动收录兄弟头文件，头哈希驱动重编）
- **i18n**：新增 `workspace_*`/`help_*` 命令相关 28 键（X-macro 三向一致，`check-i18n.py` 通过）

### 测试

- 新增 `test/test_workspace_build.cpp` **14 用例 / 204 断言**：拓扑分层（无依赖单层/线链/菱形/扇出/无效成员排除）+ 注入解析（include 注入/产物缺失上报/`-L -l` 拼装/MSVC `<name>.lib` 命名/无 workspace/未知引用/非 static 拒绝）+ 响应文件（阈值不触发保持原样/超阈值 `compiler @<rsp>` 与内容逐行校验/含空格路径引号与单行语义）+ **子进程冒烟**（临时 lib+app workspace：构建成功与产物、应用运行输出、noop 重建 main.o 字节不变、库 `.cpp` 变只重链不重编（输出 sum=5→6）、库 `.h` 变触发重编（OFFSET 内联 → main.o 变化 + sum=106）、clean 语义与重建）
- 全量回归：**836 用例 / 4126 断言零失败**（dev.1 基线 822 / 3922，+14 用例 / +204 断言；3 跳过为既有环境限制；Windows 子进程冒烟带 AV 文件锁重试守卫）

### 已知限制 / 跟进项

- **`ezmk workspace test` 的 `[test-opts]` 透传**（`--framework`/`--filter` 等）与集成测试（3 成员依赖构建顺序 / 失败汇总 / 校验拒绝矩阵 / CI 冒烟步骤）归 **dev.3**
- **dev.3 依赖本版**：集成测试消费命令组、拓扑执行与摘要格式
- **Windows 平台**：成员子进程链接重写产物偶发 `Permission denied`（杀软占用，与既有 rename 测试同类）——冒烟测试已带单次重试守卫；`workspace clean` 与单项目 `clean` 一致只清缓存/临时目录（`build/` 产物保留）

---

## 1.3.0-dev.3 (2026-08-21) — workspace 测试与 CI

1.3.0（Workspace 工作区）第三个开发子版本，用**集成测试 + CI 自举**把 dev.1/dev.2 的行为固化：依赖构建顺序（库先于可执行文件）、跨成员增量（库 `.cpp` → 依赖者只重链；库 `.h` → 依赖者经 depfile 重编）、并行构建、失败汇总与 `--stop-on-error`、`--member` 闭包、成员内独立构建、注入零环境变量、以及全部校验拒绝分支（路径逃逸 / 环 / 非 static 被依赖 / 嵌套 / 成员缺失）都有可重复的断言；CI 追加 workspace 冒烟步骤。**公共 API 无破坏性变更**（本版无产品代码变更，仅一处可测试性重构：`resolve_jobs` 从匿名命名空间提取为公共纯函数，行为逐字节不变）。

### 新增 / 行为变更

- **集成测试**（`test/test_integration.cpp`，tag `[integration][workspace][1.3.0]`，15 用例，夹具为含空格路径的 3 成员 workspace）：
  - `workspace list` 成员/类型/依赖展示；`workspace build -j 2` 全成功 + 产物落位 + 应用运行输出
  - **依赖构建顺序**：strutil 层输出先于两个 app 层（层序确定性，层内顺序不断言）
  - **跨成员增量①（库 .cpp 变）**：strutil 重编（"0 cached, 1 compiled"）+ 两 app 缓存命中（"1 cached, 0 compiled"）→ 只重链（运行输出 sum=5→6）
  - **跨成员增量②（库 .h 变）**：三成员全部重编（"0 cached, 1 compiled" ×3，依赖者 depfile 含注入 `-I` 的库头）→ 重编生效（输出 sum=105）
  - `workspace test`：tool-a 带 `[test]`（ezmk 框架）→ `[PASS]`；无测试成员跳过（不报错）
  - `workspace clean`：清各成员 `.ezmk/cache`（与单项目 clean 语义一致，`build/` 产物保留——设计文档同步修正）
  - **失败汇总**：tool-b 编译失败 → strutil/tool-a 完成 + "2 succeeded, 1 failed"，退出码非零
  - **`--stop-on-error`（坑 3 锁定）**：strutil（依赖层）失败 → 两个依赖者整层 skipped（"0 succeeded, 1 failed, 2 skipped"），无产物残留
  - **`--member` 闭包（坑 2 锁定）**：`--member tool-a` 构建 tool-a + 依赖 strutil（tool-b 不构建）；完整相对路径等价；未知成员 → fatal
  - **成员内独立构建**：`cd apps/tool-a && ezmk build` 只构建 tool-a（注入已存在产物、无 "Archiving libstrutil.a"、不触发闭包）
  - **注入零环境变量（坑 1 锁定）**：`EZK_WS_DEPS`/`EZK_WS_ROOT` 置垃圾值 → 构建仍成功（注入来自 workspace 文件自发现，非环境变量）
  - **校验拒绝**：`../` 逃逸 / tool-a↔strutil 环 / 依赖 executable 非 static / 嵌套 workspace 文件（成员 + 引用方标记 invalid，剩余成员照常构建）/ 缺失成员目录（invalid 标记 + 不阻断）
  - **纯容器根提示**：仅 workspace 文件无 ezmk.toml → `ezmk build` fatal 提示；根同时是项目 → 行为不变
- **单元测试补全**（`test/test_workspace.cpp` + `test/test_workspace_build.cpp`）：`resolve_member_ref`（完整路径优先 / 唯一末段 / 未知 / 歧义末段 → nullopt）+ `resolve_jobs`（`-j` 显式 > `default_jobs` > hardware_concurrency）
- **CI**（`.github/workflows/ci.yml`）：ubuntu job 追加「Workspace smoke (1.3.0-dev.3)」——`$RUNNER_TEMP` 内构造 3 成员 workspace → `workspace list` + `build -j 3` + **二次构建增量断言**（`grep -qE "[1-9] compiled"` 不命中 = 零重编）+ 产物落位检查 + `workspace clean`（`EZMK_LANG=en` 保证断言确定性）

### 测试

- 新增 **17 用例**：2 单测（`resolve_member_ref` / `resolve_jobs`）+ 15 集成（workspace）
- 全量回归：**853 用例 / 4229 断言零失败**（dev.2 基线 836 / 4126，+17 用例 / +103 断言；3 跳过为既有环境限制；workspace 集成测试 5 连跑稳定）

### 已知限制 / 跟进项

- **dev.4（i18n 语言变体）与 dev.5（消费命令总是自动构建）**：与 workspace 主线并行，规划中
- **`--stop-on-error` 同层并行成员**：失败时同层尚未启动的成员按调度时机计 skipped 或已完成——确定性断言用「依赖层失败 → 后续层整层 skipped」的构型（本版用例 9）；同层时序用例留待后续评估
- **CI workspace 冒烟**：增量断言依赖英文 locale（已显式 `EZMK_LANG=en`）；GitHub runner 默认 en_US 一致

---

## 1.3.0-dev.5 (2026-08-21) — 消费命令总是自动构建

1.3.0 第五个开发子版本（与 workspace 主线并行的最后一个 dev），把**消费构建产物**的命令语义统一为「**先增量构建 → 产物新鲜 → 再消费**」：`ezmk test` 与 `ezmk project pack --precompiled` 移除「产物存在性门控」，改为**总是先 `build_project`**（增量缓存保证产物新鲜时仅一行提示 + 秒过），消除「改源码后旧产物仍在 → 测试跑旧代码 / 打包打旧包」的陈旧产物陷阱。**公共 API 无破坏性变更**（纯行为收敛，无新命令/配置/文件；`run`/`install`/`watch` 本就总是构建、源码包 `pack` 与 `cc`/`export`/`import`/`clean` 维持现状）。

### 新增 / 行为变更

- **`ezmk test` 总是先构建**（`src/build.cpp` `run_tests()`）：删除 `check_built()` 存在性门控与 `project_built` 变量，无条件 `build_project`（增量）后再收集/编译/运行测试；`utils` 类型例外保留（无编译产物，构建无意义，与旧门控对 utils 恒返回「已构建」一致）；构建失败 → fatal「project build failed, cannot run tests」
- **`ezmk project pack --precompiled` 总是先构建**（`pack_project()`）：`--precompiled` 分支删除存在性门控，无条件 `build_project`（增量）；**打包前产物复核保留**——构建未产出 `lib<name>.a` 时 fatal，不静默打包过期产物
- **源码包（默认 `pack`）不变**：平台无关、消费者侧编译，打包 `src/`+`include/`+`ezmk.toml` 与产物无关，不触发构建
- **语义统一表**：run / install / watch（总是构建，不变）| test（存在性门控 → **总是构建**，utils 除外）| pack --precompiled（存在性门控 → **总是构建**）| pack 源码包 / cc / export / import / clean（不消费产物，不变）
- **workspace 联动**（自动受益）：`ezmk workspace test` 逐成员透传单项目 `ezmk test`，成员测试同样获得「总是构建」语义，无需额外改动

### 测试

- 新增 `test/test_integration.cpp` **2 用例**（`[integration][1.3.0-dev.5]`，陈旧产物陷阱回归锁定）：
  - **`ezmk test` 用新产物**：改项目源码（`answer()` 1→2）+ 改测试预期后**直接** `ezmk test`（中间不构建）——总是构建重编 `answer.o`，测试链接新值通过（旧门控下跳过构建、链接旧 `.o`、测试必失败）；产物新鲜时第二次 `ezmk test` 全缓存命中（"2 cached, 0 compiled"，无重编译）
  - **`pack --precompiled` 用新产物**：改静态库源码后**直接** pack——总是构建重编 `sp.o`，归档 sha256 变化（旧门控下打包过期 `lib<a>.a`、hash 相同）；产物新鲜时再次 pack 全缓存命中（"1 cached, 0 compiled"，无重编译）
- 全量回归：**863 用例 / 5007 断言零失败**（dev.4 基线 861 / 4990，+2 用例 / +17 断言；3 跳过为既有环境限制；连续两轮稳定）

### 已知限制 / 跟进项

- **`check_built` 产物新鲜度校验**（比较时间戳而非存在性）未引入：本版采用最简「总是构建」语义，增量缓存保证近零开销；如需时间戳比较归 **2.0.0** 或后续评估
- **dev 阶段全部完成**：dev.1 ~ dev.5 收口；下一阶段 **pre.1（文档与发布收口）**——cli.md workspace 节 / README 命令速览 / 教程 / `EZMK_LANG` 变体说明 / non-goals 条款更新 / 发布门槛复核

---

## 1.3.0-dev.4 (2026-08-21) — i18n 语言变体（locale variants）

1.3.0 第四个开发子版本（与 workspace 主线并行），落地**语言变体**支持：BCP 47 风格变体标签（`zh-TW`/`en-US`/`zh_CN`/`zh_CN.UTF-8` 等）可显式选择并命中变体专属文案；变体文件**继承基础语言**（只写差异键，缺键回退）；回退链 **变体 → 基础 → 英文** 保证任何新键（如 workspace 的 `workspace_*`）在变体未转写时不出现 `{???}`。首个变体文件 `locale/zh-TW.json`（繁体中文 365 键全量转写）。**公共 API 无破坏性变更**（`i18n.hpp` 仅新增 `normalize_locale_tag`；`EZMK_LANG=en`/`zh` 精确值结果与现状逐字节一致）。

### 新增 / 行为变更

- **`normalize_locale_tag()`**（`src/i18n.cpp`，新公共 API）：BCP 47 风格标签归一化——去 `.编码` 后缀（`zh_CN.UTF-8` → `zh_CN`）、`_`/`-` 统一分隔、首段小写语言（2-3 字母）+ 次段大写地区（2 字母）→ 规范形 `zh-TW`；非法输入（空 / 非字母 / 超两段，含脚本标签 `zh-Hant-TW`）→ 空串回退检测逻辑
- **`detect_language()` 重写**：EZMK_LANG / Windows `GetUserDefaultLocaleName` / POSIX `$LANG`/`$LC_ALL` 三路统一走 `normalize_locale_tag`；有数据守卫放宽为「规范标签或其首段有 embedded/runtime 数据」——`zh-CN` 现返回完整标签 `zh-CN`（init 层回退到 `zh`，行为等同现状）；`zh-TW` 系统/POSIX `zh_TW.UTF-8` 现命中繁体
- **`init()` 继承加载**：目标标签拆分为**基础语言 + 变体**——先加载基础语言（runtime > embedded，优先级不变），再叠加变体文件（`locale/<tag>.json` 存在则逐键覆盖，缺键继承基础；不存在 → 纯回退不报错）；`g_current_lang` 记录实际生效标签（纯回退时记基础语言）；未知基础语言 → 英文兜底
- **`parse_locale_json` 覆盖模式**（overlay 参数）：变体加载时不 `g_strings.clear()`，逐键覆盖；新增 `meta.language` 与加载标签一致性校验（变体文件必须声明自己的标签）
- **`locale/zh-TW.json`**（365 键全量繁体转写）：术语对齐（構建/編譯/連結/快取/封存/標頭檔/原始碼/原始檔/依賴/專案/測試/執行/監聽/偵測/組態/範圍/使用者/全域/鉤子/巨集/字串/陣列/布林值/函式/回傳/指令/儲存庫/套件/範例/預設/建立/產生/旗標/指令碼/執行緒 等），占位符/路径/命令名/代码记号原样保留；`meta.extends = "zh"` 继承式
- **`check-i18n.py` 变体规则**：自动发现 `locale/*.json` 中除 en/zh 外的变体——键**只允许子集**（缺键=继承，合法）/ **多余键报错**（防漂移）/ `meta.language` 必须等于文件名 / `meta.extends` 缺省取标签首段、显式声明时基文件必须存在

### 测试

- 新增 `test/test_i18n.cpp` **8 用例**：归一化（规范形/下划线/编码后缀/大小写/前导尾随分隔符宽容/非法含脚本标签）+ detect 全路径（`zh-TW` 完整标签 / `zh_CN.UTF-8` 归一化 / 未知标签回退不粘滞）+ 继承加载（`zh-TW` 覆写 `zh` 且互异 / `zh-CN` 无变体文件回退 `zh`（含下划线拼写）/ 临时部分变体 `zh-HK.json` 验证缺键继承基础 + 占位符可格式化 / `xx` 英文兜底）+ **穷举回归扩到 en/zh/zh-TW 三语言**（365 键 × 3 语言零 `{???}`）
- `check-i18n.py` 通过（365 键 × 2 基础 + 1 变体）；负向验证：变体多键 → 报漂移错误
- 全量回归：**861 用例 / 4990 断言零失败**（dev.3 基线 853 / 4229，+8 用例 / +761 断言——穷举回归新增 zh-TW 语言 365 键；3 跳过为既有环境限制）

### 已知限制 / 跟进项

- **仅 `zh-TW` 一个变体**：`en-GB`/`en-US`（英文变体差异极小，收益低）与完整 BCP 47（脚本/地区扩展如 `zh-Hant-TW`）按需添加——机制已就绪（`normalize_locale_tag` 对超两段标签返回空串回退，属明确收口）；归 2.0.0 或后续评估
- **`zh-TW.json` 术语以台湾 IT 习惯转写**：个别术语如后续需微调（如「快取」vs「緩存」），直接改差异键即可，回退链保证不缺键
- **dev.5（消费命令总是自动构建）**：与主线并行的最后一个 dev 子版本，规划中

---

## 1.2.5 (2026-08-19) — 测试缓存签名修复 + 默认包格式改为源码包

1.2.x 稳定线补丁，合并两项：① 合入 1.2.4 之后 main 上未发布的修复（`ezmk test` 测试源缓存签名校验、`embed-examples.py` 剪枝）；② **`ezmk project pack` 默认包格式改为源码包**——`src/`（按 `[compile].src_dirs`）+ `include/` + `ezmk.toml`（原样），平台无关、消费者侧编译；旧预编译行为收敛为显式 `--precompiled`（产物逐字节等价）。**公共 API 无破坏性变更**（新 flag 纯新增；默认值调整以 `--precompiled` 显式兼容）。

### 新增 / 行为变更

- **`ezmk project pack` 默认源码包**（`src/build.cpp`）：默认产出源码包（`src_dirs` + `include/` + `ezmk.toml` 原样、无 `precompiled` 标记）；类型校验放宽为任意类型（安装侧本就按静态库编译）；不要求先构建；打包前剪枝 `build/` / `.ezmk/` / `.git` 与二进制残留
- **`--precompiled`**（`src/cli.cpp` + `include/ezmk/cli.hpp`）：保留旧行为——仅 `static` 项目、产物缺失自动构建、归档 `include/` + `lib/` + 追加 `precompiled = true` 标记（与旧默认逐字节等价）；`-v` 的 index.toml 片段 `platform` 字段仅预编译包输出（源码包平台无关）
- **修复（合入 01807bb，随本版发布）**：`ezmk test` 测试源缓存从未做编译选项签名校验（`record.compile_options_signature` 永空 → 每次全量重编译）——新增 `validate_test_cache_signature`（Catch2 与 ezmk 框架两路径），第二次 `ezmk test` 即缓存命中；`embed-examples.py` 剪枝构建残留与二进制扩展名（UnicodeDecodeError）
- 同批祖先修复随行：CI 双失败修复（.gitattributes eol=lf / embed 字节精确输出 / bootstrap repo add）、pkg `expected_sha256` string_view 悬垂 UB 修复

### 测试

- 新增集成测试（`[1.2.5]`）：源码包 `pkg install` 端到端（消费者侧编译、无 precompiled 标记）+ `--precompiled` 回归（标记 + `lib/` 产物）+ 非 static 项目 `--precompiled` 拒绝 + 任意类型源码包打包成功
- 全量回归：**794 用例 / 3769 断言零失败**（基线 793 / 3755，+1 用例；3 跳过为既有环境限制）

### 已知限制 / 跟进项

- **源码包与预编译包归档同名**（`<name>-<version>.tar.gz`）：一次 pack 仅一种格式；同时发布两格式需用不同 `--output` 目录
- **macOS Intel（x64）**：仍无预编译产物（`macos-13` runner 在 free tier 不分配，job 持续排队）——与 1.2.0/1.2.1 相同
- **winget**：1.2.5 PR（`microsoft/winget-pkgs#421464`）已提交，待 CI + 版主人工审批（1.2.4 PR `#420487`、1.2.1 PR `#419171` 仍在队列）

---

## 1.2.4 (2026-08-18) — 仓库文件夹包支持（repo 托管目录形式包）

1.2.x 稳定线补丁：打通「仓库托管目录包」——按名安装解析出的包路径为目录时复用 dev.7 的文件夹安装（`install_from_directory`），`index.toml` 增可选 `type = "dir"` 标注（目录包无归档 hash，sha256 省略且跳过校验）；header-only / 源码包可免打包、以 git 目录形式托管。**归档包零影响，公共 API 无破坏性变更**（index 字段纯增量，命令/配置不变）。

### 新增 / 行为变更

- **按名安装目录分支**（`src/pkg.cpp`）：repo 解析出的 `archive_path` 为目录时走 `install_from_directory`（目录结构校验 + 源码编译/安装，与 `pkg install <dir>` 同路径）；归档分支（`extract_archive`）不动、互斥
- **`index.toml` 目录包标注**（`src/repo.cpp`）：`[[packages]]` 增可选 `type` 字段——`"dir"` = 目录包（sha256 省略且跳过校验）；省略 = 归档包（向后兼容）；`type` 省略但 `file` 指向目录时 `is_directory` 自动兜底
- **`validate_local_repo` / `repo info` / 版本约束解析**：天然兼容 dir 包（sha256 非空才校验；`file_exists` 兼容目录）

### 测试

- 新增集成测试：local 仓库 dir 包 → `pkg install <name>` 端到端（目录分支触发 + 源码编译归档 + 无 sha256 不报错）；`file` 指向缺失目录 → `repo add` 友好报错
- 全量回归：**793 用例 / 3755 断言零失败**（基线 791 / 3746，+2 用例；1 跳过为既有环境限制）

### 已知限制 / 跟进项

- **目录包内容哈希 / 增量同步语义**（非归档 sha256）：归 2.0.0 或后续评估；本版以 `is_directory` + 可选 `type` 标注的最小实现为准
- **官方仓库是否切换 header-only 包为目录形式**：由 ezmk-repo 维护决定，本版只提供能力
- **macOS Intel（x64）**：仍无预编译产物（`macos-13` runner 在 free tier 不分配，job 持续排队）——与 1.2.0/1.2.1 相同
- **winget**：1.2.4 PR（`microsoft/winget-pkgs#420487`）已提交，待 CI + 版主人工审批（1.2.1 PR `#419171` 仍在队列）

---

## 1.2.3 (2026-08-18) — `ezmk example` 命令组 + 内置示例

1.2.x 稳定线补丁：新增顶层命令组 `ezmk example`（`list` / `<name>` / `-o`），内置 6 个示例（hello / greeter / with-packages / with-tests / with-hooks / cmake-interop），与教程章节一一对应。示例内容以**构建期嵌入资源**存储（`examples/` 源目录为单一事实源，`scripts/embed-examples.py` 生成 `src/example_data.cpp` 嵌入二进制）——装好即用、离线可用、与版本同源。**纯新增命令组，公共 API 无破坏性变更**。

### 新增 / 行为变更

- **`ezmk example` 顶层命令组**：`ezmk example` / `example list` 列出全部内置示例（名称 + 一句话说明）；`ezmk example <name> [-o <dir>]` 生成到 `./<name>/`（或 `<dir>/<name>/`）；目标目录已存在 / 示例名未知 → fatal 并列出可用项；无别名
- **6 个内置示例**（中文注释，对应教程）：`hello` 最简可执行 · `greeter` 静态库骨架（对齐 1.2.1 库模板）· `with-packages` 依赖 + 版本约束（`fmt^10.0`）+ lockfile · `with-tests` Catch2 测试（`[test] framework="catch2"`）· `with-hooks` pre/post Lua 钩子 · `cmake-interop` export/import 互操作
- **构建期嵌入管线**：`examples/` 源目录 = 单一事实源 → `scripts/embed-examples.py` → `src/example_data.cpp`（对齐 embed_locale/embed_logo 机制；python 缺失时空表 stub；加入 `.gitignore`）
- **示例索引**：`examples/README.md`（每项一句话 + 对应教程 + 运行方式）；教程对应章节尾部加「运行 `ezmk example <name>`」指引

### 测试

- 新增单测：嵌入表非空 + 与 `examples/` 源目录文件集合与内容逐一一致（防漂移）
- 新增集成测试：list 6 项 / 生成内容与源文件一致 / `--output` / 已存在 fatal / 未知名 fatal / 生成后逐个 build+test（with-tests 装 catch2 后 `ezmk test`；with-packages 联网安装 fmt，安装不可用时 SKIP）
- CI：ubuntu job 追加「自举验证 6 示例」步骤（`ezmk example` → build/test，with-packages 联网装 fmt）
- 全量回归：**791 用例 / 3745 断言零失败**（基线 785 / 3629，+6 用例；2 跳过为既有环境限制）

### 已知限制 / 跟进项

- **with-packages / with-tests 依赖安装需网络**：生成后首次构建/测试前需 `ezmk pkg install fmt -y` / `ezmk pkg install catch2 -y`（CI 有完整出站网络可自举验证）
- **官方仓库基准为 GitHub**（`install.sh` 的 `OFFICIAL_REPO_URL`）：gitee 镜像若未同步会拿到旧包（如 catch2 缺实现源文件、fmt 索引哈希失配）——遇到包问题先 `repo update` 或切换到 GitHub 源

---

## 1.2.2 (2026-08-18) — 教程分类重组（子目录迁移）

1.2.x 稳定线的**文档补丁**：教程 14 章按主题移入分类子目录（`basic/` 入门 · `packages/` 包管理 · `dev/` 开发体验 · `interop/` 工具链互操作），**组内重新编号（每组从 01 起）**，README 索引改为分组展示；全仓既有链接（README 高级特性表 / docs / 教程内部交叉引用）按新旧映射全部同步更新。**纯文档变更，零代码/API 影响**。

### 文档

- **教程目录重组**（zh/en 同步）：14 章平铺 → 四分类子目录——`basic/`（01~05 名称不变）、`packages/`（原 06/12/13 → 01/02/03）、`dev/`（原 07~10 → 01~04）、`interop/`（原 11/14 → 01/02）；`git mv` 保历史
- **索引分组展示**：`tutorial/zh|en/README.md` 按「入门 / 包管理 / 开发体验 / 工具链互操作」四组小标题 + 组内编号列表，基础组按序阅读、进阶组按需阅读
- **链接全量同步**：README/README_ZH 高级特性表（教程链接新路径 + 显示编号如「包 02」「开发 02」「互操作 01」）、`docs/migrate-from-cmake`（钩子教程引用）、教程内部交叉引用（跨组 `../` 相对路径 + 文字编号按映射更新）；子目录化后的 docs 相对链接深度修正
- **验收**：全仓 grep 零死链 + 旧编号文件名（`06-`~`14-`）零残留；历史文档（CHANGES.md / plans）保留当时路径与编号

### 测试

- 纯文档变更，无代码/API 影响；全量回归：785 用例 / 3629 断言零失败（基线不变）

---

## 1.2.1 (2026-08-17) — 按项目类型差异化模板生成（.cpp / .h）与默认配置补全

1.2.0 正式发布后的补丁版本：`ezmk project new` 按项目类型差异化生成源码模板——`static` / `shared` 库项目生成 `include/<name>.hpp` + `src/<name>.cpp` 库骨架（不再生成无意义的 `main.cpp`），`executable` / `utils` 保持现状；默认配置模板追加注释掉的 `[test]` 示例节，降低测试配置发现成本。公共 API 无破坏性变更（`create_project()` 签名与 `project new` CLI 不变）。

### 新增 / 行为变更

- **按类型生成源码模板**：`project new` 的 `static` / `shared` 类型改为生成库骨架 `include/<name>.hpp`（`#pragma once` + `namespace <ns>` + `greeting()` 示例公共 API）+ `src/<name>.cpp`（实现），**不再生成 `main.cpp`**；`executable` 保持 Hello world 入口不变；`utils` 仍无 C++ 代码（`utils/` 目录放 Lua 脚本）
- **项目名净化**：库模板文件名保留原始项目名（`my-lib` → `include/my-lib.hpp`），C++ namespace 将 `-` / `.` / 空格替换为 `_`（`my-lib` → `namespace my_lib`），头文件用 `#pragma once` 保护
- **默认配置模板追加注释 `[test]` 示例节**：`project new` 生成的 `ezmk.toml` 末尾附带注释掉的 `[test]`（`framework` / `dirs` / `default_profile` / `include_dirs` / `link_targets`）——取消注释即可启用 `ezmk test`；纯注释对解析零影响，字段与 `[test]` 配置一致（含 1.2.0-dev.12 新字段，刻意不展示已弃用的 `flags`）

### 测试

- 新增单测：`sanitize_namespace()` 净化、static/shared 库骨架文件集合与内容、executable 无头文件、utils 无 C++ 代码、默认模板注释 `[test]` 节存在性（含零解析影响）
- 新增集成测试：四类型生成物集合 + 连字符项目名净化 + 新库项目（static/shared）`build` 通过
- 全量回归：**785 用例 / 3629 断言零失败**（1.2.0 基线 775 / 3554，+10 用例；1 跳过为既有 symlink 环境限制）

### 已知限制 / 跟进项

- **macOS Intel（x64）**：仍无预编译产物（`macos-13` runner 在 free tier 不分配，job 持续排队）——与 1.2.0 相同
- **winget**：1.2.1 PR（`microsoft/winget-pkgs#419171`）已提交，待 CI + 版主人工审批；1.2.0 PR（`#418815`）仍在待审批队列
- **Homebrew / pacman**：1.2.1 已同步（tap 公式真实 digest + PKGBUILD `pkgver=1.2.1` 源码 digest）；真机 `brew install` 需真 Mac 环境验证

---

## 1.2.0 (2026-08-17) — 工具链互操作与开箱工程化

正式发布版，聚合 dev.1 ~ dev.12 与 pre.1 / pre.2。主题：**工具链互操作 + 开箱工程化**。公共 API 保持 1.1.0 起的永久稳定（破坏性变更仅 2.0.0 引入）；`ezmk utils cc` 自本版起**弃用**（保留可用并提示转用 `ezmk project cc`，2.0.0 移除）。

### 新增 / 行为变更

- **`ezmk project cc`**（dev.1）：内置 compile_commands.json 生成命令（`-o/--output`、`--profile`），零外部包依赖；`ezmk utils cc` 弃用提示
- **`ezmk project export cmake`**（dev.2）：从 `ezmk.toml` 生成 CMakeLists.txt（project/compile/link/deps 全映射），默认拒绝覆盖手写文件，`--overwrite`/`--profile`/`--resolve`/`--glob`
- **默认模板内建 Debug/Release Profile**（dev.3）：`ezmk project new` 模板内置 `[compile.profile.debug/release]`；基准去 `-O2`、优化归 profile（新建项目需显式 `--profile release` 才优化）
- **`ezmk project import --from cmake`**（dev.4，实验性）：标准 CMake 命令映射 + `find_package` best-effort + 非标准写法事务性拒绝
- **catch2 v3 测试主程序兼容**（dev.5）：`ezmk test` test_main 生成改 v3 显式 `main` + `Catch::Session().run()`；v2 vendor 路径不回归
- **各源文件构建耗时统计**（dev.6）：`-v` 全量明细 / 总耗时 >5s 自动 top-N；零配置、不新增 flag
- **本地包源 + 项目向上查找**（dev.7）：`ezmk pkg install <dir>` 从文件夹安装；`ezmk.toml` 向上查找最多 5 层父目录
- **CMake 导出钩子运行时 `ezmk-lua`**（dev.8）：独立无黑白名单运行时；`export cmake` 对 `[hooks]` 生成 `add_custom_command`
- **包构建配置收敛**（dev.9）：包 `[compile].src_dirs`/`include_dirs` 生效（`collect_sources` 复用 + include 去重 + utils 门控对齐 + `pkg info` 增显）
- **平台标识符扩展**（dev.10）：`lib<name>.<os>-<arch>[-<compiler>][-<abi>]` 命名 + 4 级 ABI 安全匹配 + 降级警告 + 可选 `precompiled_strict`
- **代码质量审查与改进**（dev.11）：全库审查 68 条问题，P0 全部 + P1 大部（run_tests 命令构造收口 / 钩子沙箱安全 / 编码修复 / 配置 CLI 校验 / 死代码清理）
- **测试配置收口**（dev.12）：`[test].default_profile` / `include_dirs` / `link_targets` + `ezmk test --profile`；`[test].flags` 弃用（2.0.0 移除）
- **README 整理与高级特性触达**（pre.2）：README 重组（目录 / 安装独立章节 / 高级特性索引）+ 教程 12/13/14 + 预编译包 ABI 四层警告
- **pacman 分发**（pre.1）：`publish/arch/PKGBUILD`（Arch Linux / MSYS2 自取 + `makepkg -si`；AUR 延后）
- **可移植性修复**：`src/toolchain.cpp` 补 `#include <climits>`（pre.1 远程 Arch 验证发现，Arch gcc 下 `ULONG_MAX` 未声明）

### 测试

- 全量回归：775 用例 / 3554 断言零失败（dev.11 基线 775 / 3552，零回归）
- 分发验证：本机 MSYS2 + 远程 Arch Linux `makepkg` 双环境产物验证；Release 产物（win/linux/macOS）构建核对

### 已知限制 / 跟进项

- **macOS Intel（x64）**：无预编译产物（`macos-13` runner 在 free tier 不分配，job 持续排队）
- **AUR**：账户注册未开放，pacman 以自取 PKGBUILD + `makepkg -si` 为主，AUR 延后
- **winget**：v1.1.3 PR（`microsoft/winget-pkgs#416835`）待版主审批；1.2.0 新 PR 提交后同样待审批
- **P2 收口项**：`export cmake` 的 profiles/test/install/deterministic 进阶映射（dev.2 §4.10）未实现，2.0.0 窗口评估

---

## 1.2.0-pre.2 (2026-08-17) — README 整理与高级特性触达

发布前文档检查点：README 重组 + 高级特性教程 + 预编译 ABI 警告加强，让「能力可见、上手有路、坑位说透」。**纯文档交付**——无代码变更、无新增 i18n key；**中文为基准**（README_ZH / tutorial/zh / docs/zh 先行），英文同步翻译。

### 文档

- **README 重组**（中英）：新增目录；快速开始去掉安装流程（保留第一个项目 + 安装包）；安装提升为独立章节（Homebrew / pacman / install 脚本 + 安装选项表）；**新增「高级特性」章节**——6 项特性一行索引（semver 约束 / `ezmk.lock` / 预编译共包 / 第三方仓库 / CMake 互操作 / compile_commands）+ 文档与教程链接
- **新增高级特性教程**（中英，编号接续 11）：
  - `12-version-lockfile.md`：`@`/`^`/`~`/`>=` 版本约束（`[depends]` 配置）+ `ezmk.lock` 生成/校验/`--locked`/`--no-lock` + `[compile].deterministic = true` 复现构建
  - `13-third-party-repos.md`：`repo add`（git/本地目录、`-p/-u/-g`、`--name/--branch`）+ `repo update` + index.toml `[platform]` 平台映射
  - `14-precompiled-packages.md`：dev.10 命名 `lib<name>.<os>-<arch>[-<compiler>][-<abi>].<ext>` + 4 级匹配 + **ABI 兼容性警告**（libstdc++ CXX11 / MSVC 工具集）+ 失败案例 + 源码分发优先立场
- **教程索引**（中英）：追加 11/12/13/14（顺带修复既有缺漏——`11-import-cmake` 存在但未入索引）
- **`package-authoring.md` §3.3 警告加强**（中英）：兼容性**四层维度**（OS+架构 / 编译器族 / 工具链版本+标准库 ABI / MSVC 运行时）+ 失败案例（`std::__cxx11` 叙事）+ 最佳实践声明（同一包内 `os-arch[-compiler][-abi]` 并排多产物，源码分发仍远优于预编译）
- **文档缺陷修复**：README 高级特性表版本约束示例改为 `[depends]` 配置语法（设计文档示例 `ezmk pkg install fmt@1.2.3` 与实现不符——CLI `pkg install` 单位置参数不接受 `name@` 约束，约束在配置层解析）

### 测试

- 全量回归：775 用例 / 3554 断言零失败（dev.11 基线 775 / 3552，零回归；纯文档变更）

---

## 1.2.0-pre.1 (2026-08-17) — pacman 分发（Arch Linux / MSYS2）

发布流水线补充：新增 pacman 分发渠道，与 winget（Windows）、Homebrew（macOS/Linux）并列。形态为「仓库内 `publish/arch/PKGBUILD` 自取 + `makepkg -si`」（源码构建，Linux 静态链接）；**AUR 新账户注册未开放，不提交 AUR**（延后，账户开通后补）。公共 API 无任何变更。

### 新增 / 行为变更

- **`publish/` 目录重组**：`manifests/` → `publish/winget/`、`homebrew-eazymake/` → `publish/homebrew/`（`git mv` 保历史；`ezmk-publish` skill 路径引用同步）——纯本地路径搬迁，不影响线上 winget-pkgs / Homebrew tap 提交流程
- **`publish/arch/PKGBUILD`**（新）：`pkgname=eazymake`、`pkgver=1.2.0`（指向 `v1.2.0` 正式 tag）、`makedepends=('gcc' 'python')`（无 depends——Linux 静态链接）；`build()` 以 `EZMK_VERSION="$pkgver" bash build.sh` 源码构建；`package()` 安装 `ezmk` + `ezmk-lua`（dev.8 CMake 导出钩子运行时）+ `_ezmk`（`zsh/site-functions`），Linux / MSYS2 双变体（`build/ezmk` vs `build/ezmk.exe`）；`sha256sums=('SKIP')` 起步，稳定后填真实 digest
- **可移植性修复**：`src/toolchain.cpp` 补 `#include <climits>`（`ULONG_MAX` 在 Arch Linux gcc 下未声明，pre.1 远程验证发现；MSYS2 g++16 被传递包含故本机未暴露）
- **文档**：README 中英安装章节补「Arch Linux / MSYS2 自取 PKGBUILD + `makepkg -si`」路线（AUR 标注延后）；`ezmk-publish` skill 扩为三渠道总览 + pacman 章节（PKGBUILD 结构 / 验证流程 / 用户安装 / 坑位）+ 坑位清单补 3 行

### 测试

- 本机 MSYS2（MINGW64 环境）：`makepkg -fd` 生成 `eazymake-1.2.0-1-x86_64.pkg.tar.zst`；解包验证 `usr/bin/ezmk.exe` / `usr/bin/ezmk-lua.exe` / `usr/share/zsh/site-functions/_ezmk` 落位；`ezmk version` 输出 1.2.0
- 远程 Arch Linux（`ezmk_project@192.168.136.131`）：`makepkg -f` 生成 Linux 产物并验证（`<climits>` 可移植性 bug 在此发现并修复）
- 全量回归：775 用例 / 3554 断言零失败（dev.11 基线 775 / 3552，零回归）

---

## 1.2.0-dev.11 (2026-08-15) — 代码质量审查与改进（全库审查 + P0/P1 收口）

1.2.0 系列第十一个开发子版本，**系统性质量收口**：6 个并行审查代理按模块精读全库（配置/CLI、构建/缓存、包/仓库、Lua/异步、工具、测试），共发现 68 条问题（high 13 / medium ~40 / low ~15）+ 30 条值得保留的设计。本版落地 **P0 全部 + P1 大部**，分 9 个阶段逐项修复并带验收测试；P2（大规模拆分、`compare_version` 预发布语义、测试卫生、macOS FSEvents 逐文件重写）明确收口到后续子版本。公共 API 无破坏性变更（`load_msvc_env` 等公共声明保留；全部为内部重构 + 新增 i18n key；见文首 API 稳定性）。

### 新增 / 行为变更

- **`run_tests` 命令构造收口**（`src/build.cpp`，P0）：测试编译/链接复用 `build_compile_args`/`join_shell_args`/`translate_compile_flags`——S4 转义 + MSVC 翻译 + 依赖包 include + 缓存一次解决，test 路径命令注入面关闭；`project_objs` 由项目源收集推导（修复嵌套 `src/` 子目录对象缺失）；`test_filter` 经 `escape_shell_arg`
- **`package_include_dirs` 共享 helper**：`prepare_build_state` 与 `run_tests` 共用包 include 收集（单一维护点）
- **钩子/沙箱安全不对称修复**（`src/lua_api.cpp`，P0）：安装钩子（`preinstall`/`postinstall`）进入脚本上下文时加载包的 `[utils.permissions]`（`enforce_utils_permissions`）——与 utils 脚本同级门控，恶意包钩子不再无提示读任意路径；构建钩子保持 legacy 模型（项目自身代码，用户权限）；`norm_path` 改 `weakly_canonical` 堵 symlink/junction 逃逸（Windows junction 亦生效）；沙箱黑名单补 `io`/`os`（纵深防御）
- **编码事故全局修复**（P0）：build.cpp/util.cpp 用户可见乱码（`鈥?`→`—` 等 8 处）与 test_integration.cpp 24+ 处（含运行时字符串 `鏈煡`→`未知`）+ 测试 `EZMK_LANG` 护栏
- **配置/CLI 校验收口**（`src/config.cpp`/`cli.cpp`/`build.cpp`）：`extract_string_array` 非字符串元素报错（含字段名）；版本约束格式校验 + 空名报错；`default_profile` 交叉校验；`source_date_epoch` 负值报错；约束操作符按**最早出现**匹配（`pkg@^1.0` 修复）；`project clean` 参数解析；`project test -v` 别名（与 `-V` 同义）；`--locked`+`--no-lock` 互斥；`--sha256` 格式校验；profile 错误 i18n 化（7 新 key）
- **包/导入/导出正确性**（`src/import.cpp`/`export.cpp`/`pkg.cpp`）：import `target_*` 关键字感知（PRIVATE/PUBLIC 分组）；export `VERSION` 数字校验 + precompiled 复用 `select_precompiled_variant`；互依赖自动安装护栏（`g_auto_installing`）；自动安装约束回读校验；事务安装 `.new` 换位（拷贝窗口内旧版保留）+ 回滚 ec 检查 + backup 隐藏唯一名；选择器 `lib/` 缺失友好错误 + MSVC 平局偏好 `.lib`
- **pack 阻断修复**（`src/util.cpp`/`build.cpp`）：`create_targz` 数值字段改 '0' 左填充（修复提取 size=0 致包损坏）；pack 产物 ezmk.toml 注入 `precompiled = true`（预编译校验通过）
- **缓存/工具健壮性**（`src/cache.cpp`/`toolchain.cpp`/`util.cpp`/`lockfile.cpp`/`pkg.cpp`）：depfile 转义空格路径解析；SDE 入编译签名；`compiler_tag`/`parse_digits` stoul 溢出保护；macOS 家族 `--version` 双信号判定；targz 长路径 prefix 读出 + size 越界报错；`escape_cmd_arg`（`cmd /c` 转义）；下载 1GiB 上限 + curl `--max-filesize`；`find_package_archive` 确定性选择（lockfile/pkg）
- **死代码/一致性清理**：watch 内联 profile 死代码、`parse_catch2_xml`/`Catch2TestResult`（~130 行）、`load_msvc_env` 死调用（vcvars 探测/版本合并为单次运行）、`auto_update_repos` 死调用删除；**MSVC 产物路径共享 helper**（install/pack 修复 `.lib`/`_implib.lib`/MinGW `.dll` 查找，与 link_phase 对齐）；CliArgs optional 收敛；i18n `fmt` 单遍扫描（值含 `{...}` 不再嵌套替换）；`ThreadPool(0)` 拒绝；file_watcher Windows IOCP 错误恢复 + macOS kqueue 语义文档化
- **空断言测试修复**：pkg install e2e 去空转（本地打包归档安装，断言退出码 0 + 产物 + `pkg list`）；dev.10 预编译测试 oracle 去耦（独立构造期望标签，不再自指 `compiler_tag`）；钩子越界 e2e 真断言

### 文档

- `docs/en|zh/safety.md`：Lua 安装钩子权限门控（1.2.0-dev.11+）、构建钩子 legacy 模型说明、安全汇总表更新
- `docs/en|zh/pkg.md`：Lua 钩子安全性补 `[utils.permissions]` 门控说明
- `docs/en|zh/utils.md`：权限管理适用面扩展（安装钩子与 utils 同级）

### 测试

- `test_build.cpp`/`test_compile_db.cpp`：run_tests 注入回归、MSVC 翻译、project_objs 嵌套对象
- `test_integration.cpp`：项目对象链接、注入安全、钩子越界 e2e 真断言、symlink/junction 逃逸、含 tagged 归档 precompiled 导出、互依赖、约束不满足自动安装、pkg 本地归档安装、precompiled oracle 去耦
- `test_config.cpp`/`test_cli.cpp`：校验前移各字段 + clean 解析/别名/互斥/sha256 格式
- `test_cache.cpp`：depfile 转义空格、缓存签名差分 + SDE
- `test_toolchain.cpp`：stoul 溢出、macOS 家族双信号、vcvars 单次运行
- `test_util.cpp`：targz 长路径/越界往返、`escape_cmd_arg`
- `test_pkg.cpp`：互依赖护栏、约束回读、事务 `.new` 换位、选择器 `lib/` 缺失 + MSVC 平局
- `test_i18n.cpp`：fmt 单遍（嵌套替换回归 2 用例）
- `test_thread_pool.cpp`：`ThreadPool(0)` 拒绝
- 全量回归：775 用例 / 3552 断言零失败（基线 747 / 3442，+28 用例 +110 断言）

---

## 1.2.0-dev.9 (2026-08-15) — 包构建配置收敛（`src_dirs` / `include_dirs` 对包生效）

1.2.0 系列第九个开发子版本，**dev.7 的延伸**：让包的 `[compile]` 配置与项目语义对齐——`src_dirs` 从「被静默忽略」变为「真正生效」（复用 `build::collect_sources` 多目录收集 + 文件名去重 + 缺失目录 warn），`include_dirs` 自编译与消费者两侧行为固化（相对包根解析、与默认 `include/` 保序去重），包不再受 `[project].type` 的 `main.cpp` 校验影响。公共 API 无破坏性变更（`collect_sources` 新增默认参数 `require_main = true`，项目路径零变化；见文首 API 稳定性）。

### 新增 / 行为变更

- **包源收集改用 `[compile].src_dirs`**（`src/pkg.cpp` `compile_package()`）：默认 `["src"]` 与现状一致，绝大多数包零影响；多目录 / 自定义目录为纯新增能力；`header_only` 短路前移到收集前（无 src 的 header-only 包不触发 fatal）；`precompiled` 短路不变
- **空源收紧为 fatal**：非 header_only / precompiled / utils 却无任何源文件的退化包，安装报错（复用 `no_source_files` / `src_dir_missing`），不再静默生成空库
- **`collect_sources` 新增 `require_main`**（`include/ezmk/build.hpp`，默认 `true`）：项目调用点零改动；包路径显式传 `false`——包文档默认 `type = "executable"` 但包永远编译成静态库，不再误触发 `main_missing`
- **自编译 `-I` 保序去重**（`src/cache.cpp`，MSVC `/I` 与 GCC `-I` 两分支）：`def_inc`（`proj_root/include`）与 `include_dirs` 解析结果去重（首次出现顺序保留），compile_commands.json 输出更干净，编译器语义不变
- **`validate_pkg` src_dirs 感知**（设计补充）：自定义 `src_dirs` 的包不再被安装校验误拒；错误消息保留 `src/` 字样
- **utils 门控 src_dirs 感知**：utils 包「任一 src_dir 存在且有源文件才编译」，否则跳过
- **`pkg info` 增显 `src_dirs`**（i18n `pkg_info_src_dirs`）

### 文档

- `docs/en|zh/pkg.md`：`[compile]` 对包生效（`src_dirs` / `include_dirs` 语义、空源 fatal）、utils 门控 src_dirs 感知、目录安装校验按 `src_dirs`
- `docs/en|zh/package-authoring.md`：§2.3 `[compile]` 补充包语义说明；§3.1 静态库编译来源改为 `src_dirs`
- `docs/en|zh/config_file.md`：`include_dirs` / `src_dirs` 字段补充对包生效说明
- 新增 i18n key `pkg_info_src_dirs`（en/zh），`check-i18n.py` 三向一致（302 keys）

### 测试

- `test_build.cpp`：`collect_sources` `require_main=false` 2 个用例（`"executable"` 类型无 main 不抛、多目录收集）
- `test_pkg.cpp`：`compile_package` 5 个用例（多 `src_dirs` 编译 / 自定义 `include_dirs` 自编译 / header_only·precompiled 短路 / 空源 fatal）
- `test_cache.cpp`：自编译 `-I` 保序去重 2 个用例（GCC / MSVC 分支）
- 集成测试：自定义 `src_dirs`+`include_dirs` 包端到端（目录安装 → 编译 → 链接 → 运行输出 → `pkg info` 增显 → compile_commands 含包 `-I`）
- 全量回归：719 用例 / 3328 断言零失败（基线 709 / 3296，+10 用例 +32 断言）

---

## 1.2.0-dev.10 (2026-08-15) — 平台标识符扩展（工具链/ABI）

1.2.0 系列第十个开发子版本，**承接 package_authoring §3.3 多平台共包**：现有命名 `lib<name>.<os>-<arch>.<ext>` 刻意省略工具链，这对 C ABI 成立、对 **C++ ABI 不成立**（GCC/Clang/MSVC 互不兼容，同平台同架构也可能链接失败）。本版把平台标识符扩展为 `os-arch[-compiler][-abi]`，`select_precompiled_archive()` 按 **ABI 安全的 4 级匹配优先级**选择，降级匹配（可能跨工具链）显式警告，可选 `[project].precompiled_strict = true` fail-fast。公共 API 无破坏性变更（`select_precompiled_archive` 签名不变、两处调用点零改动；新增纯函数与可选字段；见文首 API 稳定性）。

### 新增 / 行为变更

- **`toolchain::compiler_tag()`**：从已缓存的 `tc.version` 生成编译器标签——GCC/Clang 按 `major.minor` 模式提取 major（`gcc13` / `clang18` / Apple `clang15`）；MSVC 解析 cl 版本 `19.<minor>` → `_MSC_VER` 等价数 → **查表**（1900→msvc140 / 1910-1919→msvc141 / 1920-1929→msvc142 / ≥1930→msvc143，不用算术避免 1943→144 错算）；无法解析返回空
- **平台标识符扩展** `os-arch[-compiler][-abi]`：ABI 标签按工具链默认值生成（GCC/Clang+libstdc++ → `abi11`，libc++/MSVC → 无），零配置
- **4 级匹配**（`src/pkg.cpp` `select_precompiled_archive` 重写）：L4 完整标签 > L3 同编译器（产物无 abi 段）> L2 os-arch > L1 裸名；同编译器但 abi 段显式不同 → **ABI 不兼容跳过**；同分文件名字典序（确定性）；未知段不识别
- **ABI 降级警告**（i18n `precompiled_toolchain_fallback_warn`）：消费端带工具链标签却落 L2/L1 → 显式警告（指明工具链标签 + 可用产物），不再静默拿到错误 ABI 的库到链接期才炸；无匹配报错补当前完整标签
- **`[project].precompiled_strict`**（默认 `false`，P1）：L2/L1 降级改 fail-fast（`precompiled_strict_mismatch`）；消费端 build.cpp 调用点对 fatal 传播（不降级为 skip 警告）
- **`pkg info` 增显**：precompiled 包列出 `lib/` 可用产物标签（含裸名，i18n `pkg_info_precompiled_variants`）

### 文档

- `docs/en|zh/package-authoring.md` §3.3：命名约定 `os-arch[-compiler][-abi]`、编译器/ABI 标签表、4 级优先级、ABI 降级警告、严格模式、已知局限（Apple Clang / clang-cl / 旧 ABI 覆盖）
- `docs/en|zh/pkg.md`、`config_file.md`：`precompiled_strict` 字段
- 新增 i18n key 3 个（en/zh），`check-i18n.py` 三向一致（306 keys）

### 测试

- `test_toolchain.cpp`：`compiler_tag` 5 个用例（GCC/Clang/Apple Clang/MSVC 工具集/查表边界 1900/1910/1930/1943/不可解析）
- `test_pkg.cpp`：匹配矩阵 11 个用例（L4/L3/L2/L1、ABI 不匹配跳过、未知段忽略、不同编译器不匹配、字典序 tie-break、降级仍选中、strict fatal、无编译器标签不警告/不 strict、报错含工具链+available）
- 集成测试 3 个：工具链标签产物选中并链接（裸名诱饵含不同符号，选错即链接失败）+ `pkg info` variants；os-arch 降级警告；`precompiled_strict` 安装 fail-fast
- 全量回归：747 用例 / 3442 断言零失败（基线 727 / 3361，+20 用例 +81 断言）

---

## 1.2.0-dev.12 (2026-08-15) — 测试配置收口（`[test].default_profile` / `include_dirs` / `link_targets`）

1.2.0 系列第十二个开发子版本，**dev.3 的延伸**：`ezmk test` 引入 profile 支持——`[test].default_profile` + `ezmk test --profile`（复用 `[compile.profile.*]` / `[link.profile.*]`，与 `ezmk build` 完全对称），并补齐测试专属 include / 链接目标（`[test].include_dirs` / `[test].link_targets`），弃用与 `[compile].flags` 重叠的 `[test].flags`（使用点 warn，2.0.0 移除）。公共 API 无破坏性变更（纯新增可选字段 + CLI 选项；见文首 API 稳定性）。

### 新增 / 行为变更

- **`[test].default_profile`**：`ezmk test` 未传 `--profile` 时回退应用 `[compile.profile.<name>]`（flags/macros/msvc_flags）+ `[link.profile.<name>]`（link flags）——测试编译/链接与 build 的 profile 语义逐字节一致
- **`ezmk test --profile <name>`**：CLI 覆盖 `default_profile`（CLI > default_profile > 无），与 `ezmk build --profile` 对称
- **`[test].include_dirs`**：测试编译追加的 `-I` 目录（相对项目根解析、缺失跳过），测试专属，不污染主构建
- **`[test].link_targets`**：测试 runner 链接追加的 `-l` 系统库目标（catch2 与 ezmk 双框架一致），测试专属，不污染主构建
- **`apply_profile` 共享 helper**（`src/build.cpp`）：build 路径（`prepare_build_state`）内联的 profile 合并抽取为共享 helper，`run_tests` 复用——profile 解析/合并/未知 profile fatal（含 closest-match 建议）单一事实源，build 路径行为逐字节不变
- **`[test].flags` 弃用**：非空时在 `ezmk test` 使用点输出弃用警告（i18n `test_flags_deprecated`），行为不变；2.0.0 移除；替代写法 `[compile.profile.<name>]` + `default_profile`，include/链接用新字段

### 文档

- `docs/en|zh/config_file.md`：`[test]` 节新增 `default_profile` / `include_dirs` / `link_targets` 字段，`flags` 标弃用
- `docs/en|zh/cli.md`：`ezmk test` 新增 `--profile <name>` 标志
- 新增 i18n key `test_flags_deprecated`（en/zh），`check-i18n.py` 三向一致（303 keys）

### 测试

- `test_config.cpp`：`[test]` 新字段解析 3 个用例（default_profile / include_dirs / link_targets；默认空；flags 仍解析）
- `test_cli.cpp`：`ezmk test --profile` 解析 4 个用例（分离值 / `=` 形式 / 缺省为空 / 缺值抛错）
- 集成测试：`[test]` 新字段端到端（ezmk 内建框架，无 catch2 依赖）——default_profile 宏生效（`PROFILE=1`）、`--profile debug` 覆盖（`PROFILE=2`）、include_dirs 头文件解析（`HELP=7`）、link_targets `-lm` 出现在编译命令（MSVC 跳过）、flags 弃用 warn
- 全量回归：727 用例 / 3361 断言零失败（基线 719 / 3328，+8 用例 +33 断言）

---

## 1.2.0-dev.8 (2026-08-15) — CMake 导出钩子运行时（`ezmk-lua`）

1.2.0 系列第八个开发子版本，**dev.2 的范围收口**：为 `export cmake` 补上 `[hooks]` 钩子映射——新增**独立、无黑白名单的 Lua 运行时二进制 `ezmk-lua`**，由导出的 CMake 在构建节点调用它复现 `ezmk build` 的钩子后处理，消除导出产物与本体构建的行为漂移。**`ezmk` 本体沙箱/黑白名单零改动**（纯新增产物 + 导出文本变化，见文首 API 稳定性）。

### 新增

- **`ezmk-lua` 独立运行时**（`src/ezmk_lua_main.cpp` + `src/lua_api.cpp` `run_script_unrestricted()`）：复用 Lua VM 与 `register_api` bindings（共享编译单元，`ezmk.*` 不双维护），入口**无沙箱**——不建 restricted globals、不加载 `[utils.permissions]`、补开 `os`/`io` 库（沙箱编译期移除的），是构建沙箱的**严格超集**；CLI 契约 `ezmk-lua <hook.lua> [--project-root <dir>] [--profile <name>] [--output <path>]`，`ctx`（output/project_root/profile）由 CLI 注入，`run(ctx)` 返回值透传为退出码
- **`export cmake` 钩子映射**（`src/export.cpp`）：hooks 段从「注释 + WARNING」改为 `find_program(EZMK_LUA ezmk-lua)` + `add_custom_command`（`pre_build` → `PRE_BUILD`、`post_build` → `POST_BUILD`，脚本路径相对 `${CMAKE_CURRENT_SOURCE_DIR}`、`--output $<TARGET_FILE:<name>>`、`--profile` 内联）；找不到 `ezmk-lua` 回退 `message(WARNING)`（best-effort，非硬依赖）；**`on_failure` 保持不导出**（CMake 无原生失败钩子，范围边界同 dev.2）；导出时打印 hooks 提示（i18n `export_hook_note`）
- **能力面超集约定**：`ezmk-lua` 下钩子可用 `os.execute`/`io` 等沙箱外能力；文档约定导出钩子只用 `ezmk.*` 子集，保证「`ezmk build` 沙箱」与「导出 CMake 无沙箱」行为一致

### 文档

- `docs/en|zh/cli.md` 新增 `ezmk-lua` 伴侣运行时用法；`docs/en|zh/config_file.md` hooks 节补充 CMake 导出映射说明
- 新增 i18n key `export_hook_note` + `ezmk_lua_usage`/`ezmk_lua_missing_script`/`ezmk_lua_need_value`/`ezmk_lua_unknown_option`/`ezmk_lua_extra_arg`（en/zh），`check-i18n.py` 三向一致（301 keys）

### 测试

- 新增 `run_script_unrestricted` 单测 8 个（基本执行/ctx 注入/返回码/null L/`os`·`io` 可用/配置注入/缺失 run()/Lua error）
- `test_export.cpp` hooks 用例更新为 `find_program` + `add_custom_command` + 回退 warning + `on_failure` 注释 + `--profile` 内联
- 新增集成测试 3 个：`ezmk-lua` 跑样例钩子（ctx + 返回码）、`ezmk build` 钩子沙箱路径零变化、`export cmake` 产物含钩子调用 + 导出提示
- 新增 `test_i18n.cpp` dev.8 key 非空 + fmt 断言
- 全量回归：709 用例 / 3296 断言零失败（基线 695 / 3234）

---

## 1.2.0-dev.7 (2026-08-15) — 本地包源 + 项目向上查找

1.2.0 系列第七个开发子版本：聚合两个相互独立的改进——① **`ezmk pkg install <dir>` 从文件夹安装包**（开发/调试本地包免打包归档）；② **`ezmk.toml` 向上查找**（进入项目子目录直接 `ezmk build` / `ezmk test`，如同 `git`）。**纯增量、不破坏任何公共 API**（新增目录入参形态 + 内部项目根定位，见文首 API 稳定性）。

### 新增

- **`pkg install <dir>` 目录安装**（`src/pkg.cpp`）：参数为已存在目录时直接从源目录安装——复用 `validate_pkg` 校验 + 与归档安装完全相同的后处理（钩子 → 依赖 → 编译 → 复制 → postinstall）；跳过解压与 SHA-256 校验（无归档，显式 `--sha256` 提示跳过）；作用域/钩子/依赖语义不变；本地 `ezmk-repo` checkout 解包后的 `packages/<name>/` 目录同样可安装
- **`ezmk.toml` 向上查找**（`util::locate_project_root()`，`src/util.cpp`）：从 CWD 向上最多 5 层父目录查找含 `ezmk.toml` 的目录；`main.cpp` 各项目命令统一定位根并以绝对路径 `parse_config`；`pkg`/`cache`/`build`/`repo` 的 Project 作用域路径（`.ezmk/pkg`、cache、repo、lockfile）同步改定位根；5 层内未找到时给出明确报错（i18n `config_not_found_upward`），无配置场景（`project new` / `project import` / `clean` 回退）行为不变
- **代码重构**：`install()` 解压后处理抽为 `process_installed_pkg()`（归档/目录共用），lockfile 生成抽为 `maybe_write_lockfile()`

### 文档

- `docs/en|zh/pkg.md` 新增「从文件夹安装」小节 + 查找顺序前置目录分支
- `docs/en|zh/cli.md`、README/README_ZH 说明 `ezmk.toml` 向上查找行为（5 层边界）
- 新增 i18n key `pkg_install_from_dir` / `pkg_sha256_skipped_dir` / `config_not_found_upward`（en/zh），`check-i18n.py` 三向一致

### 测试

- 新增 `locate_project_root` 单测（0/1/5/6 层、无 toml、`max_up` 覆盖）
- 新增集成测试：目录安装成功（`pkg list` 可见）/ 非法目录拒绝；子目录内 `build` 成功、6 层超出边界失败、无配置回退报错
- 新增 `test_i18n.cpp` dev.7 key 非空 + fmt 断言
- 全量回归：695 用例 / 3234 断言零失败

---

## 1.2.0-dev.6 (2026-08-14) — 各源文件构建耗时统计

1.2.0 系列第六个开发子版本：为 `ezmk build` 并行编译路径补上 **per-file 编译耗时明细**，让"慢在哪一步"一目了然——`-v` 时始终按耗时降序打印本次实际编译（非缓存命中）的源文件，默认构建总耗时超过 5 秒时自动打印最慢的 10 个 + 汇总行。**纯诊断增强、零配置、不新增 flag**（见文首 API 稳定性）。

### 新增

- **per-file 编译耗时统计**（`src/build.cpp` `compile_phase()` 并行分支）：单次 `compile_one_source()` 粒度计时，只计入缓存未命中（实际编译）的文件；串行路径（`compile_sources`）仅总耗时、不输出明细
- **明细输出**（完成汇总块扩展）：`-v/--verbose` 全量降序明细；默认总耗时 > `BUILD_TIME_SLOW_THRESHOLD`（5s）时自动 top-`BUILD_TIME_TOP_N`（10）+ 汇总行；`build_elapsed_time` 总耗时输出不变
- **零配置**：阈值/条目数为命名常量，复用 `-v`，不新增 CLI flag 与配置字段

### 文档

- `docs/en|zh/cli.md` 补充 build 耗时明细触发规则（`-v` 全量 / 慢构建自动 top-N）
- 新增 i18n key `build_time_header` / `build_time_entry` / `build_time_truncated`（en/zh），`check-i18n.py` 三向一致

### 测试

- 新增集成测试 `integration: build timing detail (dev.6)`（`-v` 明细存在 / 小项目默认不刷屏，不校验具体耗时——非确定性）
- 新增 `test_i18n.cpp` `build_time_*` key 非空 + fmt 断言
- 全量回归：685 用例 / 3194 断言零失败

---

## 1.2.0-dev.4 (2026-08-13) — CMake 项目导入（实验性）

1.2.0 系列第四个开发子版本：新增 **`ezmk project import --from cmake`**，把标准 CMake 项目的 `CMakeLists.txt` **单向转换**为 `ezmk.toml`（与 dev.2 的 `export cmake` 反向互补）。**实验性**——转换 best-effort，非标准写法明确拒绝且事务性中止。**不破坏任何公共 API**（纯新增命令 + flag，见文首 API 稳定性）。

### 新增

- **`ezmk project import` 命令**：读取当前目录 `CMakeLists.txt` → 生成 `ezmk.toml`；`--from`（默认 cmake、大小写不敏感）、`--overwrite`（已存在 `ezmk.toml` 时默认拒绝，避免覆盖手写配置）
- **轻量 CMake 解析器**：识别命令调用（双引号/括号嵌套/`#` 注释/`[[...]]` 长字符串）+ 有限 `set()` 变量表 + 单层 `${VAR}` 展开（§3.2 变量展开策略）
- **核心命令映射**：`project` / `add_executable` / `add_library` / `target_sources` / `target_include_directories` / `target_compile_definitions` / `target_compile_options` / `target_link_libraries` → `[project]` / `[compile]` / `[link]` / `[compile.macros]`
- **`find_package` best-effort**：常见包别名表（抽取至 `src/pkg_alias.hpp`，与 dev.2 导出共享单一事实源）→ 注释掉的 `[depends]` 条目 + `# TODO:` 提示
- **条件编译 best-effort**：按当前平台取 `if(WIN32)` / `if(UNIX)` 等分支；无法求值的条件跳过 + `# TODO: 未求值的条件块`
- **事务性拒绝**：`add_custom_command` / `add_custom_target` / `function()` / `macro()` / `pkg_check_modules` / `execute_process` / 生成器表达式 `$<...>` → 中止且**不产出半成品** `ezmk.toml`

### 文档

- 新增 `docs/en|zh/migrate-from-cmake.md`（支持/拒绝清单 + 手动迁移：用 Lua `[hooks]` 复刻自定义步骤）
- `docs/en|zh/cli.md`、`docs/en|zh/config_file.md`、README/README_ZH 补充 `project import`
- 新增 `tutorial/en|zh/11-import-cmake.md`（从零导入 → build → run）

### 已知限制

- 多 target 项目仅导入第一个/主 target
- `${VAR}` 仅做有限单层展开（顶层常量 `set()`），不实现作用域/`CACHE`/递归
- 非声明式写法（自定义命令/生成器表达式/函数宏/外部探测）不支持，事务性拒绝

---

## 1.2.0-dev.5 (2026-08-14) — catch2 v3 测试主程序兼容

1.2.0 系列第五个开发子版本：修复 `ezmk test` 在 catch2 v3（官方仓库当前版本 3.6.0）下无法链接的问题。catch2 v3 已移除 `CATCH_CONFIG_MAIN` 宏，`ezmk test` 原先固定生成的 `#define CATCH_CONFIG_MAIN` + `#include <catch2/catch_all.hpp>` 在 v3 下**不产生任何 `main`**，测试链接无入口点（本机表现为 mingw 报 `undefined reference to WinMain`）。**不破坏任何公共 API**（纯内部 test_main 生成逻辑，见文首 API 稳定性）。

### 修复

- **v3 多头路径生成 v3 兼容 main**：`src/build.cpp` `run_tests` 的 test_main 生成按 v2/v3 分支——v3（无 `include/vendor/catch2.hpp`）改为 `#include <catch2/catch_session.hpp>` + 显式 `int main` 调 `Catch::Session().run(argc, argv)`（v2/v3 均有的稳定 API，未来 catch2 升级无需再改）
- **v2 vendor 单头路径不回归**：`include/vendor/catch2.hpp`（v2 单头）仍走 `#define CATCH_CONFIG_MAIN` 原逻辑，行为不变

### 前置

- **catch2 3.6.0 包内容修复**（`ezmk-repo` `3b74cc1`）：107 个实现 .cpp 平铺进 `src/`，`libcatch2.a` 含 106 成员 / 24939 实现符号。本计划只修 EazyMake 侧 CLI，包修复作为前置不在本文重复

### 测试

- 新增集成测试 `integration: ezmk test works with catch2 v3`（建项目 + `[depends] catch2` + test 源 → `ezmk test` 端到端；离线/无 repo 时 SKIP）
- 全量回归：683 用例 / 3170 断言零失败

---

## 1.2.0-dev.3 (2026-08-12) — 默认模板内建 Debug/Release Profile

1.2.0 系列第三个开发子版本：把 Debug/Release profile 固化进 `ezmk project new` 的默认模板，基准 `[compile].flags` 收敛为警告-only（优化归 profile），并新增 `[compile].default_profile` 配置项（模板内建 `"debug"`）——无 `--profile` 的默认构建开箱即可调试（`-g -O0`、断言开启），需优化时显式 `--profile release`。**不破坏任何公共 API**（纯模板变更 + 可选字段，见文首 API 稳定性）。

### 新增

- **`[compile].default_profile` 配置项**：声明"未显式 `--profile` 时默认使用哪个 profile"。非空时，`ezmk build` / `ezmk project watch` / `ezmk project cc` / `ezmk project export cmake` 四处消费点在无 `--profile` 时统一回退到该 profile（复用同一 profile 合并/unknown 报错路径）——compile_commands.json 与 CMake 导出和默认构建一致，避免"构建用 debug、索引/导出用基准"的分叉
- **默认模板内建 profile**：`ezmk project new` 生成的 `ezmk.toml` 现包含 `[compile.profile.debug]`（`-g -O0` / `/Zi /Od`）与 `[compile.profile.release]`（`-O2 -DNDEBUG` / `/O2 /DNDEBUG`），跨 GCC/Clang/MSVC 一致

### 行为变更

| 变更 | 影响范围 | 说明 |
|------|----------|------|
| 基准 `-O2` 移除，改为警告-only（`-Wall -Wextra`） | **仅新建项目** | 旧项目 `ezmk.toml` 不被改写，行为不变 |
| 模板内建 `default_profile = "debug"` | 新建项目 | 无 `--profile` 的默认构建 = debug（`-g -O0`、断言开启、无优化）；需优化时显式 `--profile release`——"优化属于 profile"的明确语义 |
| 新增 debug/release profile | 新建项目 | 开箱可用 `--profile debug` / `--profile release`；默认构建即 debug |
| 旧配置无 `default_profile` | 不受影响 | 无 `--profile` 时仍基准-only，行为不变 |

---

## 1.2.0-dev.2 (2026-08-11) — CMakeLists.txt 导出

1.2.0 系列第二个开发子版本：新增 **`ezmk project export cmake`**，从 `ezmk.toml` 一键生成 `CMakeLists.txt`（单向快照——`ezmk.toml` 为事实源，重新生成勿手改），让同一项目既可用 `ezmk build` 也可被 CMake 生态构建/索引。**不破坏任何公共 API**（纯新增命令，见文首 API 稳定性）。

### 新增

- **`ezmk project export cmake`**：命令挂在 `project` 命名空间下，`<target>` 参数区分导出格式（首个 `cmake`，为未来 `make`/`meson` 预留）
  - **项目级映射**：`project()` / `add_executable` / `add_library(STATIC|SHARED)`；`utils` 类型跳过 + `message(WARNING)`；`header_only` → `INTERFACE`；`precompiled` → `IMPORTED`
  - **编译映射**：`file(GLOB_RECURSE ... CONFIGURE_DEPENDS)` 源收集（`--no-glob` 显式列表）；`include_dirs` 项目内 `${CMAKE_CURRENT_SOURCE_DIR}/` 前缀、`@link:` 外部路径绝对+注释；宏与 `ezmk build` 注入一致（复用 `generate_ezmk_macros()`）；`-std` → `CXX_STANDARD`/`CXX_EXTENSIONS`；flags 拆 `-I`/`-D`；`msvc_flags`/stdlib genex
  - **链接映射**：`link_dirs` → `target_link_directories`；`system_target` 与 `-l` → `target_link_libraries`；`link.flags` 去 `-L`/`-l` → `target_link_options`；`link.msvc_flags` genex
  - **覆盖安全**：目标已存在且无 `--overwrite` → 拒绝（exit 1）；文件头标注生成来源
  - **依赖映射（P1 best-effort）**：内置常见包别名表 + `find_package` 便携模式（`if(TARGET)` + `message(STATUS)` 提示）；`--resolve` 输出已安装依赖具体路径（不可移植）
  - **`[hooks]` 不映射**：`pre_build`/`post_build`/`on_failure` 是 EazyMake 沙箱 Lua（`ezmk.*` API），CMake 无等价运行时——生成注释块 + `message(WARNING)`，避免 CMake 构建静默丢失钩子后处理
  - flags：`-o/--output`、`--overwrite`、`--profile`、`--resolve`、`--glob`/`--no-glob`

---

## 1.2.0-dev.1 (2026-08-11) — `ezmk project cc` 命令

1.2.0 系列首个开发子版本：基于 1.1.1 的编译命令单一事实源（`build_compile_args()` + `compile_db`）新增**正式命令** `ezmk project cc`，并把 `ezmk utils cc` 从「拦截」过渡为「弃用提示」。**不破坏任何公共 API**（见文首 API 稳定性）。

### 新增

- **`ezmk project cc`**：内置 CLI 入口生成 `compile_commands.json`（`arguments` 数组，clangd 推荐格式），零外部包依赖、不再需要 `ezmk-official-utils`。支持 `-o/--output <path>`（默认 `<proj_root>/compile_commands.json`）与 `--profile <name>`；与 1.1.1 的 `utils cc` 拦截 / `[compile].compile_commands` 自动生成共用 `generate_compile_db()`，三个入口输出永远一致

### 弃用

- **`ezmk utils cc`**：自 1.2.0 起正式弃用（1.1.1 仅拦截、未声明）。运行输出 `[ezmk warn] ... use \`ezmk project cc\` instead` 提示并转调新命令，工具保留可用；`ezmk-official-utils` 包内 `cc.lua`/README 标注 `@deprecated since 1.2.0`（包版本 1.1.0 → 1.2.0）；**2.0.0 移除**

---

## 1.1.3 (2026-08-10) — 补丁发布

1.1.x 稳定线补丁。基于第二轮多模块安全与质量审计，修复 **5 处安全缺口**与 **5 处健壮性问题**，并收敛代码质量与测试质量问题。**不新增命令、不弃用任何接口**，公共 API 保持不变（见文首 API 稳定性）。

### 安全收敛（二轮）

- **钩子沙箱统一**：构建钩子/安装钩子共用的沙箱 `__index` 从裸 `_G` 改为受限全局表（`dofile`/`loadfile`/`load`/`require`/`debug`/`package`/`collectgarbage` 解析为 `nil`），与 utils 脚本一致——第三方钩子脚本无法再读盘上文件或从磁盘加载代码
- **包名校验**：新增 `util::validate_pkg_name`，安装/`pkg remove`/`search`/lockfile 恢复统一拒绝含路径分隔符、盘符、`..` 等的恶意包名——不再可能经包名路径穿越越界写盘
- **URL 安装完整性**：无 sha256 的 URL 安装下载前要求确认（`-y` 可跳过）；显式 `http://` 明文下载提示 MITM 风险并建议 `https://`——不再静默下载不可校验的包
- **flags 命令注入修复**：`join_shell_args` 引号元字符集补全为 POSIX `/bin/sh` 解析涉及的全部字符，GCC/MSVC 链接 flags 改双引号包裹——恶意 `link.flags` 不再被 `sh -c` 执行
- **编辑器命令转义**：`open_in_editor` 的 `EDITOR`/`VISUAL` 派生命令经 `escape_shell_arg` + 双引号包裹，`find_editor` 移除全库唯一 `system()`，vcvars 路径转义——`EDITOR="vim; evil"` 不再注入

### 健壮性收口

- **`SOURCE_DATE_EPOCH` 安全解析**：非数字值不再在 `-jN` worker 线程抛异常崩线程，改为警告并视为未设置（提取为可单测的 `resolve_source_date_epoch`）
- **`~` 前缀边界**：install prefix 仅 `~/`（或 `~\`）与单独 `~` 展开，`"~abc"` 不再被误截断为 `"c"`
- **watcher OVERLAPPED 池实例化**：`g_overlapped_pool` 从文件级全局改为 `FileWatcher` 实例成员——多实例时不再互相悬垂
- **`recursive_` 死代码收口**：删除从未被读取的字段，头文件注明实际递归行为（Windows 递归 / Linux·macOS 非递归）
- **边缘批处理**：`name.back()` 空串防御（根目录 `filename()` 为空）、`.o`/`.obj` 后缀提为常量、CLI argv 嵌入 NUL 已知限制注释

### 代码质量

- **JSON 解析器替换**：手写 `load_links_json` 解析器改 `nlohmann/json`——支持标准转义与 Unicode，畸形 JSON 报错清晰
- **大函数拆分**：`parse_config` 按 TOML 节拆为 9 个私有 helper；`compile_one_source` 拆出记录条目/依赖解析 helper——纯提取零行为漂移
- **cli 重复代码收敛**：positional 数量校验提取 `require_positional`/`optional_positional`/`reject_positionals` 共享 helper

### 测试

- **永真断言清理**：`test_file_watcher` 三个 `call_count >= 0` 永真断言改为轮询等待 + 精确路径集合断言，事件无法送达的环境显式 SKIP
- **argparse 单测**：新增 `test_argparse.cpp` 直接测 tokenizer（长短选项/分组/`--` 透传/报错路径）
- 全量测试零回归：630 用例 / 2918 断言（含集成）。

---

## 1.1.2 (2026-08-08) — 补丁发布

1.1.x 稳定线补丁。基于多模块代码质量评审，修复 **4 处安全漏洞**与 **7 处静默产出错误结果的正确性 bug**。**不新增命令、不弃用任何接口**，公共 API 保持不变（见文首 API 稳定性）。

### 安全加固

- **解压路径包含校验（zip-slip）**：归档条目名统一按 `/` 与 `\` 切分，拒绝 `..` 分量、绝对路径、盘符与 UNC 前缀，再经目录边界兜底；tar.gz 解压输出封顶 1 GiB（防 zip-bomb）——恶意包无法再写到暂存目录之外
- **归档命令转义**：`ar`/`lib.exe` 归档命令的所有路径经 `escape_shell_arg` 转义——对象路径源自归档内源文件名，可能含 `$`/反引号/空格，裸引号在 POSIX `sh -c` 下可命令注入
- **`ezmk.file_write` 硬限制收紧**：项目根外禁写检查改用 `lexically_normal` + 目录边界判断，堵住 `../` 越界与 `<root>X` 前缀边界误判
- **Lua 沙箱收敛**：utils 脚本沙箱改为受限全局表，`dofile`/`loadfile`/`load`/`require`/`debug`/`package` 解析为 `nil`，`_G` 指向沙箱自身——脚本不能读盘上文件、不能从磁盘加载代码，`[utils.permissions]` 成为真正的执行边界

### 正确性修复

- **链接假成功**：产物 temp→rename 失败（Windows 下被运行中 exe/杀软占用）不再打印 `build_success`，改为报错并给出路径与原因
- **缓存签名补全**：`compile_options_signature` 纳入 `stdlib` 与 `-fPIC`——改 `[project].stdlib` 或 `type` static↔shared 不再复用陈旧对象
- **`--locked` 误报修复**：lockfile 记录根项目直接依赖（`direct_deps`），`depends_changed` 改为直接依赖精确比较（含版本约束）——有传递依赖时 `--locked` 不再恒误报
- **Windows 安装脚本修复**：`run_script` 不再用 `cd /d ... && ...` 前缀（`cd` 是 cmd 内建、`CreateProcessA` 无法启动），工作目录改经子进程 `lpCurrentDirectory`/`chdir` 注入——`.sh`/`.ps1`/`.bat` 安装脚本在 Windows 恢复可用
- **TOML 写入转义**：`write_default_config` / `ezmk.lock` / repo 列表写入统一 `toml_quote`——项目名/包名含引号或换行不再写坏配置
- **安装事务化**：安装先备份旧包、新包完全就绪后才替换，失败回滚——中途失败不再删掉既有版本；`copy_recursive`/`remove_all` 的真实失败不再被吞掉
- **确定性构建数据竞争**：`SOURCE_DATE_EPOCH` 改经子进程环境注入（POSIX fork 后 `setenv`），不再从工作线程改进程全局环境——`deterministic` + `-jN` 输出恢复确定

### 测试

新增 `test_lockfile.cpp`、解压安全、`run_command` `RunOptions`、确定性等用例。全量测试零回归：592 用例 / 2813 断言（含集成）。

---

## 1.1.1 (2026-08-08) — 补丁发布

1.1.x 稳定线补丁。优化 `compile_commands.json`（clangd 索引）的生成算法，并新增构建后自动生成配置项。**不新增命令、不弃用任何接口**，公共 API 保持不变（见文首 API 稳定性）。

### 优化 compile_commands.json 生成算法

- `ezmk utils cc` 输出的 compile_commands.json 现在与真实构建命令**完全一致（drift-free）**：完整包含此前缺失的 `@link:` 解析目录、依赖包 `extra_includes`、`-stdlib`、确定性标志、宏 `-D`、`--profile` 与 MSVC 翻译等
- 输出为 clangd 推荐的 `arguments` 数组（免 shell 双重转义歧义），`file` 相对项目根、`directory` 为项目根绝对路径，条目稳定排序、原子写
- 编译命令构造收敛为**单一事实源**（`build_compile_args()`），构建与索引共用同一实现——任何新增编译标志自动进入 compile_commands.json

### 新增配置项

- `[compile].compile_commands`（bool，默认 `false`）：为 `true` 时 `ezmk build` 链接成功后自动生成 compile_commands.json（对标 CMake `CMAKE_EXPORT_COMPILE_COMMANDS`），输出与本次构建逐条一致
- `ezmk build --compile-commands`：单次临时启用，无需改配置

### 测试

全量测试零回归：单元 546 用例 / 2621 断言。

### 发布后跟进项

- `macos-x64` 产物：Intel `macos-13` runner 在 GitHub free tier 长期无分配，job 仍在队列（与 1.1.0 相同情况；runner 可用时自动上传 `ezmk-macos-x64.tar.gz` 至 v1.1.1 Release）

---

## 1.1.0 (2026-08-07) — 正式版发布

合并 `1.1.0-dev.1` ~ `dev.7` 与 `1.1.0-pre.1` ~ `pre.3` 的正式版：包编译与开发体验（dev）+ 用户触达改善（pre.1）+ 文档检查（pre.2）+ 缺陷收集与 CI（pre.3）。**公共 API 自此永久稳定**（见文首 API 稳定性）。

### 里程碑

从 1.0.0 到 1.1.0 的关键交付：

- **包编译与产物安装**：`precompiled` 包、`[install]` 配置节、`ezmk project install`
- **多平台共包与分发**：`os_arch_toolchain` triple、`index.toml` 平台映射、`ezmk project pack`
- **测试系统**：`ezmk test`（Catch2 + ezmk 内置框架）、`[test]` 配置节、30s 超时
- **包生态**：硬依赖前置检查 + 自动安装、`want` 可选依赖交互询问
- **开发体验**：顶层别名、`--help` 重组、Agent Skills、`stdlib`/`lang` 泛化、GNU 扩展、`ezmk-official-utils`
- **质量与 CI**：`.github/workflows/ci.yml`（push/PR）、测试系统缺陷修复、zsh 补全修正、`check-i18n.py` 三向校验
- **发布与分发**：`v1.1.0` GitHub Release（`release.yml` 首次真实运行：linux-x64 / windows-x64 / macos-arm64 + 独立 `ezmk.exe`）、Homebrew formula（`homebrew-eazymake`）、README 安装脚本回归（修复 release.yml 缺独立 exe 依赖）

### 发布后跟进项

- `macos-x64` 产物：Intel `macos-13` runner 在 GitHub free tier 长期无分配，job 仍在队列（runner 可用时自动上传至同一 Release）
- winget manifest：Release 产出便携二进制而非 winget 安装器，且 `winget-pkgs` PR 需 fork 大仓——作为发布后跟进项
- `brew install` / `install.sh` Linux 真机烟测

### 测试

全量测试零回归：单元 546 用例 / 2617 断言 · 含集成 556 用例 / 2666 断言。

---

## 1.1.0-pre.3 (2026-08-04) — 缺陷收集与未实现项补全

聚合 pre.2 之后的全量已知缺陷与未实现项：测试系统缺陷修复、CI 测试工作流、工具/文档缺陷修正，以及发布流水线文档项。

### 测试系统缺陷修复

- **`run_command()` 超时支持**：新增可选 timeout 参数（POSIX `fork`/`waitpid` 轮询 + `SIGKILL`；Windows `WaitForSingleObject` 超时 + `TerminateProcess` + 非阻塞管道排空）；调用方不传即无超时，向后兼容
- **`ezmk test` 30s 超时生效**：ezmk 内置框架每个测试 30s 硬超时，超时记为 FAIL 并归入 `timed_out` 计数（原 `timed_out` 恒为 0，一个挂起的测试会无限阻塞整个套件）
- **Catch2 解析加固**：放弃逐行 `PASSED`/`FAILED` 文本猜测，改为退出码 + 汇总行解析（`test cases:` / `All tests passed` 两种格式，失败回退退出码）；`--filter` 透传行为不变
- **`check_built` 修正**：`shared` 类型检查真实 `.dll`/`.so` 产物（删除 DLL 后 `ezmk test` 正确触发重建）；`utils` 类型明确跳过 build-first
- **watch 集成测试去 flaky**：日志轮询替代固定 sleep、修复 Windows `start /B` 不继承 CWD 的 bug、`EZMK_LANG=en` 去 locale 依赖、断言 WARN→CHECK

### CI 与构建脚本

- **新增 `.github/workflows/ci.yml`**：push/PR 触发——Ubuntu 跑 `test-all`（单元 + 集成）、Windows (MSYS2) 跑 `test`（单元）、zsh-completions job 回归 `install.sh` 的 zsh 补全激活逻辑
- **`build.sh` 测试退出码透传**：`test`/`test-all`/`integration` 不再吞掉测试套件失败（原 `|| true` 恒退出 0），CI 因此可作为回归 gate

### 工具/文档缺陷修正

- **`package-authoring.md`（en/zh）**：删除对不存在的 `ezmk utils sha256` 的引用（文档已有 `sha256sum` / `Get-FileHash` 替代）
- **`scripts/check-i18n.py`（新增）**：i18n 三向一致性校验（`i18n-keys.def` ↔ `locale/en.json` ↔ `locale/zh.json`），273 key 三方一致
- **过时测试基线修正**：`ezmk-test` skill（538/2440 → 546/2617、集成 7 → 8）、`copilot-instructions`（~538/2440 → 546/2617）、`technical.md`（en/zh 545 → 546）

### 发布流水线文档

- **`plans/1.1.0/1.1.0.md`（新增）**：1.1.0 最终发布计划（合并 dev.1~dev.7 + pre.1~pre.3，含发布门槛预检、打 tag 触发 `release.yml`、Homebrew/winget 分发步骤）
- **Tutorial 09-test.md / 10-top-level-aliases.md（en/zh，新增）**：`ezmk test` 专题教程 + 顶层别名快速参考

### 测试

- 全量测试通过，零回归（单元 546 用例 / 2617 断言 · 含集成 556 用例 / 2666 断言）

---

## 1.1.0-pre.2 (2026-08-03) — 文档检查

对 1.1.0-dev.7 与 1.1.0-pre.1 之后的全量文档审计，确保文档与代码一致，并补齐 pre.1 遗留项。

### CLI 文档更新

- **顶层别名章节**：`docs/en/cli.md` / `docs/zh/cli.md` 新增 "Top-level aliases" / "顶层别名" 章节，命令表格改为别名优先（完整形式标注在描述中）
- **README 补 `ezmk pack`**：`README.md` / `README_ZH.md` 命令速览补充顶层别名
- **Tutorial 别名化**：`tutorial/en` ×6 + `tutorial/zh` ×6 + `faq.md`（en/zh）代码示例改为顶层别名优先（首次出现处标注完整形式）
- **`docs/en/technical.md`**：zsh 补全路径修正 + 测试数据更新

### `config_file.md` 补全

- **`[install]` 配置节**：`prefix` / `bindir` / `libdir` / `includedir` / `sharedir`（en + zh）
- **`[test]` 配置节**：`dirs` / `framework` / `flags`（en + zh）

### pre.1 遗留项补齐

- **`docs/zh/technical.md`**（新建）：`docs/en/technical.md` 中文翻译
- **`res/ezmk.zsh`**（新建）：zsh 补全脚本迁移至 `res/`（原 `completions/_ezmk`），`install.sh` / `release.yml` / `technical.md` 路径同步

### 版本号

- **`build.sh` 默认版本 `1.0.0` → `1.1.0`**：修正 fallback 版本号（未设置 `EZMK_VERSION` 时）

### CHANGES.md 补全

- 补充 `1.1.0-dev.7`（包生态拓充与包处理改善）与 `1.1.0-pre.1`（改善用户触达）条目

### 测试

- 全量测试通过，零回归（单元 545 用例 / 2613 断言 · 含集成 555 用例 / 2661 断言）

---

## 1.1.0-pre.1 (2026-08-02) — 改善用户触达

改善新用户首次接触 EazyMake 的体验：顶层命令别名、`--help` 输出重组、README 精简、API 稳定性承诺。

### 顶层命令别名

- **7 个顶层别名**：`build` / `run` / `clean` / `watch` / `install` / `test` / `pack`，对应 `project <action>` 完整形式
- 别名与完整形式完全等价，所有标志与参数行为一致；日常使用推荐短形式

### `--help` 输出重组

- 输出按日常 / 初始化 / 高级分组（`help_section_daily` / `help_section_init` / `help_section_advanced`）
- 顶层别名为主行，完整形式标注（`help_full_form`）；新增 6 个 i18n key（中英双语）

### README 精简重写

- `README.md` / `README_ZH.md` 重写为面向普通用户（快速开始 / 命令速览 / 文档索引）
- 技术栈与依赖表迁移至 `docs/en/technical.md`

### API 稳定性承诺

- **v1.1.0 起公共 API 永久稳定**：命令与 `ezmk.toml` 核心配置节（`[project]` / `[compile]` / `[link]` / `[depends]` / `[test]` / `[install]`）不再破坏性变更
- 破坏性变更仅在 `2.0.0` 引入，并提前至少一个次版本发出弃用警告（CHANGES.md `## API 稳定性`）

### zsh 补全

- `completions/_ezmk` 增加顶层别名补全与 `project install` / `pack` / `test` 子命令

### 测试

- 全量测试：**545 用例 / 2613 断言**，零回归

---

## 1.1.0-dev.7 (2026-08-01) — 包生态拓充与包处理改善

扩充官方仓库包生态（12 个新包 + 10 个 Boost header-only 子库），并改善包处理：构建时硬依赖前置检查、仓库安装时自动安装缺失依赖、可选依赖交互式询问。

### 包生态拓充

- **12 个新包**：`openssl`、`libcurl`、`protobuf`、`gRPC`、`hiredis`、`sqlitecpp`、`libpqxx`、`msgpack-c`、`tomlplusplus`、`cpp-httplib`、`eigen`、`googletest`（网络通信 / 数据库 / 序列化 / 科学计算 / 测试框架）
- **10 个 Boost header-only 子库**：`boost-asio`、`boost-beast`、`boost-filesystem`、`boost-system`、`boost-smart-ptr`、`boost-tokenizer`、`boost-uuid`、`boost-random`、`boost-math`、`boost-functional`
- **已有包版本更新**：0.9.7/0.9.8 的 42 个存量包逐一核对上游新版本并升级（Boost×10 → 1.88.0 等）

### 构建时硬依赖前置检查

- **`package_available()`**：新增 `pkg::` 接口，遍历已注册仓库搜索包名
- **`prepare_build_state()`**：构建前遍历 `[depends].lib`，缺失时输出语义化错误 + 仓库可安装提示（`missing_dep_at_build`），替代原始编译器报错

### 仓库安装时自动安装缺失库

- **硬依赖自动安装**：`pkg install` 从仓库安装时，`[depends].lib` 缺失 → 自动递归安装（含传递依赖），替代原先的 `fatal`
- **可选依赖交互式询问**：`[depends].want` 缺失 → 询问 `[Y]es/[N]o/[A]ll/[D]eny-all`；`A`/`D` 递归穿透子包；非交互模式（`-y`）保持跳过

### 测试

- 全量测试通过，零回归

---

## 1.1.0-dev.6 (2026-08-01) — 测试系统

新增 `ezmk project test`（`pt`）命令，支持 Catch2 和 ezmk 内置框架两种测试模式。

### `[test]` 配置节

- **`test.dirs`**：测试源文件目录（`string[]`，默认 `["test"]`）
- **`test.framework`**：测试框架（`"catch2"` | `"ezmk"`，大小写不敏感，默认 `"catch2"`）
- **`test.flags`**：额外测试编译标志（`string[]`，默认 `[]`）
- 所有字段可选，旧项目无此节可正常运行（全部有默认值）

### CLI

- **`ezmk project test`**：一键编译 → 构建测试 → 运行 → 汇总
- **`ezmk pt`**：简写别名
- **`--framework` / `-f`**：临时覆盖测试框架（不修改 `ezmk.toml`）
- **`--filter`**：过滤测试名称（Catch2 传入测试名；ezmk 做文件名子串匹配）
- **`--verbose` / `-V`**：展示每个测试的详细输出

### Catch2 模式

- **自动检测**（优先级）：项目作用域已安装 → `include/vendor/catch2.hpp`（单头） → 用户/全局作用域已安装 → 报错提示安装
- **入口生成**：自动检测用户自定义 `main`；无则生成 `.ezmk/cache/test_main.cpp`（`CATCH_CONFIG_MAIN` + `catch_all.hpp`）
- **链接**：自动查找并链接 `libcatch2.a`（支持 project/user/global 作用域）

### ezmk 内置框架模式

- **零依赖**：每个 `.cpp` 独立编译为可执行文件，`return 0` = PASS，非 0 = FAIL
- **轻量断言宏**：`include/ezmk/test-assert.h` — `EZMK_ASSERT` / `EZMK_ASSERT_EQ` / `EZMK_ASSERT_NEQ`
- **独立运行**：每个测试以子进程运行，捕获 stdout/stderr + 退出码

### 测试

- 全量测试：**545 用例 / 2557 断言**，零回归

### 涉及文件

| 文件 | 变更 |
|------|------|
| `include/ezmk/config.hpp` | 修改：`TestConfig` + `EzConfig::test` |
| `src/config.cpp` | 修改：`[test]` 节解析 |
| `include/ezmk/cli.hpp` | 修改：`Command::ProjectTest` + test 选项 |
| `src/cli.cpp` | 修改：`project test` 命令 + `pt` 别名 + 选项解析 |
| `include/ezmk/build.hpp` | 修改：`run_tests()` 声明 |
| `src/build.cpp` | 修改：`run_tests()` 实现（~500 行） |
| `src/main.cpp` | 修改：`Command::ProjectTest` 分发 |
| `include/ezmk/test-assert.h` | **新建**：轻量断言宏 |
| `include/ezmk/i18n-keys.def` | 修改：新增 4 个 i18n key |
| `locale/en.json`、`locale/zh.json` | 修改：中英文翻译 |

---

## 1.1.0-dev.5 (2026-08-01) — 默认 util 包与链接机制

新增官方 utils 包（`ezmk-official-utils`）、`@link:` 链接机制、watch 空路径修复。

### `ezmk-official-utils` 包

- **三个官方工具**：`link`（`.ezmk/links.json` 管理）、`cc`（从内置迁移的 `compile_commands.json` 生成器）、`gen-build-package`（生成自包含构建包 `.tar.gz`）
- **包结构**：`ezmk.toml`（`type = "utils"`, `tools = ["link", "cc", "gen-build-package"]`）+ 3 个 Lua 脚本 + `README.md`
- **`cc` 迁移**：从 `pkg/ezmk-cc/` 内置工具迁移到 `ezmk-official-utils/utils/cc.lua`，通过标准 utils 查找链（project → user → global）发现；`find_utils_script()` 无需变动（已是通用扫描）
- **`install.sh` / `install.ps1`**：安装后自动预装 `ezmk-official-utils`（全局作用域），失败不阻塞安装

### `@link:` 链接机制

- **`.ezmk/links.json`**：项目级链接映射（`{"name": "relative/path"}`），支持跨目录源文件共享
- **`resolve_link_path()`**：`config.cpp` 中解析 `@link:<name>` 引用 → 目标路径；支持链式解析（A→B→C，深度限制 10 层）；循环链接检测
- **`parse_link_syntax()`**：`util.cpp` 中解析 `@link:<name>/sub/path` 格式，验证名称合法性
- **`parse_config()` 集成**：在 `src_dirs` / `include_dirs` / `link_dirs` 中自动展开 `@link:` 引用
- **`link.lua` 工具**：`ezmk utils link add/remove/list/show` — 命令行管理 `.ezmk/links.json`

### `gen-build-package` 工具

- **`ezmk utils gen-build-package`**：将项目打包为自包含 `.tar.gz` 构建包（源文件 + 头文件 + `ezmk.toml` + 生成 `build.sh`/`build.ps1`）
- **选项**：`--output <dir>`（输出目录）、`--name <name>`（包名）、`--help`

### Watch 修复

- **空路径 bug**：`main.cpp` 中 `ezmk.toml` 使用 `proj_root / "ezmk.toml"` 绝对路径，避免 `parent_path()` 返回空字符串传入 `fs::absolute()`
- **防御性检查**：`FileWatcher::add_directory()` 空路径跳过 + warning
- **测试**：`test_file_watcher.cpp` 新增空路径传入不崩溃用例

### 测试

- 全量测试：**545 用例 / 2541 断言**，零回归

---

## 1.1.0-dev.4 (2026-07-31) — 编译器与语言配置增强

增强语言标准配置的灵活性和用户友好度，支持标准库选择与编译器拓展。

### `project.stdlib` 支持

- **`[project]` 新增 `stdlib` 字段**：可选 `libstdc++`（默认）或 `libc++`；支持别名 `glibcxx`/`gnu` → `libstdc++`、`llvm` → `libc++`
- **`-stdlib=` 自动注入**：Clang + `libstdc++` → `-stdlib=libstdc++`；GCC/Clang + `libc++` → `-stdlib=libc++`；MSVC 不注入（仅使用 STL）；GCC + `libc++` 时输出 warning（支持有限）
- **`EZMK_STDLIB` 预定义宏**：编译时自动注入（`"libstdcxx"` / `"libcxx"`），`++` 替换为 `xx` 以避免 `+` 被误解析；用户可据此条件编译

### `project.language` 泛化

- **大小写不敏感 + 变体统一**：`c++17` / `CXX17` / `CPP17` → 标准化为 `CPP17`；`C++`/`CXX` → `CPP` 自动识别
- **`normalize_lang()` 泛化函数**：统一处理语言和标准库字符串（upper-case + trim），C++/CXX → CPP 在 `parse_language()` 中处理避免污染 stdlib 值
- **版本默认**：仅 `C++`（无版本号）→ 默认 `C++17`；仅 `C` → 默认 `C11`
- **`EZMK_LANG` 宏值更新**：使用标准化后的值（如 `CPP17`），而非原始输入

### 编译器拓展支持

- **GNU 前缀检测**：`GNUCPP17` → `-std=gnu++17`；`GNU11` → `-std=gnu11`；`gnuc++20`（小写）→ `-std=gnu++20`
- **`LanguageInfo::gnu_extensions` 字段**：标识是否使用 GNU 拓展
- **non-ISO 警告**：首次使用 GNU 拓展时输出 warning，提示标准的 `CPP17` 替代写法

### 测试

- 全量测试：**544 用例 / 2539 断言**，零回归
- 新增 ~13 用例 / ~69 断言：`normalize_lang()` 18 用例、stdlib 解析 8 用例、`parse_language()` 扩展 10 用例、`get_stdlib_flags()` 7 用例

### i18n

- 新增 2 个 key（`config_err_invalid_stdlib`、`config_warn_gnu_extensions`），含中英双语翻译

---

## 1.1.0-dev.3 (2026-07-30) — Agent Skills 支持

将项目 AI 编码助手指令从单文件 `CLAUDE.md` 拆分为符合 Agent Skills 开放标准的 10 个 skill 文件。

### Dev 侧 Skills（6 个）

- **Build Skill** (`.claude/skills/ezmk-build.md`)：编译命令（`build.sh` + 手动 g++ MSYS2/Linux）、关键 flag 解释、平台差异
- **Test Skill** (`.claude/skills/ezmk-test.md`)：测试运行（Catch2 v3）、测试文件组织、新增测试指南、当前基线数据
- **Codebase Skill** (`.claude/skills/ezmk-codebase.md`)：源码架构（16 个模块职责）、数据流（CLI→config→build→cache→toolchain）、关键设计模式、子系统详解
- **i18n Skill** (`.claude/skills/ezmk-i18n.md`)：X-macro 机制（`i18n-keys.def` → 枚举 + 映射）、添加翻译完整步骤
- **Planning Skill** (`.claude/skills/ezmk-planning.md`)：`plans/` 目录结构、plan 文档格式约定
- **Repo Skill** (`.claude/skills/ezmk-repo.md`)：官方仓库结构、包制作流程、`index.toml` 格式

### 用户侧 Skills（4 个）

- 面向 EazyMake 使用者的 skill 文件，覆盖项目编译、测试、配置和包管理工作流

### `CLAUDE.md` 精简

- 从 ~160 行全量注入精简为 ~30 行入口索引（skill 表 + quick reference），agent 按需加载对应 skill
- GitHub Copilot 桥接文件（`.github/copilot-instructions.md`）

### 测试

- 纯文档变更（skill 文件为 Markdown），不影响编译或测试；全量测试通过

---

## 1.1.0-dev.2 (2026-07-28) — 多平台共包与 project pack

1.1.0 系列第二个开发子版本：多平台共包支持、`index.toml` 平台映射，以及 `ezmk project pack` 一键打包命令。

### 多平台共包支持

- **`util::detect_platform_tag()`**：新增简化平台标签（`win-x64` / `linux-x64` / `mac-arm64`），用于文件名匹配和索引过滤
- **`select_precompiled_archive()`**：预编译包 `lib/` 下按 `lib<name>.<tag>.a` 自动选择当前平台产物；fallback 到无后缀文件（向后兼容）
- **`index.toml` `platform` 字段**：`[[packages]]` 条目新增可选 `platform` 字段（`os-arch` 格式），`read_pkg_from_index()` 搜索时自动按平台过滤；缺失字段的旧条目视为全平台可用

### `ezmk project pack`

- **`util::create_targz()`**：新增 tar.gz 创建函数（ustar tar + raw deflate gzip），基于现有 miniz 库，零新依赖
- **CLI**：`ezmk project pack [--output <dir>] [-v]`，简写 `pp`；将 `static` 项目一键打包为 `<name>-<version>.tar.gz`
- **输出**：自动构建（如未构建）→ 收集 `include/` + `lib<name>.a` + `ezmk.toml` → 打包 → 打印 SHA-256；`-v` 模式额外输出 `index.toml` 条目模板

### 其他

- **`build.cpp`**：依赖包预编译归档收集改为平台感知（`select_precompiled_archive()`），避免多平台文件冲突
- **i18n**：新增 5 个 key（`pack_*`），中英双语翻译

---

## 1.1.0-dev.1 (2026-07-28) — MSVC 包编译、确定性构建与产物安装

1.1.0 系列首个开发子版本。补齐 MSVC 工具链在包管理中的完整支持，引入确定性构建与 lockfile 机制，新增 `project install` 命令。

### MSVC 包编译

- **`compile_package()` MSVC 感知**：归档阶段根据工具链选择 `lib.exe` → `.lib`（MSVC）或 `ar rcs` → `.a`（GCC/Clang），原子写入不变
- **`Toolchain::version`**：`detect_toolchain()` 捕获编译器版本字符串（`g++ --version` / `cl` 首行输出），用于缓存失效判定
- **`index.toml` `[platform]` 三元组**：平台键格式 `{os}_{arch}_{toolchain}`（如 `windows_x86_64_msvc`），解析时 fallback 到旧二元格式（映射到 GCC），向后兼容

### Header-Only 包支持

- **`pkg.toml` `header_only = true`**：0.9.8 遗留字段完成收尾 — 安装时跳过编译+归档，仅复制 `include/`；`ezmk pkg info` 显示 `Type: header-only`

### 确定性构建

- **`[compile]` 新增 `deterministic` + `source_date_epoch`**：GCC/Clang 注入 `-ffile-prefix-map` + `-frandom-seed`；MSVC 注入 `/Brepro`；自动设置 `SOURCE_DATE_EPOCH` 环境变量
- **`SOURCE_DATE_EPOCH` 自动解析**：优先级：环境变量 → `ezmk.toml` 配置 → git HEAD commit 时间戳 → `ezmk.toml` mtime（fallback）
- **`record.json` v1 → v2**：新增 `compiler` / `compiler_version` / `deterministic` 字段；编译器版本变化 → 自动清空缓存；`deterministic` 标志纳入编译选项签名

### Lockfile（`ezmk.lock`）

- **依赖版本与内容锁定**：TOML 格式，记录每个包的精确版本、`sha256`、平台、依赖图
- **API**：`load()` / `save()` / `verify()` / `depends_changed()`
- **集成点**：`ezmk pkg install` 自动生成/更新；`ezmk project build` 启动时校验完整性
- **`--locked` / `--no-lock` CLI flags**：锁模式仅使用 lockfile 安装（不一致则报错）；`--no-lock` 跳过 lockfile 生成
- **确定性构建联动**：`deterministic = true` 时 — lockfile 缺失或校验失败 → error；lockfile 内容哈希纳入编译缓存签名

### `ezmk project install`

- **`[install]` 配置节**：`prefix` / `bindir` / `libdir` / `includedir` / `sharedir`，支持 `~` 展开
- **CLI**：`ezmk project install [--prefix <path>] [--dry-run] [--no-headers] [--no-data] [-v]`，简写 `pi`
- **安装布局**：`executable` → `<bindir>/`；`static` → `<libdir>/`；`shared` → `<bindir>/`（DLL）+ `<libdir>/`（导入库）；头文件 → `<includedir>/<name>/`

### 测试

- 全量测试：**538 用例 / 2504 断言**，零回归
- `record.json` v1→v2 测试更新（version 字段 1→2）

---

## 1.0.0 (2026-07-24) — 正式版发布

首个正式版本。**不修改源代码**（版本号字符串除外），聚焦文档与元数据收尾工作。

### 文档整理

- **`plans/` 目录重组**：拆分为 `dev/`（0.1.6~0.2.6）和 `release/`（0.9.0~1.0.0）子目录，`plans/README.md` 索引更新
- **`docs/zh/cli.md` 全中文翻译**：标题、描述段落、表格全部中文化，与 `docs/en/cli.md` 结构对齐
- **核心文档重写**：`CLAUDE.md`（新增 `detect_install_script` 公开 API、统一 sandbox 框架、`api_version` 字段）、`README.md` + `README_ZH.md`（测试数据更正：538 用例 / 8 集成测试）

### 文档审计（11 项）

- 修复 `pkg.md`（en+zh）"没有中央仓库"→"官方仓库已预注册"
- 验证安装钩子文档、捆绑包引用、`ezmk.toml` 版本标记、仓库 URL、Lua API 函数数量、构建钩子、缓存文档、CHANGES.md 覆盖、教程一致性 — 9 项通过
- Git tag 覆盖：补打缺失的 `v0.1.7`、`v0.9.8`、`v0.9.9`

### 里程碑

从 0.9.0 到 1.0.0 的关键交付：一键安装（`install.sh` / `install.ps1`）→ 官方默认仓库（50+ 包）→ 文档多语言（en+zh）→ 捆绑包迁移 → FAQ/故障排除 → 集成测试（8 个端到端场景）→ 代码重构（消除重复、RAII 修复）→ 依赖版本锁定 → header-only 支持 → CLI 统一 → 安装钩子 Lua 化 → 代码质量门禁（消除 ~70 行重复、参数压缩、栈安全加固）→ 文档审计与翻译补全

---

## 0.9.10 (2026-07-23) — 代码质量重构

消除 0.9.9 引入的代码重复与技术债务，为 1.0.0 正式发布做最后的代码质量门禁。**只重构、不新增功能、不改变外部行为。**

### 重构

- **提取通用 sandbox 执行框架**：新增内部函数 `run_lua_script_with_ctx()`（`BuildCtxFn` 回调模式），统一 sandbox 构建→脚本加载→chunk 执行→`run()` 调用→退出码提取的完整流水线；`run_hook_script()` 和 `run_install_hook_script()` 退化为薄封装（消除 ~70 行重复代码）
- **压缩 `run_install_script()` 参数**：引入 `InstallHookContext` 结构体（`pkg_name`/`pkg_root`/`install_path`/`scope`），函数参数 9→6
- **Lua 栈安全加固**：`register_api()` 调用前后增加 `lua_gettop` 断言（debug build），防止栈泄漏
- **`detect_install_script()` 可测试化**：从 `static` 函数提升为 `pkg.hpp` 公开 API，新增 5 个单元测试用例（`.lua` 优先、仅 `.lua`、无脚本、无脚本目录、平台脚本 fallback）

### 测试

- 新增 5 个 `detect_install_script` 测试用例
- 全量测试：**538 用例 / 2440 断言**（含 integration），零回归

---

## 0.9.9 (2026-07-22) — 安装钩子 Lua 化

消除最后的技术债务——将安装生命周期钩子从 Shell 脚本迁移至 Lua，与构建钩子（0.2.3）形成统一技术栈。

### 功能

- **安装钩子 Lua 化**：`preinstall`/`postinstall` 钩子支持 `.lua` 脚本（跨平台统一），`detect_install_script()` 优先检测 `.lua` 再 fallback 到平台特定脚本（`.ps1`/`.bat`/`.sh`）
- **统一上下文传递**：Lua 钩子通过 `ctx` 表接收安装上下文（`pkg_name`/`pkg_root`/`install_path`/`scope`/`pkg_version`/`pkg_type`）
- **安全模型对齐**：Lua 安装钩子运行在 sandbox 中（已移除 `os`/`io`，`ezmk.*` API 沙箱限制），无需打开编辑器审查，仅需用户确认
- **向后兼容**：旧包的 `.sh`/`.ps1`/`.bat` 脚本继续工作，无需立即迁移
- **新增 i18n 键**：`install_hook_lua_error`、`install_hook_no_run`（中英文）

### 代码与测试

- 新增 `lua::run_install_hook_script()`（`src/lua_api.cpp` + `include/ezmk/lua_api.hpp`）
- 重构 `run_install_script()` 和 `detect_install_script()` 支持 Lua 优先检测（`src/pkg.cpp`）
- 新增 9 个测试用例覆盖：基本执行、ctx 表完整性、退出码、空 L 指针、缺失 run()、Lua error、语法错误、作用域、无配置文件的降级行为
- 测试总计：533 用例 / 2430 断言，零回归

### 文档

- 更新安装钩子章节（`docs/en/pkg.md` + `docs/zh/pkg.md`）：Lua 钩子规范、`ctx` 表定义、示例代码、检测优先级
- 更新安全模型文档（`docs/en/safety.md` + `docs/zh/safety.md`）：新增安装钩子安全说明与汇总表

---

## 0.9.8 (2026-07-22) — CLI 改进、默认仓库扩充与文档检查

1.0.0 之前最后一个功能版本，聚焦 CLI 输出一致性与仓库生态再扩充。

### 新增功能
- **CLI 输出统一 `[ezmk]` 前缀**：`ezmk pkg info`、`ezmk repo info`、`ezmk repo list` 输出统一添加 `[ezmk]` 前缀，新增 `util::info_line()` 辅助函数（无色、stderr、线程安全），与 `util::info()`/`warn()`/`error()` 形成一致的输出规范
- **`--verbose` 简写展开提示**：使用简写命令（`ri`/`ki`/`pb` 等 18 个）时，`-v`/`--verbose` 显示展开映射（如 `[ezmk] 简写展开: ri → repo info`）；`-v`/`--verbose` 提升为全局标志，所有子命令接受且静默忽略
- **默认仓库新增 20 个包**：
  - **stb 系列（10 个）**：`stb-image`、`stb-image-write`、`stb-image-resize`、`stb-truetype`、`stb-rect-pack`、`stb-perlin`、`stb-sprintf`、`stb-ds`、`stb-textedit`（header-only）+ `stb-vorbis`（需编译），均为 MIT/Public Domain 单文件 C 库
  - **Boost header-only 系列（10 个）**：`boost-config`、`boost-assert`、`boost-core`、`boost-static-assert`、`boost-throw-exception`、`boost-lexical-cast`、`boost-algorithm`、`boost-optional`、`boost-variant2`、`boost-mp11`（BSL-1.0，C++17，v1.87.0）

### 修复
- 子命令解析器返回新 `CliArgs` 时丢失顶层设置的字段（如 `shorthand_expansion`）— 捕获结果后传递
- `-v`/`--verbose` 作为全局标志时错误消费 `--` 之后的位置参数 — 添加 `--` 边界检查

### i18n
- 新增 i18n key：`shorthand_expansion`（en: `"shorthand: {mapping}"`, zh: `"简写展开: {mapping}"`）

### 测试
- 全量测试：**524 用例 / 2413 断言**，零失败、零回归

---

## 0.9.7 (2026-07-21) — 默认仓库生态扩展

仓库从 9 个包扩展到 31 个包，新增 header-only 和预编译包支持。

### 新增功能
- **22 个新包**：5 个独立包（`cli11`/`zlib`/`glfw`/`sdl2`/`yaml-cpp`）+ 1 个 `imgui` 核心 + 16 个 imgui 后端（7 平台 + 9 渲染器）
- **Header-only 包支持**：`ezmk.toml` 新增 `header_only = true`，安装时跳过编译步骤，仅复制头文件
- **预编译包支持**：`ezmk.toml` 新增 `precompiled = true`，支持分发预编译 `.a`/`.lib` 文件
- **包制作指南**：新增 `docs/en/package-authoring.md` + `docs/zh/package-authoring.md`

---

## 0.9.6 (2026-07-18) — 功能补全与生态完善

聚焦最后一个核心功能缺口（依赖版本锁定）和开发体验提升（构建进度、格式化基础设施、启动 Logo）。

### 新增功能
- **依赖版本锁定**：`ezmk.toml` 中 `[depends]` 支持 `pkg@1.2.3`（精确）、`pkg^1.0`（兼容）、`pkg~1.2`（近似）、`pkg>=1.0`（GTE）、`pkg>1.0`（GT）五种版本约束语法；纯字符串格式（无约束）向后兼容
- **构建进度显示**：并行编译（`-j > 1`）时显示 `[N/M] src/file.cpp` 逐文件进度 + `(cached)` 缓存命中标记 + 构建耗时摘要
- **ASCII Logo**：`ezmk` 裸运行时显示彩色 Logo（外部资源 `res/logo.txt`，编译期由 `scripts/embed-logo.py` 嵌入）
- **.clang-format**：项目根目录新增 `.clang-format` 配置（LLVM 风格 + 项目定制）

### 数据结构变更
- `config.hpp`：新增 `VersionConstraint`（含 Op 枚举）和 `DependsEntry`（name + constraint）结构体；`DependsSection::libs` / `want` 从 `std::vector<std::string>` 改为 `std::vector<DependsEntry>`
- `repo.hpp`：新增约束感知的 `search_package()` 重载

### 构建增强
- **构建失败摘要**：并行编译失败时显示 `Build failed (X cached, Y compiled, N error(s))` 摘要
- **版本约束运行时校验**：`build.cpp` 构建阶段验证已安装包版本是否满足 `ezmk.toml` 约束；`pkg.cpp` 安装阶段验证依赖版本

### i18n
- 新增 5 个 i18n key：`config_err_empty_depends_entry`、`config_err_version_missing`、`pkg_constraint_unsatisfied`、`build_elapsed_time`、`build_failed_summary`，含中英双语翻译

### 测试
- 测试套件：**514 个测试用例，2353 个断言全部通过**（+17 用例，+103 断言 vs 0.9.5.1）
- 新增 10 个解析测试：5 种运算符正向 + 新旧格式混用 + 空白处理 + want 约束 + 边界报错
- 新增 7 个约束校验测试：5 种运算符的匹配/不匹配边界
- 新增 1 个集成测试：5 个子场景覆盖精确/兼容约束匹配/不匹配 + 无约束向后兼容

### 文档
- `CONTRIBUTING.md`：新增 `.clang-format` 使用说明、IDE 集成指引、提交前检查清单

---

## 0.9.5.1 (2026-07-17) — 代码重构与质量清理

不新增用户可见功能，专注代码质量：消除重复、修复资源管理、补全测试盲区、移除死代码。

### 重构
- **`build.cpp` — 链接阶段统一**：提取 `execute_link()` 通用函数，`link_phase()` 中 6 个重复块（static/shared/exe × MSVC/GCC）简化为单行调用，消除 ~150 行重复
- **`cache.cpp` — 编译逻辑统一**：`compile_sources()` 改为委托 `compile_one_source()`，消除 ~270 行重复的编译管道代码
- **`file_watcher.cpp` — debounce 统一**：提取 `check_and_flush()` 成员函数，Windows/Linux/macOS 三处 ~20 行重复的 sleep→elapsed→flush 逻辑统一为单行调用
- **`main.cpp` — 仓库更新统一**：提取 `auto_update_repos()`，ProjectBuild/ProjectRun/ProjectWatch 三个分支中的重复 auto-update 代码块统一
- **`config.cpp` — 配置名校验统一**：提取 `is_valid_profile_name()`，`[compile.profile.*]` 和 `[link.profile.*]` 中重复的 profile 名称校验逻辑合并

### 资源管理修复
- `lua_api.cpp`：`g_cached_config` 原始指针 → `std::unique_ptr<config::EzConfig>`（异常安全）
- `file_watcher.cpp`：`OVERLAPPED*` 手动 new/delete → `std::unique_ptr<OVERLAPPED>` 池管理（消除泄漏风险）
- `lua_api.cpp`：全局变量线程安全性假设注释文档化
- `cache.cpp` + `build.cpp`：并行编译 record 只读不变量注释文档化

### 死代码移除
- 移除 `ParsedOptions::count()`（零调用方）
- 移除 `native_path()`（零调用方）

### i18n
- 新增 2 个 i18n key：`toolchain_msvc_detected`、`cache_hit_detail`，含中英双语翻译
- `toolchain.cpp` / `cache.cpp` 硬编码英文字符串 → i18n key

### 测试
- 测试套件：**497 个测试用例，2250 个断言全部通过**（+6 用例，+9 断言）
- **`compare_version()` 完整覆盖**（`test_util.cpp`）：10 个 TEST_CASE，覆盖相等、主/次/补丁差异、缺失段默认 0、预发布标签剥离、构建元数据剥离、宽数字段、长版本号、边界值
- **`extract_archive()` 基础覆盖**（`test_util.cpp`）：不支持格式抛出异常、无效 zip 抛出异常、不存在文件抛出异常
- **`compile_options_signature` 补全**（`test_cache.cpp`）：新增 `msvc_flags` 影响签名、`std_flag` 影响签名两项测试
- **`resolve_dependency_order` 增强**（`test_pkg.cpp`）：验证错误消息包含缺失包名
- **共享测试基础设施**：新建 `test/test_helpers.hpp`，提取 TempDir / CwdGuard / EnvGuard / write_minimal_config 等跨文件复用 fixtures
- `file_watcher.hpp` 平台宏复用 `util.hpp` 的 `EZMK_WIN`/`EZMK_MACOS`/`EZMK_LINUX`，删除重复检测逻辑

---

## 0.9.5 (2026-07-17) — 跨平台体验与质量保障

Windows 原生安装体验、端到端集成测试、三平台冒烟测试准备。1.0.0 之前的质量保障版本。

### 新增
- **PowerShell 安装脚本** (`install.ps1`)：Windows 原生一键安装，对标 `install.sh`。从 GitHub Release 下载预编译 `ezmk.exe`，SHA-256 校验，原子化安装到 `%LOCALAPPDATA%\ezmk\bin`，自动配置用户 PATH + 预注册官方仓库。支持 `-Version` / `-InstallDir` / `-NoPath` / `-DryRun` 参数
- **端到端集成测试** (`test/test_integration.cpp`)：7 个场景、41 个断言，覆盖完整 build pipeline —— 从零创建项目 → 编译 → 运行、增量构建缓存命中、Watch 模式文件变更检测、`ezmk utils cc` 生成 compile_commands.json、项目目录布局验证、CLI 基本命令（version/help）。全部标记 `[integration]` tag，支持按需运行或跳过
- **`build.sh` 测试模式扩展**：新增 `test-all`（单元 + 集成）、`integration`（仅集成测试）目标；test 模式默认跳过 `[integration]` 用例（`~"[integration]"`）；集成测试前自动编译 ezmk 二进制；通过 `EZMK_TEST_BIN` 环境变量传递给测试

### 变更
- **Windows 安装文档**：`README.md` / `README_ZH.md` / `docs/en/cli.md` / `docs/zh/cli.md` 新增 Windows 原生安装章节（`install.ps1` 使用说明 + 参数表）
- **环境变量表扩展** (`docs/en/cli.md` / `docs/zh/cli.md`)：新增 `EZMK_TEST_BIN` 条目

### 测试
- 测试套件：**491 个测试用例，2250 个断言全部通过**（+9 用例，+41 断言）
- 单元测试 482 用例 2209 断言；集成测试 9 用例 41 断言
- Watch 模式测试为时序敏感型（Windows 上可能假阴性），使用 WARN 而非 FAIL

---

## 0.9.4 (2026-07-15) — 文档与质量完善

文档补全与代码质量打磨，不新增核心功能。

### 新增
- **FAQ / 故障排除文档**：`docs/en/faq.md` + `docs/zh/faq.md`，覆盖安装/构建/包管理/配置/跨平台五大类 25+ 条常见问题及排错流程
- **离线场景文档**：FAQ 新增离线使用章节，涵盖本地仓库镜像、手动下载归档、USB/内网共享镜像三种方案
- **Lua API 版本化基础设施**：新增 `EZMK_LUA_API_VERSION` 常量（当前为 1）+ `ezmk.api_version` Lua 字段，脚本可通过 `if ezmk.api_version >= 2 then ... end` 做兼容性判断
- **`util::closest_match()` 模糊匹配函数**：基于 Levenshtein 编辑距离，为未知命令/profile 提供 "did you mean" 建议
- **API 版本化策略文档**：`docs/en/utils.md` + `docs/zh/utils.md` 新增"API 版本化"章节，定义向后兼容策略（仅不兼容变更触发版本号递增；废弃函数保留 ≥2 个 minor 版本后移除）

### 变更
- **错误信息打磨**：修复 `cli.cpp` 空异常消息（`throw std::invalid_argument("")` → i18n 化错误）；未知 profile 和未知命令增加 "did you mean" 模糊匹配建议
- **`std::runtime_error` 审计**：排查 `src/` 中所有裸 `throw std::runtime_error(...)` 位置，面向用户的错误信息改为 i18n 化
- **CHANGES.md 补全**：补全 0.9.0 ~ 0.9.4 版本条目

---

## 0.9.3 (2026-07-14) — 捆绑包迁移

将 7 个捆绑预编译库包迁移至官方仓库，清理主项目冗余文件。

### 变更
- **7 个捆绑包迁移至官方仓库** (`ezmk-repo`)：catch2 (3.6.0), fmt (10.2.1), lua (5.4.7), nlohmann_json (3.11.3), spdlog (1.14.1), sqlite3 (3.46.0), tinyxml2 (11.0.0)
- **逐包标准化**：补全 `version` 字段、TOML 格式更新 (`include_dir` → `include_dirs`)、补 `language` 字段、清理硬编码 `-Wall -O2`
- **仓库侧**：`sources/` 新增 7 个源工程，`packages/` 新增 7 个归档，`index.toml` 含 9 个包条目，`validate.sh` 全部通过
- **主项目清理**：删除 `pkg/` 下 7 个 `.tar.gz` 捆绑归档，`ezmk-cc/` 目录保留（内置工具源码参考）
- **`install.sh` 清理**：移除捆绑包拷贝逻辑（已预注册官方仓库，`pkg install` 自动从仓库拉取）

---

## 0.9.2 (2026-07-13) — 文档多语言

`docs/` 和 `tutorial/` 拆分为 `en/` + `zh/` 双语目录，补齐英文翻译。

### 变更
- **目录重组**：`docs/` → `docs/en/` + `docs/zh/`，`tutorial/` → `tutorial/en/` + `tutorial/zh/`
- **英文翻译补齐**：`cli.md`, `pkg.md`, `repo.md`, `utils.md`, `config_file.md`, `cache.md`, `safety.md` 全部提供英文版
- **术语表** (`glossary.md`)：中英双语对照，随新功能扩展更新
- **CI 文件对应检查**：确保 `docs/en/` ↔ `docs/zh/` 一一对应

---

## 0.9.1 (2026-07-12) — 默认仓库创建

创建官方默认仓库，建立包生态基础设施。

### 新增
- **官方默认仓库** (`ezmk-repo`)：GitHub 托管，Gitee 镜像，符合 `docs/repo.md` 结构
- **预注册策略**：`install.sh` 安装时自动将官方仓库注册到用户作用域，用户装完即可按名装包
- **初始示例包**：`hello-lib` (static) + `example-utils` (utils)，含完整源工程
- **打包流程**：`pack.sh` (打包 + SHA-256) + `validate.sh` (校验)，CI 可复现
- **贡献流程文档**：`CONTRIBUTING.md` + `CONTRIBUTING_ZH.md`

---

## 0.9.0 (2026-07-10) — 准备发布正式版

首个面向用户的正式版准备，聚焦"能装上、能看懂、能上手"。

### 新增
- **一键安装脚本** (`install.sh`)：`curl -fsSL <url> | bash` 一键安装，支持 Linux/macOS/MSYS2，幂等可重入，失败即清理
- **文档整理**：`docs/cli.md` 完整 CLI 参考，`docs/safety.md` 安全性集中化文档
- **README 双语互链**：`README.md` (EN) ↔ `README_ZH.md` (ZH)
- **上手教程** (`tutorial/`)：从零创建项目 → 添加依赖 → 构建运行的分步教程

---

## 0.2.6 (2026-07-11) — 翻译补全与命令行改进

可用性收尾版本，无新增构建/包管理能力，聚焦 i18n 系统性修复与命令行打磨。

### Bug 修复
- **根除 `{???}` 显示 bug**：`ezmk help` / `pkg list` / `repo list` 等命令输出的 `{???}` 占位符消失。根因是 `src/i18n.cpp` 手写的 `key_name()` switch 漏登记了 0.2.3~0.2.5 新增的约 50 个 `I18nKey` 枚举值（枚举 / switch / JSON 三处数据源手动同步时漏了中间一处），而非 JSON 缺翻译
- **POSIX `run_command()` stderr 捕获修复**：用花括号组 `{ cmd ; } 1>out 2>err` 包裹重定向，确保被调命令自身的 fd 重定向（如 `>&2`）不污染 stdout/stderr 捕获（修复 Linux 上暴露的 2 个既有 `test_util` 失败）

### 新增
- **i18n 单一数据源（X-macro）**：新增 `include/ezmk/i18n-keys.def`，`I18nKey` 枚举与 `key_name()` 映射均由它生成，从结构上杜绝三处失配。新增键 = `.def` 加一行 + 两份 JSON 各加一条
- **开发期缺失键审计**：`i18n::init()` 末尾的 `audit_missing_keys()`（仅 `NDEBUG` 未定义时启用），对枚举有键但 JSON 缺翻译的情况逐一告警一次
- **命令简写**：顶层别名在 `cli::parse()` 分发前展开 —— `pn/pb/pr/pc/pw`（project）、`ki/kr/ks/kn/kl/ku`（pkg）、`ra/rr/rl/ru/ri`（repo）、`u/h/v`（utils/help/version）。仅在命令位生效，不进 zsh 补全，仅在帮助页展示
- **全局 `--color=<mode>`**：`always`/`enable`、`auto`/`default`、`never`/`disable`（大小写不敏感）。显式 `always`/`never` 覆盖 `NO_COLOR`，仅 `auto` 尊重之（对齐 git/ls）；`always` 亦尝试开启 Windows VT100

### 变更
- **帮助正文全本地化**：`print_usage()` 每条命令/flag 的说明文字改走 i18n（约 30 个 `help_*` 键），命令用法串保持字面
- **参数校验报错本地化**：`src/cli.cpp` 各 `parse_*_args()` 的硬编码英文 `util::fatal` 替换为 i18n 键（`cli_arg_required` / `cli_too_many_args` / `cli_unknown_subcommand` 等 + `arg_*` 名词键）
- **`repo list` 专属键**：新增 `repo_list_title` / `repo_list_none`，不再复用语义为"已安装包"的 `pkg_list_*`
- **代码卫生**：确认 `src/pkg.cpp` 全局安装确认处注释为正常 `// Safety:`

### 测试
- 测试套件：**476 个测试用例，2180 个断言全部通过**（Windows UCRT64 g++ + Linux Arch g++）
- 新增回归防线：遍历全部 `I18nKey` 枚举，断言 `get(key)` 不以 `{` 开头（直接卡住 `{???}` 类 bug）
- 新增 `[alias]`（26 断言）与 `[color]`（16 断言）用例组

---

## 0.2.5 (2026-07-09) — 生态与安全

### 新增
- **zsh 命令补全**：静态补全脚本 `completions/_ezmk`，覆盖全部命令、子命令与 flag
- **Utils 细粒度权限管理**：`[utils.permissions]` read/write/run 白名单，脚本越权访问被拒；未声明权限的旧包行为不变 + deprecation warning（向后兼容）
- **`ezmk repo info`**：显示仓库名称、作用域、URL、类型、分支、更新时间、缓存路径与包版本列表
- **跨仓库版本选择**：同名包在多个仓库中出现时，按语义化版本比较选取最新
- **仓库本地校验增强**：`index.toml` 中 file 存在性检查与 sha256 格式校验
- **`--auto-update`**：`pkg install` / `search` 前自动 `git pull` 已注册仓库

### 测试
- 测试套件：**测试全部通过**（Windows + Linux）

---

## 0.2.4 (2026-07-08) — 健壮性与完善

### Bug 修复
- **版本比较逻辑统一**：新增 `util::compare_version()`（`src/version.cpp`），替换 `pkg.cpp` 的字符串比较和 `repo.cpp` 的内联数值比较，正确处理 `1.10.0` vs `9.0.0` 等边界
- **Shell 注入风险修复**：`build.cpp` 全部 4 个链接命令构建器 + `cache.cpp` 全部 2 个编译命令构建器，所有路径和标志统一使用 `util::escape_shell_arg()`
- **`/tmp` 硬编码修复**：`run_command()` 中的临时文件改用 `$TMPDIR` 环境变量 + 动态路径拼接，移除硬编码魔数偏移

### 代码质量
- **`build_project()` 重构**：530 行函数拆分为 `BuildState` 结构体 + `prepare_build_state()` + `compile_phase()` + `link_phase()` + `run_hook()` 五个模块，主函数降至 ~20 行编排逻辑
- **CLI 标志解析去重**：`parse_build_flag()` lambda 统一 `build`/`run`/`watch` 三个命令的 `--disable-cache`/`--verbose`/`-j`/`--profile` 解析，减少 ~70 行重复代码
- **帮助文本 i18n**：章节标题全部使用 I18nKey 枚举，支持中英文切换

### 功能补全
- **C23 语言标准支持**：`config.cpp` 语言版本映射已包含 C23（`-std=c23`）
- **`pkg update --all`**：批量更新全部已安装包，自动遍历 → 版本比较 → 安装，输出 `N updated, M up-to-date, K failed` 摘要
- **扩展 GCC→MSVC 标志映射**：新增 17 个标志（`-fno-rtti`→`/GR-`、`-fno-exceptions`→`/EHs-c-`、`-ffast-math`→`/fp:fast`、`-fstack-protector`→`/GS` 等），总计 58 个映射

### 工程规范
- `License` 重命名为 `LICENSE`
- 历史计划文件 checkbox 全部标记为 `[x]`
- 补打 6 个缺失的 git tag（v0.1.6 ~ v0.2.3）

### 测试
- 测试套件：**411 个测试用例，409 通过**（2 个预存 i18n 失败）

---

## 0.2.3 (2026-07-04) — 开发者体验提升

### 新增
- **并行编译 `-j` / `--jobs`**：基于 `ThreadPool`（`include/ezmk/thread_pool.hpp`）的多线程编译，默认自动检测 CPU 核数
- **构建 Profile `--profile`**：`[compile.profile.<name>]` / `[link.profile.<name>]` 预定义配置段，Profile 标志追加到基础标志后
- **Build Hooks `[hooks]`**：`pre_build` / `post_build` / `on_failure` Lua 脚本，在构建生命周期各阶段自动执行
- **Watch 模式 `ezmk project watch`**：跨平台 `FileWatcher`（Windows IOCP / Linux inotify / macOS kqueue），300ms 防抖，配置变更触发全量重建
- **`ezmk pkg list`**：列出全部已安装包（含版本、类型、工具列表）
- **`ezmk pkg update`**：从注册仓库更新指定包到最新版本

### 修复
- `list_sources()` 不再仅扫描 `src/`，跟随 `src_dirs` 配置
- `ezmk-cc` 的 `cc.lua` 不再硬编码 `g++`，改为使用检测到的编译器
- 移除多处裸 `catch(...)`，改为具体异常处理

### 测试
- 测试套件：**333+ 用例，973+ 断言**

---

## 0.2.2 (2026-07-02) — 精细化编译控制

### 新增
- **可选依赖 `[depends].want`**：缺失时 warn + 自动定义 `EZMK_LIB_MISS_<NAME>` 宏，不阻断构建。`lib` 中的硬性依赖仍然缺失即 fatal
- **语义化宏定义 `[compile.macros]`**：独立 TOML 子节管理预处理器宏。支持字符串/整数/布尔值类型，布尔 `false` 自动跳过
- **标准预定义宏 `compile.ezmk_macros`**：默认自动注入 `EZMK` / `EZMK_VERSION` / `EZMK_PROJECT_NAME` / `EZMK_PROJECT_VERSION` / `EZMK_PROJECT_TYPE` / `EZMK_LANG` 六个标准宏，用户可在 `[compile.macros]` 中覆盖
- **多源目录 `compile.src_dirs`**：支持 `["src", "lib", "vendor"]` 等多目录源文件扫描。文件名去重（同文件跨目录 warn），`main.cpp` 跨目录查找，默认 `["src"]` 向后兼容
- **4 个新 API** (`build.hpp`)：`macros_to_flags()`, `generate_ezmk_macros()`, `want_to_macro_name()`, `collect_sources()`

### 变更
- **`include/ezmk/config.hpp`**：`CompileSection` 新增 `src_dirs` / `macros` / `ezmk_macros`；`DependsSection` 新增 `want`
- **`src/config.cpp`**：解析四个新字段；宏名合法性校验；布尔/整数/字符串值类型处理
- **`src/build.cpp`**：有效标志合并（ezmk_macros → flags → macros → want）；多目录源文件收集；可选依赖包扫描
- **`src/pkg.cpp`**：`install()` / `resolve_dependency_order()` / `compile_package()` / `info()` 中 want 依赖处理
- **`src/cache.cpp`**：缓存签名包含 `msvc_flags` + `std_flag` + `extra_includes`；补全 `check_cache` 重载链

### 修复
- GCC 编译命令优先使用运行时检测的编译器（`detected_compiler`），而非硬编码 `"g++"`
- 缓存签名修复：全局签名与逐文件签名一致（修复有依赖包时缓存永久全量重编译）
- `collect_sources` 去重改用 `filename()`（含扩展名），避免 `util.cpp` 和 `util.c` 误判为重复
- 合并 `.ezmk/pkg/` 双重扫描为单次遍历

### 测试
- 测试套件：**333 个测试用例, 973 个断言全部通过**（+71 用例, +175 断言）

---

## 0.2.1 (2026-06-30) — MSVC 支持

### 新增
- **`Toolchain` 抽象层**（`include/ezmk/toolchain.hpp` + `src/toolchain.cpp`）：`CompilerFamily::Gcc/Clang/Msvc` 枚举，自动检测可用工具链
- **GCC→MSVC 标志翻译层**：`translate_compile_flags()` / `translate_link_flags()`，覆盖常用标志（`-Wall`→`/W4`、`-O2`→`/O2`、`-g`→`/Zi` 等）
- **MSVC 依赖解析**：`parse_show_includes()` 解析 `/showIncludes` 输出替代 `-MMD`
- **`cl.exe` / `link.exe` / `lib.exe`** 完整编译/链接/归档流程
- **`vcvars64.bat` 环境自动加载**：捕获环境变量 map，一次加载全流程复用
- **`ezmk.toml` 扩展 `msvc_flags`**：MSVC 专用编译/链接标志，GCC 模式下被忽略

### 变更
- **`src/cache.cpp`**：MSVC 编译命令生成（`/utf-8`、`/MD` 默认标志）
- **`src/build.cpp`**：MSVC 链接命令构建器（EXE/DLL/LIB）；产物路径适配（`.obj` / `.lib` / `.exe`）
- **`include/ezmk/config.hpp`**：`CompileSection` / `LinkSection` 添加 `msvc_flags`

### 测试
- 测试套件：**262 个测试用例, 886 个断言全部通过**（+88 断言）

---

## 0.2.0 (2026-06-28) — Lua 工具链

### 新增
- **嵌入式 Lua 5.4.7**：静态链接进 `ezmk` 二进制（`include/vendor/lua/` + `src/vendor/lua/`，32 源文件）
- **`include/ezmk/lua_api.hpp`** + **`src/lua_api.cpp`**：22 个 C++ → Lua 绑定函数
- **ezmk Lua API**：
  - 项目信息（5）：`project_root`, `project_name`, `project_type`, `project_config`, `build_dir`
  - 编译选项（4）：`compile_flags`, `include_dirs`, `link_flags`, `link_dirs`
  - 文件系统（4）：`list_sources`, `file_exists`, `file_read`, `file_write`
  - 进程执行（2）：`run` → `{exit_code,stdout,stderr}`, `run_capture`
  - 日志输出（3）：`info`, `warn`, `error`
  - 路径工具（3）：`pkg_dir`, `temp_dir`, `cache_dir`
  - JSON（2）：`json_encode`, `json_decode`（基于 nlohmann/json，含 Lua table ↔ JSON 双向转换）
- **Sandbox 安全模型**：每次调用独立环境表（脚本间零污染）、`io`/`os` 库编译期移除、`file_write` 拒绝项目根目录外写入
- **`find_utils_script()`**（`util.cpp`）：按项目 → 用户 → 全局 → 开发作用域查找 Lua 工具脚本
- **内置工具包 `pkg/ezmk-cc/`**：`ezmk utils cc` 生成 clangd 兼容的 `compile_commands.json`
- **`test/test_lua.cpp`**：61 个测试用例、212 个断言

### 变更
- **`main.cpp`**：`Command::Utils` 从占位实现改为完整 Lua 脚本执行；进程启动/退出时 `lua::init()`/`lua::shutdown()`
- **`src/vendor/lua/linit.c`**：移除 `io` 和 `os` 库注册（安全沙箱）
- **`build.sh`**：Lua 源文件加入编译；新增 `-DLUA_COMPAT_5_3` 和 `-I include/vendor/lua/`
- **`src/config.cpp`**：`type` 字段校验（`executable`/`static`/`shared`/`utils`）
- **`src/pkg.cpp`**：`validate_pkg()` 对 `type = "utils"` 包放宽 `include/`/`src/` 检查；无 `src/` 的 utils 包跳过编译
- **i18n**：新增 5 个 Lua 相关 I18nKey（`lua_init_failed`, `lua_error`, `lua_api_type_error`, `lua_api_arg_count`, `utils_not_found`）

### 测试
- 测试套件：**262 个测试用例, 798 个断言全部通过**（+61 用例, +212 断言）

---

## 0.1.8 (2026-06-24) — 跨平台支持与编译器探测

### 新增
- **`detect_compiler()`**（`src/build.cpp`）：多级编译器自动探测（`$CXX`/`$CC` → 平台候选列表 → 安装指引）
- **平台宏完善**（`util.hpp`）：`EZMK_MACOS` / `EZMK_LINUX` / `EZMK_WIN` 三平台互斥宏
- **`EZMK_OBJ_SUFFIX` 修正**：MinGW 上从 `.obj` 改为 `.o`（MinGW g++ 实际产出）
- Apple Clang 检测提示（macOS 上 `g++` 可能是 clang 别名）

### 变更
- **`build.cpp`**：`find_compiler()` 重构为调用 `detect_compiler()`；编译器验证逻辑简化
- **`config.hpp`**：`LanguageInfo` 新增 `detected_compiler` 字段
- **`build.sh`**：macOS 平台 `-static` 处理、`$CXX`/`$CC` 环境变量支持
- **`test/test_build.cpp`**：21 个编译器探测测试用例

---

## 0.1.7 (2026-06-22) — 基本国际化（i18n）

### 新增
- **i18n 模块** (`include/ezmk/i18n.hpp`, `src/i18n.cpp`)：编译期 JSON 嵌入 + I18nKey 枚举方案
- **85 个 I18nKey**，覆盖 build / cache / pkg / repo / project / run / editor / general 全部模块
- **locale/en.json** + **locale/zh.json**：英文和中文资源文件，占位符使用 `{key}` 格式
- **`scripts/embed-locale.py`**：将 `locale/*.json` 编译期嵌入二进制（零外部文件依赖）
- **`include/ezmk/version.hpp`**：由 `build.sh` 自动生成版本号头文件
- **`test/test_i18n.cpp`**：19 个测试用例覆盖 key 一致性 / fmt 替换 / 语言检测 / fallback 行为

### 变更
- **日志系统** (`util.hpp` / `util.cpp`)：新增 `info/warn/error/fatal(I18nKey, args)` 重载，翻译后再着色输出
- **main.cpp**：启动时调用 `i18n::init()` 自动检测语言；`version` 输出使用 i18n
- **build.cpp**：15 处字符串迁移（building / compiling / linking / build_success 等）
- **cache.cpp**：11 处字符串迁移（cache_hit / cache_miss / compilation_failed 等）
- **pkg.cpp**：31 处字符串迁移（installing / downloading / verifying / sha256 等）
- **repo.cpp**：10 处字符串迁移（cloning / pulling / repo_added 等）
- **project.cpp**：6 处字符串迁移（creating_project / init_git 等）
- **util.cpp**：7 处迁移（I18nKey 日志重载 + no_editor / opening_editor / editor_error）
- **build.sh**：编译前自动运行 `embed-locale.py`，生成 `version.hpp`，支持 `EZMK_VERSION` 环境变量
- **test_main.cpp**：全局 `i18n::init("en")` 初始化，测试输出使用英文

### 语言检测
- 优先级：`EZMK_LANG` 环境变量 > 系统语言 (Windows `GetUserDefaultLocaleName` / Linux `$LANG`) > 默认 `en`
- 支持 `zh-CN` → `zh`、`en-US` → `en` 自动规范化
- 运行时 `locale/<lang>.json` 文件 > 嵌入式数据 > 硬编码英文 fallback

### 测试
- 测试套件：**192 个测试用例, 573 个断言全部通过**
- i18n 专项测试：19 个 TEST_CASE, 118 个断言

---

## 0.1.6 (2026-06-20) — 测试基础设施与集成测试

建立单元测试与端到端集成测试体系，为后续所有版本提供回归防线。

### 新增
- **Catch2 v3 单头集成**：`include/vendor/catch2.hpp`（header-only，无需额外编译）+ `test/test_main.cpp` 入口
- **`build.sh test` 目标**：编译测试二进制（排除含自有 `main()` 的 `src/main.cpp`），`test -v` 编译并运行
- **模块单元测试**：`test/test_config.cpp`、`test/test_crypto.cpp`（SHA-256 NIST 向量）、`test/test_util.cpp`、`test/test_cache.cpp`、`test/test_cli.cpp`、`test/test_build.cpp`、`test/test_project.cpp`、`test/test_pkg.cpp`、`test/test_repo.cpp` 覆盖各模块核心路径
- **端到端集成测试**（`test/test_integration.cpp`）：项目生命周期（new/build/run/clean 各类型）、缓存正确性（命中/失效/损坏重建）、包生命周期（安装/校验/依赖链/钩子）、仓库生命周期（add/update/remove/scope 隔离）、CLI 集成

### 注意事项
- 测试独立于外部状态：文件系统测试用 `temp_directory_path()` + RAII 清理，不依赖特定项目结构
- 编译器/git 相关测试先查工具可用性，不可用时 `SKIP`
- 网络相关测试用本地文件/mock 绕过（URL 下载用本地 HTTP server、git 用临时 `git init` 仓库）
