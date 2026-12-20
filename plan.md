# EazyMake 1.5.5 执行计划

> **状态：✅ 已发布（2026-12-21；tag `v1.5.5`；Release run `50695449233`；prep CI run `50694504294` 全绿；全量 1277/8489 / 8 跳过 / 0 失败）** —— 详细设计见 [plans/1.5.x/1.5.5.md](plans/1.5.x/1.5.5.md)；系列索引见 [plans/1.5.x/README.md](plans/1.5.x/README.md)。
>
> **基线**：1.5.4 全量 test-all **1264 用例 / 8087 断言 / 8 跳过 / 0 失败**（2026-12-19，CI run `50406162362` 全绿）；本版不得低于该基线。
>
> **范围**：新增 `ezmk config show / edit / reset`，只操作用户级/全局级 `config.toml`；不操作项目 `ezmk.toml`，不改安装钩子的 editor 行为，不新增依赖。

## 1 目标

| # | 目标 |
|---|------|
| C-01 | `config show` 输出内置 < 全局 < 用户的规范有效合并 TOML，支持 `--user`/`--global` |
| C-02 | `config edit` 按优先级解析编辑器并打开目标 config.toml；缺失时创建模板；CI 下不启动编辑器 |
| C-03 | `config reset` 先带 UTC 时间戳备份再删除；用户级重建默认模板，全局级只删除 |
| C-04 | editor 优先级：`--editor` > `$EZMK_EDITOR` > Linux `$VISUAL` > Linux `$EDITOR` > `[settings].editor` > 平台候选 |
| C-05 | `--editor` 是单个命令名/路径，不拆参数；含空白的非真实路径拒绝；Windows 识别 .exe/.cmd/.bat |
| C-06 | 测试、文档、man、i18n、zsh 完成；全量零回归，安装钩子行为不变 |

## 2 执行阶段

### 阶段一：命令骨架、作用域与路径（P0）

- [x] `include/ezmk/cli.hpp` 增加 `ConfigShow/Edit/Reset` 与选项；`src/cli.cpp` 增加 config 子命令解析及帮助
- [x] 落实 `--user`/`--global` 互斥与默认、错放 `--editor`/`--no_backup`、未知子命令/参数报错；`--config`/`--no-config` 与 config 组同时出现明确报错
- [x] `src/main.cpp` 完成分派；config 命令不读项目 `ezmk.toml`
- [x] `include/ezmk/config.hpp`/`src/config.cpp` 暴露用户/全局 config.toml 公共路径函数，沿用 EZMK_USER_CONFIG_DIR / EZMK_GLOBAL_CONFIG_DIR / XDG 规则
- [x] 模板写入任意路径的 helper（父目录、0600、已存在不覆盖）；用户模板沿用 1.5.0-dev.11 全注释模板
- [x] CLI 解析与路径/模板单元测试；`bash build.sh` + `bash build.sh test`

### 阶段二：`config show`（P0）

- [x] 合并 内置 < 全局 < 用户；`--global` 不叠用户层；不应用项目 `ezmk.toml`、CLI、环境覆盖
- [x] 稳定顺序输出所有 `[settings]`/`[base_dir]` 有效值（含默认）；纯 TOML stdout，无注释、正确转义、无 ANSI/JSONL 包装
- [x] 缺文件该层视为空；输出可被 TOML 解析器读回
- [x] 测试空配置默认、global+user 覆盖、`--global`、parse-back、stdout 无 ANSI；构建与测试通过

### 阶段三：`config edit` 与编辑器解析（P0）

- [x] `include/ezmk/util.hpp`/`src/util.cpp` 新增 config 专用 editor 解析器，与安装钩子 `find_editor()` 分离；不改变安装钩子
- [x] 完整优先级与平台候选；Windows 不读 VISUAL/EDITOR，支持 .exe/.cmd/.bat 与 App Execution Alias；全不可用 fatal
- [x] `--editor` 单参数校验（不拆参数；含空白且非确实存在可执行路径拒绝；存在带空格路径可执行，禁止 shell 拼接）
- [x] edit 打开目标文件、缺失则模板、等进程退出并传播非零；不自动备份；CI（ci_mode != off）不解析 editor、不建文件、不启动进程，只输出 info（jsonl 为 JSONL）返回 0
- [x] editor 优先级/平台/拒绝矩阵单测；集成用临时 EZMK_USER_CONFIG_DIR/EZMK_GLOBAL_CONFIG_DIR + fake editor sentinel；CI no-op 测试；构建与测试通过

### 阶段四：`config reset`（P0）

- [x] 默认备份到同目录 `<file>.bak.<UTC YYYYmmdd-HHMMSS>`，同秒重名追加 -1/-2 不覆盖；备份失败 fatal 且不删原；`--no_backup` 跳过备份
- [x] 删除后用户级立即重建默认模板 0600；全局级仅删除并 info 提示
- [x] 缺失语义：用户级生成模板；全局级 info nothing to reset、0；`--no_backup` + 缺失不报错；不碰项目/包/缓存
- [x] 只读目录等权限失败有明确 fatal 与测试；备份内容/名称、no_backup、重建、全局只删等集成测试；构建与测试通过

### 阶段五：文档、i18n 与收口（P0）

- [x] 同步 `docs/en|zh/cli.md`、`user_config.md`、`faq.md`，新增 config show/edit/reset 说明与 editor 顺序
- [x] `man/ezmk.1`、`res/ezmk.zsh` completion 同步；`include/ezmk/i18n_keys.def` + locale/en.json + locale/zh.json 三向一致
- [x] `scripts/check_i18n.py`、`check_man_sync.py`、`check_config_docs.py`、`check_docs_sync.sh` 通过
- [x] CHANGES 1.5.5、计划与索引状态回填；全量 `bash build.sh test-all` 零失败且 ≥ 基线；CI run 50630019535 全绿（4 个 job 全部 success）

### 阶段六：发布（P0）

- [x] `build.sh` fallback → 1.5.5；`ezmk version` → 1.5.5
- [x] CHANGES 1.5.5 聚合条目 + 发布说明
- [x] 提交 release: 1.5.5 并 push；CI 绿（prep commit 448f31b；CI run 50694504294 全绿）
- [x] tag v1.5.5 + GitHub Release（Release run 50695449233 success；核对 7 资产 digest / man / `ezmk version` → 1.5.5）
- [x] Homebrew（tap 4ad5313）/ winget PR #512641 / pacman 包 235d5898 / install 脚本更新与冒烟
- [x] 状态回填（plan / 系列 README / plans README / CHANGES）

## 3 兼容性与边界

- 公共 API 仅增量新增；不破坏已有 CLI/配置/锁文件/缓存行为。
- config 组只操作标准用户/全局路径；不接受 `--config`/`--no-config`，不读取项目配置。
- 不修改 `src/vendor/`、`include/vendor/`；不新增依赖。
- 每个新行为必须有正向+负向测试；不得降低 1.5.4 基线。
