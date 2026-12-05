# EazyMake 1.5.3 执行计划

> **状态：✅ 已发布（2026-12-05；tag `v1.5.3`；Release run `47517011191`；全量 **1256 / 8052 / 8 跳过 / 0 失败**）** —— 详细设计见 [plans/1.5.x/1.5.3.md](plans/1.5.x/1.5.3.md)；系列索引见 [plans/1.5.x/README.md](plans/1.5.x/README.md)。1.5.2 已发布（tag v1.5.2；全量 1252/8027）。
>
> **回归基线**：1.5.2 全量 test-all（EZMK_TEST_OFFLINE=1）**1252 / 8027 / 8 跳过 / 0 失败**；本版不得低于该基线。
>
> **范围**：`src_dirs` / `include_dirs` / `[test].dirs` 的受控 glob、展开语义、pack/export/compile_commands/缓存签名；保持 `/**` 旧语法。**公共 API 无破坏性变更**。

## 1 背景

1.5.2 的源目录仍是“目录 + `/**`”两种形态；无法表达 `src/**/*.cpp`、`lib/*/src`。1.5.3 增加受控 glob 子集，字面目录完全保持旧行为。

## 2 执行阶段

### 阶段一：glob 引擎（P0）

- [x] 语法 `*` / `?` / `**` / `[]` / 转义 / 配置期校验
- [x] 展开器：根、剪枝（hidden/build/目录符号链接）、去重、排序、100k 上限
- [x] 单测：语法/转义/匹配/剪枝/包含目录

### 阶段二：src_dirs / include_dirs / test.dirs（P0）

- [x] 字面 / 旧 `/**` / glob 三分支；目录 vs 文件语义
- [x] include 文件匹配告警；缺失策略
- [x] 缓存签名纳入展开后的 include 集合
- [x] 单测：混合配置、空匹配、重复、非目录 include

### 阶段三：子系统对齐（P0）

- [x] pack 对 glob 复制展开后的源文件集合
- [x] export 显式文件列表 + 展开 include；import 不需要改
- [x] compile_commands / workspace 复用同一展开；@link 保持现状
- [x] 集成：glob 项目 build/run + export 单测

### 阶段四：文档与回归（P0）

- [x] docs/{en,zh} project_config、man/ezmk.toml.5、CHANGES 1.5.3
- [x] check_i18n / check_man_sync / check_config_docs + groff
- [x] 全量 test-all 零失败（1256/8052 / 8 跳过 / 0 失败）

### 阶段五：发布（P0）

- [x] `build.sh` fallback → 1.5.3；`ezmk version` → 1.5.3
- [x] CHANGES 1.5.3 聚合条目 + 发布说明
- [x] 提交 release: 1.5.3 并 push；CI 绿
- [x] tag v1.5.3 + GitHub Release（核对资产/man/digest/`ezmk version`）
- [x] Homebrew / winget / pacman / install 脚本更新与冒烟
- [x] 状态回填（plan / 系列 README / plans README / CHANGES）

## 3 发布门槛

1. 旧配置（字面目录、`/**`、`src_dirs = []` 报错、`include_dirs = []` 回落）零改动可用；
2. glob 展开确定、可排序/去重；非法模式在配置期报错；
3. 全量 test-all 零失败，不低于 1252/8027；CI 绿；
4. 公共 API 无破坏性变更；pack/export/compile_commands/缓存对齐；
5. 文档/man/i18n 同步。

## 4 备注

- 本版不改变默认 `src_dirs = ["src"]` 的 flat 语义；2.0.0 的默认递归化（D-10）另行处理。
- 1.5.4 审计在 1.5.3 收口后执行；1.5.5 config 命令组依赖 1.5.4。
