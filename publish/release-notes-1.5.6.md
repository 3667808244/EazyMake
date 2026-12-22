# EazyMake 1.5.6 — 精简根帮助与命令组 help 入口

1.5.6 调整 CLI 帮助的分层呈现：默认根帮助变为快速入口，进阶命令通过五个命令组的 help 下钻，完整旧参考仍保留在 `ezmk help --all`。本版不新增或删除业务命令、别名或运行选项，不改变命令执行语义。

### 新增

- **默认根帮助精简**：`ezmk` / `ezmk help` / `-h` / `--help` / `h` 只展示常用命令（build/run/clean/watch/install/test）、全局命令（help/version）、5 个命令组短索引及提示，以及 4 个全局选项（`--config <file>`、`--no-config`、`--lang <tag>`、`--color=<mode>`）。
- **命令组帮助**：`project` / `pkg` / `repo` / `workspace` / `config` 支持 `ezmk <组> help`（`--help` / `-h` 等价）；例如 `ezmk project help` 列出项目组的全部子命令、用法与适用选项。缺子命令的错误提示改为指向该组 help。
- **完整参考**：`ezmk help --all` 保留原全部 35 条命令、选项/作用域说明、选项语法与手册指引，并补充五组 help 入口；`ezmk help` 的其他尾参改为明确报错（非 0）并指路。
- **API / i18n 增量**：新增 `HelpTopic`、`print_usage_all()`、`print_group_usage(HelpTopic)`；既有 `print_usage()` 签名不变。新增 19 个帮助文案键并同步 en / zh / zh-TW（共 472 键）。

### 兼容性

- 既有命令、快捷别名、参数解析、配置和缓存格式均无变化；公共 API 只增不减。
- 默认根帮助不再展开进阶子命令和命令专属选项：用 `ezmk <组> help` 或 `ezmk help --all` 查看完整信息。
- 以前被静默忽略的 `ezmk help` 非法尾参现在返回非 0 并提示正确入口。

### 验证

- 本地单元构建：**1145 用例 / 1141 通过 / 4 跳过；7906 条断言通过**。全量离线 test-all（Windows，UTF-8 控制台）：**1282 用例 / 1274 通过 / 8 跳过 / 0 失败；8807 条断言全部通过**（基线 1.5.5：1277 / 8489，8 跳过）。
- CI run `50936841855`、`50938924691`：Ubuntu（g++）test-all、Windows（MSYS2 g++）test、man pages、zsh completions 四个 job 全部 success。
- `check_i18n.py`（472 键）、`check_man_sync.py`、`check_config_docs.py`、`check_docs_sync.sh` 均通过。

### 已知限制

- 本版提供组级帮助，不提供每个子命令后面的 `--help`。
- 不按终端宽度自动换行；根帮助以固定文本精简呈现。

**安装**：install.sh（Linux/macOS）、install.ps1（Windows）、`winget install EazyMake.EazyMake`、`brew install 3667808244/eazymake/ezmk`、`publish/arch/PKGBUILD`（Arch/MSYS2）。

**完整变更**：见 CHANGES.md 的 1.5.6 节；设计与执行计划见 plans/1.5.x/1.5.6.md。
