# EazyMake 1.5.1 执行计划

> **状态：✅ 已发布（2026-11-28；tag `v1.5.1`；Release run `46131040227`；全量 **1246 / 7972 / 8 跳过 / 0 失败**）** —— 详细设计见 [plans/1.5.x/1.5.1.md](plans/1.5.x/1.5.1.md)；系列索引见 [plans/1.5.x/README.md](plans/1.5.x/README.md)。1.5.0 已发布（tag v1.5.0；全量 1243/7928；CI 43726885839 绿），本计划是 1.5.x 补丁线第一版。
>
> **回归基线**：1.5.0 全量 test-all（EZMK_TEST_OFFLINE=1）**1243 / 7928 / 8 跳过 / 0 失败**；本版不得低于该基线。
>
> **范围**：`[link].targets` 重命名（旧键兼容）+ CI 模式（`EZMK_CI_MODE` / `[settings].ci_mode` / JSONL）+ `--ci` 盘点弃用。**不新增 `--ci-mode` 参数**；不新增其他功能、不改公共 API。

## 1 背景

1.5.0 的链接键是单数 `system_target`（内部 `system_targets`），与复数键不一致；CI 场景也缺少统一的非交互/机器可读模式。1.5.1 用“新键 + 旧键兼容”和“off/normal/jsonl”完成这两项发布工程收口，为 1.5.2 信任等级提供 CI 语义。

## 2 执行阶段

### 阶段一：link targets（P0）

- [x] `targets` 解析 + `system_target` 兼容/warn/优先级
- [x] 内部字段、build/export/import、模板、示例同步
- [x] docs/man/2.0.0 REMOVALS 登记
- [x] 单测：新旧键、双键、默认空、export/import

### 阶段二：CI 模式核心（P0）

- [x] CiMode 枚举 + env/config 解析 + 优先级（现有 `--ci`（若有）> env > config > off）
- [x] 盘点 `--ci`（当前 main 无此参数）；未新增 `--ci-mode`
- [x] normal 行为：隐式 confirm 拒绝、显式 -y 可用、无编辑器、无颜色
- [x] 单测：大小写、getenv nullptr、空串、非法值；JSONL 集成测试

### 阶段三：JSONL（P0）

- [x] 统一日志出口，沿用 stderr，字段稳定（level/message）
- [x] 线程安全整行输出；无 ANSI；换行/引号转义
- [x] 单测/集成：逐行 JSON 可解析、字段、无 ANSI

### 阶段四：文档与回归（P0）

- [x] docs/{en,zh} + man + skills 同步（无新增 CLI 参数）
- [x] check_i18n / check_man_sync / check_config_docs
- [x] 全量 test-all 零失败（1246/7972 / 8 跳过 / 0 失败）
- [x] CHANGES 1.5.1 条目

### 阶段五：发布（P0）

- [x] `build.sh` fallback → 1.5.1；构建重新生成 version.hpp（`ezmk version` → 1.5.1）
- [x] CHANGES 1.5.1 聚合条目 + 发布说明
- [x] 提交 release: 1.5.1 并 push；CI 绿
- [x] tag v1.5.1 + GitHub Release（核对资产/man/digest/`ezmk version`）
- [x] Homebrew / winget / pacman / install 脚本更新与冒烟
- [x] 状态回填（plan / 系列 README / plans README / CHANGES）

## 3 发布门槛

1. 1.5.0 旧配置（`system_target`）零改动可用；新键与旧键均有用例；
2. CI 模式默认 `off` 不改变现有行为；`normal/jsonl` 有完整测试；
3. 全量 test-all 零失败，不低于 1243/7928；CI 在最后一次 push 上绿色；
4. 公共 API 无破坏性变更；`--ci` 仅弃用不硬删；
5. 发布资产/三渠道与 install 脚本核对完成。

## 4 备注

- `--ci` 以执行时代码为准：1.5.0 发布版未检索到该参数；先盘点目标分支/子命令，存在则 warning + 映射 normal，不存在则 CI 模式只由 `EZMK_CI_MODE` / `[settings].ci_mode` 控制，不新增 CLI 参数。
- 1.5.2（信任等级）与 1.5.3（glob）在各自计划中执行；本文件只覆盖 1.5.1。
