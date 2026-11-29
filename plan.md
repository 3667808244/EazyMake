# EazyMake 1.5.2 执行计划

> **状态：✅ 已发布（2026-11-29；tag `v1.5.2`；Release run `46255809681`；全量 **1252 / 8027 / 8 跳过 / 0 失败**）** —— 详细设计见 [plans/1.5.x/1.5.2.md](plans/1.5.x/1.5.2.md)；系列索引见 [plans/1.5.x/README.md](plans/1.5.x/README.md)。1.5.1 已发布（tag v1.5.1；全量 1246/7972）。
>
> **回归基线**：1.5.1 全量 test-all（EZMK_TEST_OFFLINE=1）**1246 / 7972 / 8 跳过 / 0 失败**；本版不得低于该基线。
>
> **范围**：仓库信任等级（`no / normal / full`，默认 `normal`）、`repo add --trust_level`、安装决策矩阵、`list.json` 迁移、`repo list/info/update`、文档/测试。**公共 API 无破坏性变更**。

## 1 背景

1.5.1 提供了 CI 模式（`off / normal / jsonl`），但包安装仍只有全局确认/`-y`。1.5.2 把“是否自动安装”变成仓库属性：官方/可信仓库可自动安装，第三方仓库逐包确认，CI 下按等级 fail-closed。

## 2 执行阶段

### 阶段一：数据模型与 CLI（P0）

- [x] `TrustLevel` 枚举 + 文本解析（大小写/非法值）
- [x] `RepoEntry.trust_level`；`list.json` 可选字段（缺失 normal）、旧 TOML 兼容
- [x] `repo add --trust_level`；`repo list/info` 展示；`repo update` 保留
- [x] 单测：缺字段、旧格式、等级读写、CLI 解析

### 阶段二：安装决策（P0）

- [x] 3×2 矩阵（等级 × CI）接入显式安装与 auto-install
- [x] `-y` 不越过 no；normal 的 zip/tar.gz + sha256 自动；full 全自动
- [x] CI normal/jsonl 拒绝；本地/URL 安装不受影响
- [x] 单测/集成：矩阵全组合、no 在 CI 拒绝、repo list 展示

### 阶段三：文档与回归（P0）

- [x] docs/{en,zh} repo/pkg/cli、man、zsh、CHANGES 同步
- [x] check_i18n / check_man_sync / check_config_docs
- [x] 全量 test-all 零失败（1252/8027 / 8 跳过 / 0 失败）

### 阶段四：发布（P0，待阶段三通过）

- [x] `build.sh` fallback → 1.5.2；构建重新生成 version.hpp（`ezmk version` → 1.5.2）
- [x] CHANGES 1.5.2 聚合条目 + 发布说明
- [x] 提交 release: 1.5.2 并 push；CI 绿
- [x] tag v1.5.2 + GitHub Release（核对资产/man/digest/`ezmk version`）
- [x] Homebrew / winget / pacman / install 脚本更新与冒烟
- [x] 状态回填（plan / 系列 README / plans README / CHANGES）

## 3 发布门槛

1. 旧 `list.json / list.toml` 零改动可用，缺字段按 `normal`；未知值 fail-fast；
2. `-y` 不越过 `no`；CI 模式决策与 1.5.1 的 `CiMode` 一致；
3. 全量 test-all 零失败，不低于 1246/7972；CI 在最后一次 push 上绿色；
4. 公共 API 无破坏性变更；本地/URL 安装行为不变；
5. 发布资产/三渠道与 install 脚本核对完成。

## 4 备注

- 信任是仓库属性，不新增全局默认键；改等级通过 `repo remove` + `repo add --trust_level`，后续如需 `repo trust` 另立。
- 1.5.3（glob）在自身计划中执行；本文件只覆盖 1.5.2。
