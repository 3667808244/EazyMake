# EazyMake 1.5.6 执行计划

> **状态：✅ 已发布（2026-12-22；tag `v1.5.6`；Release run `51037409806`；prep CI run `51034882312` 全绿；全量 1282/8807 / 8 跳过 / 0 失败）** —— 详细设计见 [plans/1.5.x/1.5.6.md](plans/1.5.x/1.5.6.md)；系列索引见 [plans/1.5.x/README.md](plans/1.5.x/README.md)。
>
> **基线**：1.5.5 全量 test-all **1277 用例 / 8489 断言 / 8 跳过 / 0 失败**（2026-12-21，tag `v1.5.5`，CI run `50696651866` 全绿）；本版不得低于该基线。
>
> **范围**：只调整 CLI 帮助的分层呈现与入口：默认根帮助短版、5 个静态命令组的 `ezmk <组> help`、`ezmk help --all` 完整参考，以及相关错误提示、i18n、文档、补全与测试；不新增/删除命令、别名或运行选项，不改变命令执行语义，不新增依赖。
>
> **已确认口径**：完整参考是 `ezmk help --all`；组帮助标准写法是 `ezmk <组> help`（`--help`/`-h` 可等价，但提示只宣传 `help` 子命令）；`ezmk help` 的其他非 `--all` 尾参改为报错并指路。

## 1 目标

| # | 目标 |
|---|------|
| H-01 | 默认根帮助只留 6 个常用命令、全局命令（`help`/`version`）、5 个命令组短索引与提示、4 个全局选项 |
| H-02 | `project` / `pkg` / `repo` / `workspace` / `config` 五组均支持 `ezmk <组> help`，列出本组全部子命令和适用选项 |
| H-03 | 根帮助与缺子命令错误明确提示用 `ezmk <组> help`（例 `ezmk project help`） |
| H-04 | `ezmk help --all` 保留旧帮助全部 35 条命令、选项/作用域和语法/手册指引 |
| H-05 | 既有命令、快捷别名、全局选项与执行语义不变；支持语言选择；不扩大到逐子命令 `--help` |
| H-06 | i18n（en/zh/zh-TW）、docs en/zh、README/README_ZH、man、zsh 补全及检查同步 |
| H-07 | 新增帮助结构/解析测试；全量零失败，不低于 1.5.5 基线，CI 全绿 |

## 2 执行阶段

### 阶段一：帮助模型与默认根帮助（P0）
- [x] `include/ezmk/cli.hpp` / `src/cli.cpp` 增加帮助目标与 `CliArgs` 字段；保留 `print_usage()`，新增完整/组帮助输出入口
- [x] 解析 `ezmk help --all`、五组 `ezmk <组> help`（含等价 `--help`/`-h`）；其他 help 尾参报错；不改真实命令解析
- [x] 根短版与组页复用现有帮助 i18n 条目与渲染方式；默认根帮助只留常用/全局命令、组索引和提示、4 个全局选项；去掉 full form 子行与进阶命令/非全局选项列表
- [x] 根帮助解析/输出测试；`bash build.sh` + `bash build.sh test`

### 阶段二：五组帮助与错误提示（P0）
- [x] `ezmk project help`：11 个 project 子命令、6 个日常简称关系、build/test/watch 等适用选项
- [x] `ezmk pkg help`（6 子命令 + scope）、`ezmk repo help`（5 子命令 + scope）、`ezmk workspace help`（6 子命令 + 成员/并行/-w 说明）、`ezmk config help`（3 子命令 + 组选项）
- [x] 无子命令时仍非 0，但提示 `ezmk <组> help`；`ezmk help --all` 包含全部旧帮助信息与五组入口
- [x] 五组 × 语言 × 别名 × 错误路径的结构性测试

### 阶段三：i18n、文档与防漂移（P1）
- [x] `include/ezmk/i18n_keys.def` 与 `locale/en.json`、`locale/zh.json`、`locale/zh-TW.json` 同步新增标题/组摘要/提示；无缺键/占位符
- [x] `docs/en/cli.md`、`docs/zh/cli.md`、`README.md`、`README_ZH.md` 更新帮助入口矩阵、短根帮助/组页/--all 示例
- [x] `man/ezmk.1`、`res/ezmk.zsh`、`scripts/check_man_sync.py` 按需同步；i18n / man-sync / config-docs / docs-sync 检查通过

### 阶段四：全量回归与收口（P0）
- [x] 单元与全量测试零失败，不低于 1.5.5 基线；每项新行为有正向与负向测试
- [x] CHANGES 1.5.6 汇入；design / plan / 系列 / 总索引勾选与状态回填；push 后 CI 全绿再收口

### 阶段五：发布（P0）

- [x] `build.sh` fallback → 1.5.6；`ezmk version` → 1.5.6
- [x] CHANGES 1.5.6 聚合条目 + 发布说明
- [x] 提交 release: 1.5.6 并 push；CI 绿
- [x] tag v1.5.6 + GitHub Release（核对资产/man/digest/`ezmk version`）
- [x] Homebrew / winget / pacman / install 脚本更新与冒烟
- [x] 状态回填（plan / 系列 README / plans README / CHANGES）

## 3 兼容性与边界

- 根默认帮助变短属于展示变化：旧完整内容在组 help 与 `ezmk help --all`；不删除命令、简写、选项或配置。
- 新增 `<组> help` 与 `<组> --help/-h` 是纯增量；`ezmk help <非 --all>` 过去被忽略并 exit 0，现改为非 0 用法错误并指路。
- 公共 API 只增不减，保留 `print_usage()`；不触碰 `src/vendor/`；不新增依赖；不改配置/lockfile 格式。
- 组内选项按现有解析器/文档的适用范围陈列；不要用文案声称某选项对所有组内命令都有效。
- 范围外：逐子命令 `--help`、终端宽度自适应、新命令/参数、任何行为重写。
- 已获用户确认并完成；全量结果与状态回填见上。
