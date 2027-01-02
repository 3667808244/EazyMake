# 规划

EazyMake 版本规划与路线图。每个版本对应一个 Markdown 文件,详细描述该版本的目标,设计方案,实施步骤和注意事项。

## 目录结构

按版本系列分组，每个目录对应一个发布系列，目录内 `README.md` 为该系列的版本索引：

```
plans/
├── README.md       # 索引 + 路线图 + 依赖关系图
├── 0.x.x/          # 0.x 早期开发版本（0.1.1 ~ 0.2.6）
│   ├── README.md
│   └── 0.1.6.md ~ 0.2.6.md
├── 1.0.0/          # 1.0.0 发布系列（0.9.0 ~ 1.0.0，含发布准备版本）
│   ├── README.md
│   └── 0.9.0.md ~ 1.0.0.md
├── 1.1.x/          # 1.1.x 系列文档（1.1.0 正式版 + 1.1.1/1.1.2/1.1.3 补丁，平铺无子目录）
│   ├── README.md
│   └── 1.1.0*.md / 1.1.1.md / 1.1.2.md / 1.1.3.md
├── 1.2.x/          # 1.2.x 正式版 + 补丁系列（1.2.0 正式版 + 1.2.1~1.2.5 补丁，平铺无子目录）
    ├── README.md
    └── 1.2.0-dev.N.md / 1.2.0-pre.N.md / 1.2.0.md / 1.2.1.md / 1.2.2.md / 1.2.3.md / 1.2.4.md / 1.2.5.md
├── 1.3.x/          # 1.3.x 功能版本系列（1.3.0 Workspace 工作区 + 1.3.1~1.3.6 补丁，平铺无子目录）
    ├── README.md
    └── 1.3.0-dev.N.md / 1.3.0-pre.N.md / 1.3.0.md / 1.3.1.md / 1.3.2.md / 1.3.3.md / 1.3.4.md / 1.3.5.md / 1.3.6.md
├── 1.4.x/          # 1.4.x 功能版本系列（1.4.0 调试配置自动化 + 语言标准收尾 + 1.4.1~1.4.9 补丁 + 1.4.10 进行中，平铺无子目录）
    ├── README.md
    └── 1.4.0-dev.1.md ~ 1.4.0-dev.7.md / 1.4.0-pre.1.md / 1.4.1.md ~ 1.4.9.md / 1.4.10.md
├── 1.5.x/          # 1.5.x 功能版本系列（1.5.0 用户/全局配置文件 + 1.5.1~1.5.6 补丁线；dev.1~dev.12 + pre.1/pre.2）
│   ├── README.md
│   ├── 1.5.0-dev.1.md ~ 1.5.0-dev.12.md
│   ├── 1.5.0-pre.1.md
│   ├── 1.5.0-pre.1-audit.md
│   ├── 1.5.0-pre.2.md
│   ├── 1.5.0.md
│   ├── 1.5.1.md
│   ├── 1.5.2.md
│   ├── 1.5.2.1.md
│   ├── 1.5.3.md
│   ├── 1.5.4.md
│   ├── 1.5.5.md
│   └── 1.5.6.md
├── 1.99.x/         # 1.99.0（2.0.0-preview）：破坏性整理预览，dev.1~dev.9 + pre.1（文档全量审计，已立项未启动）
│   ├── README.md
│   ├── 1.99.0.md
│   ├── 1.99.0-dev.1.md ~ 1.99.0-dev.9.md
│   └── 1.99.0-pre.1.md
└── 2.0.x/          # 2.0.x 系列 = 2.0.0 破坏性变更窗口（系列占位 + 弃用面移除清单）
    ├── README.md   # 系列占位（功能计划尚未立项）
    └── removals.md # 移除清单 + 决策台（确定移除 4 项 / 待拍板 10 项）
```

> 仓库根目录的 `plan.md` 为当前执行计划。**1.2.x 补丁系列（1.2.1~1.2.5）已全部发布/完成**（1.2.5：测试缓存修复 01807bb + 默认包格式改为源码包，2026-08-19 发布，tag `v1.2.5`）；**1.3.0 已发布**（Workspace 工作区 + i18n 语言变体 + 消费命令总是自动构建，2026-08-21，tag `v1.3.0`）；**1.3.1 / 1.3.2 已完成（实现收口，2026-08-24，tag `v1.3.1`/`v1.3.2`）**；**1.3.3 已发布（2026-08-25，tag `v1.3.3`，三渠道分发完成）**；**1.3.4 / 1.3.5 已完成（实现收口，2026-08-25，tag `v1.3.4`/`v1.3.5`）**；**1.3.6 已发布（2026-08-26，tag `v1.3.6`，三渠道分发完成）——1.3.x 全部补丁收口**；**1.4.0-dev.1 已完成（调试配置生成，2026-08-27，实现收口）**；**1.4.0-dev.2 已完成（工具链能力表 + 校验严格化，2026-08-27，实现收口）**；**1.4.0-dev.3 已完成（编译协商语义 B，2026-08-27，实现收口）**；**1.4.0-dev.4 已完成（CMake 互操作补全，2026-08-27，实现收口）**；**1.4.0-dev.5 已完成（功能收口，2026-08-27，实现收口）**；**1.4.0-dev.6 已完成（代码质量审计，2026-08-29，实现收口）**；**1.4.0-dev.7 已完成（workspace scan，2026-08-30，实现收口：全量 988/5770 零回归）**；**1.4.0-pre.1 已完成（发布前收口，2026-08-30，实现收口：全量 1003/5835 零回归，门槛预核对通过）**；**1.4.0 已发布（2026-08-30，tag `v1.4.0`）**；**1.4.1 已发布（2026-09-03，tag `v1.4.1`：git URL 安装链路 + ref 定位 + lockfile commit/`--locked`，全量 1020/5970 零回归）**；**1.4.2 已发布（代码质量审计修复第二轮，P0~P4 共 36 项 + F-37 低危随附，全量 1099/6342 零回归，2026-09-13 tag `v1.4.2`；三渠道分发完成，见 [1.4.x/1.4.2.md](1.4.x/1.4.2.md)）**；**1.4.3 补丁版本（man 手册 4 页：`ezmk.1` + `ezmk-lua.1` + `ezmk.toml.5` + `ezmk-workspace.toml.5`）—— ✅ 已发布（2026-09-19，tag `v1.4.3`；全量 1099/6348 零回归；三渠道分发完成：Release 资产含 `man/`、Homebrew 真实 digest、pacman 出包、winget PR #437604 已合并上线）**（见 [1.4.x/1.4.3.md](1.4.x/1.4.3.md)）；**1.4.4 补丁版本（历史遗留清理）—— ✅ 已发布（2026-09-26，tag `v1.4.4`；全量 1099/6349 零回归；三渠道：Homebrew tap / pacman 出包 / winget PR #441646）**（见 [1.4.x/1.4.4.md](1.4.x/1.4.4.md)）；**1.4.5 补丁版本（生成物格式统一：`ezmk.lock` → `ezmk.lock.json`、`list.toml` → `list.json`，双读 + 自动迁移 + 原子写）—— ✅ 已发布（2026-10-02，tag `v1.4.5`；全量 1113/6491 零回归；三渠道分发完成，见 [1.4.x/1.4.5.md](1.4.x/1.4.5.md)）**。**1.4.6 补丁版本（代码质量审计修复第三轮）—— ✅ 已发布（2026-10-03，tag `v1.4.6`；全量 1130/6536 零回归）**（见 [1.4.x/1.4.6.md](1.4.x/1.4.6.md)）；**1.4.7 补丁版本（MSVC 工具链支持修复 + 工具链优先级调整）—— ✅ 已发布（2026-10-03，tag `v1.4.7`；全量 1133/6541 零回归；三渠道：Homebrew tap `5ece299` / pacman PKGBUILD / winget PR #446065）**（见 [1.4.x/1.4.7.md](1.4.x/1.4.7.md)）。下一个破坏性窗口 **2.0.0**（弃用面移除清单见 [2.0.x/removals.md](2.0.x/removals.md)）。

---

## 当前执行

当前版本：**1.99.0（2.0.0-preview；🚧 进行中，2026-12-24 立项，2026-12-26 dev.1、dev.2 ✅ 已完成，2027-01-02 dev.3 ✅ 已完成；dev.4~dev.9 待执行，pre.1 已立项未启动）**——1.5.6 之后的破坏性整理预览；总体设计见 [1.99.x/1.99.0.md](1.99.x/1.99.0.md)，计划见 [1.99.x/README.md](1.99.x/README.md)，dev.3 执行计划（已完成）见根 [`plan.md`](../../plan.md)。

上一版 **1.5.6 已发布（2026-12-22；tag `v1.5.6`；Release run `51037409806`；全量 1282/8807 / 8 跳过 / 0 失败；winget PR #514211 待审批）**；更早 **1.5.5 已发布（2026-12-21；tag `v1.5.5`；Release run `50695449233`；全量 1277/8489 / 8 跳过 / 0 失败）**；**1.5.4 已发布（2026-12-19；tag `v1.5.4`；全量 1264/8087；winget PR #511024 已合并）**；**1.5.3 已发布（2026-12-05；tag `v1.5.3`；全量 1256/8052）**；1.5.2 已发布（2026-11-29；tag `v1.5.2`）；1.5.1 已发布（2026-11-28；tag `v1.5.1`）；1.5.0 已发布（2026-11-15；tag `v1.5.0`）。
## 未来规划

- **2.0.0** —— 破坏性变更窗口（`CHANGES.md` API 稳定性承诺：破坏性变更仅在 2.0.0 引入，且至少提前 1 个 minor 版本给出 deprecation warning）。系列占位与目录说明见 [2.0.x/README.md](2.0.x/README.md)；**弃用面移除清单 + 决策台**见 [2.0.x/removals.md](2.0.x/removals.md)——已登记**四项**确定移除（`[test].flags`、`ezmk utils cc`、R-03 旧格式 lockfile/注册表读取回退、R-04 `repo::list_toml_path()` 别名）与十项待拍板决策（lockfile `sha256` 别名、`[compile].include_dir` 单数、`-V`、`util::run_executable(int)`、`[utils.permissions]` 缺省、旧式 shell 钩子、`[install].sharedir`、repo `[platform]` 缺省、未知键策略、D-10 默认创建 / 递归默认化（已定向：2.0.0 起默认创建改 `src/**`））；**1.4.5 新增的两条兼容回退**（旧 lockfile / 旧注册表格式读取 → 2.0.0 移除；`repo::list_toml_path()` 别名 → 2.0.0 删除）以 **R-03 / R-04** 登记，待 2.0.0 计划消费。

## 已完成

- **[1.99.0-dev.3](1.99.x/1.99.0-dev.3.md)** — 配置模型、实验性开关与默认值：新增 `extra_lang_dir`（平铺加载/同名覆盖/失败回退内置并警告）、`custom_files`（project new 复制内容到新项目根，冲突报错不覆盖）、`[future]` 节（仅全局/用户 config.toml，未知键仅 warning，已知键严格类型）、`[settings].auto_update_compile_command`（默认 true，构建成功后自动刷新 `compile_commands.json`，与 `ezmk project cc` 一致）；默认值调整：`compiler_output`/`linker_output` = `warning`，`gen_agent_md`/`gen_agent_skills`/`auto_update_compile_command` = `true`（显式配置可覆盖，不自动改写既有配置）；i18n 476 键（新增 4 个 project custom_files 错误键）；文档/man 同步；全量 **1294 用例 / 9013 断言 / 6 跳过 / 0 失败**（2027-01-02）。执行计划见根 [`plan.md`](../../plan.md)。
- **[1.4.10](1.4.x/1.4.10.md)** — 可选递归源文件查找（`[compile].src_dirs` / `[test].dirs` 的 `/**`）：条目以 `/**` 结尾即递归收录整棵子树（逐条目、可混用、非 glob）；递归按项目根相对路径去重、flat 保留文件名去重；跳过 `.` 前缀目录与任意深度 `build/`、不跟随目录符号链接、结果排序。底层 `util::list_files_recursive()` + `collect_sources` flags 重载；全路径对齐（build / test / 包编译 / utils 门控 / Lua `list_sources` / workspace 探测 / `compile_commands`）；`project export cmake` 的 flat 条目用 `GLOB`、`/**` 条目用 `GLOB_RECURSE`。**默认创建与默认扫描保持 `src` 扁平，2.0.0 起改为 `src/**`（2.0.0 清单 D-10）**。全量 **1156 用例 / 6675 断言 / 5 跳过 / 0 失败**；i18n 418 键（零新增键）、`check-man-sync.py` + groff 零告警 + docs-sync 通过。**2026-10-13 已打 tag `v1.4.10`**（Release run `38416035316` success，7 资产 digest 核对一致、`macos-x64` skipped）。三渠道：Homebrew tap `4a3ff91` / pacman `makepkg -fd` 出包 `eazymake-1.4.10-1-x86_64.pkg.tar.zst`（sha256 `1874c925…`）/ winget PR [#451759](https://github.com/microsoft/winget-pkgs/pull/451759)（CI/版主审批为发布后跟进项）。执行计划见根 [`plan.md`](../../plan.md)。
- **[1.4.9](1.4.x/1.4.9.md)** — 构建钩子 profile 解析修复 + 按 profile 导出对象归档：`ctx.profile` 改为解析后的生效 profile（显式 `--profile` 优先，否则 `[compile].default_profile`，经 `AppliedProfile` → `BuildState.active_profile` 传递）；新增 `[compile.profile.<name>].export_objs`（bool 或归档路径，`.zip` / `.tar.gz` / `.tgz`），编译后、链接前把全部源文件对象打包（staging 只含本次对象，不含陈旧对象）；默认模板 release profile 默认启用。全量 **1137 用例 / 6622 断言 / 4 跳过 / 0 失败**；i18n 412 → **418** 键。**2026-10-07 已打 tag `v1.4.9`**（Release run `37591083442` success，7 资产 digest 核对一致、`macos-x64` skipped）。三渠道：Homebrew tap `d839e9d`（真实 digest）/ pacman `makepkg -fd` 出包 `eazymake-1.4.9-1-x86_64.pkg.tar.zst`（sha256 `2f14ce05…`）/ winget PR [#448100](https://github.com/microsoft/winget-pkgs/pull/448100)（CI/版主审批为发布后跟进项）。执行计划见根 [`plan.md`](../../plan.md)。
- **[1.4.8](1.4.x/1.4.8.md)** — 内嵌依赖与 CI 依赖更新：miniz 2.2.0 → 3.1.2、Lua 5.4.7 → 5.4.9、Catch2 3.8.0 → 3.16.0，Actions `checkout`/`upload-artifact` → v7、`action-gh-release` → v3；`build.sh` 补 `--order decl`（Catch2 ≥ 3.16 默认 `rand`）。零功能新增、公共 API 无破坏性变更。**2026-10-04 已打 tag `v1.4.8`**（Release run `37165812937` success，7 资产 digest 核对一致、`macos-x64` skipped；全量 1133/6525，失败集合与基线一致；CI run `37166102625` success）。三渠道：Homebrew tap `e02f45f` / pacman `makepkg -fd` 出包 `ea9c8839…` / winget PR [#446349](https://github.com/microsoft/winget-pkgs/pull/446349)。执行计划见根 [`plan.md`](../../plan.md)。
- **[1.4.5](1.4.x/1.4.5.md)** — 生成物格式统一（lockfile / 仓库注册表 JSON 化）：`ezmk.lock` → **`ezmk.lock.json`**、`list.toml` → **`list.json`**（全局/用户/项目三作用域），两个文件改由 `nlohmann::ordered_json` 写入并升级为**原子写**（新增公共 `util::atomic_write_text()`）；**旧格式继续可读**（新名优先 → 旧名 TOML 回退 → 首次成功写入后写新删旧），升级无感。确定性构建的缓存签名（`build.cpp` / `cache.cpp` / `pkg.cpp` 三处）改用新增的 `lockfile::active_path()`——修复"某一侧取不到文件 → 签名永不等 → 每次全量重编"的缺陷形态；注册表两条读取路径共用 1.4.2 F-24 名字校验；zsh 补全双分支。**公共 API 纯增量**（`lockfile::*` 签名不变，`repo::list_toml_path()` 保留为别名）。阶段一~六逐 commit（`368323a` → `8c5a2f0`）+ 版本定稿 `e29ae82`，全量 **1113 用例 / 6491 断言零失败**（基线 1099/6349，+14 用例 / +142 断言，4 跳过），关键用例为**双格式对拍**与**确定性签名跟随 `active_path()`**；`check-man-sync.py` + groff 4 页零告警、i18n **412** 键三向一致、docs-sync 通过。**2026-10-02 已打 tag `v1.4.5`**；Release（run `36997151873`）success、`macos-x64` skipped、7 资产 digest 与 `assets[].digest` 逐一一致（tar 含 `man/` 4 页且无 BOM、Windows zip 不含）；**tag 同日回退一次**（首次定稿 commit 的 man 源文件被写入 UTF-8 BOM，CI man 静态 lint 抓到并由 `65c7af3` 修复后重建 tag + 重做三渠道）；三渠道：Homebrew tap `206a4e4`（真实 digest）/ pacman `makepkg -fd` 出包 `eazymake-1.4.5-1-x86_64.pkg.tar.zst`（sha256 `fb4980eb…`）/ winget PR [#445627](https://github.com/microsoft/winget-pkgs/pull/445627)（`InstallerSha256` 已更新；长跑 check 与版主审批为发布后跟进项）。执行计划见根 [`plan.md`](../../plan.md)。
- **[1.4.4](1.4.x/1.4.4.md)** — 历史遗留清理：`install.ps1 -DryRun` 缺陷根因修复（预览契约：退出码 0 + 零副作用 + 零网络 + 完整计划）+ windows CI 冒烟锁定；`test/` 7 条编译告警清零（严格旗标下首方代码零告警）；`.gitignore` 卫生（删已跟踪/已消失条目、去重、分组）；过期 TODO（`cli.cpp`）改为不挂版本的已知限制；`release.yml` 的 `macos-x64` job 默认跳过（`if: vars.ENABLE_MACOS_X64`，Release run 不再长期 `queued`——本版 Release run 中该 job **skipped 0s**，v1.2.x~v1.4.3 均曾 24h 后被取消）；`scripts/check-docs-sync.sh` 接入 CI。阶段一~六逐 commit + 每阶段回归，全量 **1099/6349 零回归**（4 跳过）、首方代码零告警、i18n 406 键三向一致。**2026-09-26 已打 tag `v1.4.4`**；Release 7 资产核对（linux/macos 含 `man/` 4 页、Windows zip 不含、digest 与 `assets[].digest` 逐一一致）；三渠道：Homebrew tap 1.4.4（commit `1128c8b`）/ pacman `makepkg -fd` 出包（包内 `ezmk.exe version` → 1.4.4）/ winget PR `microsoft/winget-pkgs#441646`（CI/版主审批为发布后跟进项）。执行计划见根 [`plan.md`](../../plan.md)。

- **[1.4.3](1.4.x/1.4.3.md)** — man 手册（4 页）：`man/ezmk.1` / `man/ezmk-lua.1` / `man/ezmk.toml.5` / `man/ezmk-workspace.toml.5`（手写 roff，仅英文）+ `scripts/check-man-sync.py` 构建期防漂移闸门（man ↔ `src/cli.cpp` 双向比对 + 提取基线断言）+ groff 渲染 lint + 三渠道分发（`install.sh` 加 `EZMK_NO_MAN` / PKGBUILD / Release 资产 + Homebrew `man1.install`/`man5.install`）+ `ezmk help` 末尾 See also（i18n 405 → 406）。阶段一~八逐 commit + 每阶段全量回归，最终 **1099 用例 / 6348 断言零失败**（基线 6342 + 新 i18n 键 6 条），`check-man-sync.py` OK、`groff -z -ww` 4 页零告警、首方代码零告警。**2026-09-19 已打 tag `v1.4.3`**；发布后跟进项已全部完成：Release 7 资产核对（linux/macos 含 `man/` 4 页、Windows zip 不含、digest 与 `assets[].digest` 一致）、Homebrew tap 与仓库副本同步、pacman `makepkg -fd` 出包验证、winget PR #437604（8 项 CI 校验全 pass + `license/cla` pass，**已获版主批准并合并上线**）。执行计划见根 [`plan.md`](../../plan.md)。

- **[1.4.2](1.4.x/1.4.2.md)** — 代码质量审计修复（第二轮）：六路并行审计 + 独立核查的 P0~P4 共 36 项修复（Lua 报错对象 UB/权限/执行预算、`workspace watch` 线程模型、MSVC 依赖跟踪、`--locked` 哈希语义分离、watcher 死亡感知与目录补挂、Windows 窄 API/参数装配、repo 路径约束、import/CLI 语义修正、workspace 文件层健壮性）+ F-37 低危随附。阶段一~八逐 commit + 每阶段全量回归，最终 **1099 用例 / 6342 断言零失败**（基线 1020/5970），首方代码零告警，i18n 405 键三向一致。**2026-09-13 已打 tag `v1.4.2`**（三渠道分发完成：Homebrew tap / pacman 产物 / winget PR #434086）。执行计划见根 [`plan.md`](../../plan.md)。

- **[0.x.x](0.x.x/README.md)** — 0.x 早期开发版本（0.1.1 ~ 0.2.6），全部完成 ✅
- **[1.0.0](1.0.0/README.md)** — 正式版发布系列（0.9.0 ~ 1.0.0，含发布准备版本），全部完成 ✅
- **[1.1.x](1.1.x/README.md)** — 正式版 + 补丁发布系列（1.1.0 + 1.1.1 + 1.1.2 + 1.1.3），全部完成 ✅
- **[1.2.x](1.2.x/README.md)** — 正式版 + 补丁发布系列（1.2.0 工具链互操作与开箱工程化 2026-08-17 已发布 ✅；1.2.1 模板差异化 2026-08-18 已发布 ✅；1.2.2 教程分类重组 / 1.2.3 `ezmk example` 命令组 已完成并打 tag；1.2.4 仓库文件夹包支持 2026-08-18 已发布 ✅）
- **[1.3.x](1.3.x/README.md)** — 功能版本系列：1.3.0 Workspace 工作区（`ezmk workspace` 命令组 + `ezmk-workspace.toml` + i18n 语言变体 + 消费命令总是自动构建）**2026-08-21 已发布 ✅**（tag `v1.3.0`）；1.3.1 区间语言标准 + 标准兼容校验 **2026-08-24 实现收口 ✅**（tag `v1.3.1`）；1.3.2 单元测试机器可读报告 **2026-08-24 实现收口 ✅**（tag `v1.3.2`）；1.3.3 workspace 双字母命令简写 **2026-08-25 已发布 ✅**（tag `v1.3.3`，三渠道分发：winget PR #423828 / homebrew tap / pacman PKGBUILD）；1.3.4 watch 重建后自动运行 **2026-08-25 实现收口 ✅**（tag `v1.3.4`）；1.3.5 pack 多格式输出 **2026-08-25 实现收口 ✅**（tag `v1.3.5`）；1.3.6 代码质量收口 **2026-08-26 已发布 ✅**（tag `v1.3.6`，三渠道分发：winget PR #424481 / homebrew tap / pacman PKGBUILD）——**1.3.x 全部收口**
- **[1.4.x](1.4.x/README.md)** — 功能版本系列：1.4.0 调试配置自动化 + 语言标准收尾 + workspace scan（dev.1 ~ dev.7 + pre.1）**2026-08-30 已发布 ✅**（tag `v1.4.0`）；1.4.1 `pkg install` 支持 git 仓库 URL **2026-09-03 已发布 ✅**（tag `v1.4.1`）；**1.4.2 代码质量审计修复（第二轮）✅ 已发布（2026-09-13，tag `v1.4.2`；三渠道分发完成）**；**1.4.3 man 手册 4 页 ✅ 已发布（2026-09-19，tag `v1.4.3`；全量 1099/6348 零回归；三渠道分发完成）**；**1.4.4 历史遗留清理 ✅ 已发布（2026-09-26，tag `v1.4.4`；全量 1099/6349 零回归；三渠道分发完成）**；**1.4.5 生成物格式统一 ✅ 已发布（2026-10-02，tag `v1.4.5`：`ezmk.lock` → `ezmk.lock.json`、`list.toml` → `list.json` + 双读自动迁移 + 原子写；全量 1113/6491 零回归）**（见 [1.4.x/README.md](1.4.x/README.md)）

## 版本系列概览

| 系列 | 主题 | 关键交付 | 索引 |
|------|------|----------|------|
| 0.x.x | 早期开发 | 基线实现（0.1.1~0.1.5）/ 测试框架 / i18n / 跨平台 / Lua 工具链 / MSVC 支持 / 精细化控制 / 开发者体验 / 生态与安全 / 翻译收尾 | [0.x.x/README.md](0.x.x/README.md) |
| 1.0.0 | 打磨发布 | 一键安装 / 默认仓库 / 文档多语言 / 捆绑包迁移 / 跨平台测试 / 正式版发布 | [1.0.0/README.md](1.0.0/README.md) |
| 1.1.x | 正式版 + 补丁 | 1.1.0 包编译与开发体验 + 1.1.1 cc 拦截 + 1.1.2 安全与正确性 + 1.1.3 安全收敛二轮/健壮性收口 | [1.1.x/README.md](1.1.x/README.md) |
| 1.2.x | 正式版 + 补丁 | 1.2.0 工具链互操作与开箱工程化 + 1.2.1 模板差异化（库骨架 .hpp/.cpp）+ 1.2.2 教程分类重组 + 1.2.3 `ezmk example` 命令组与内置示例 + 1.2.4 仓库文件夹包支持 + 1.2.5 测试缓存修复与默认源码包（已发布） | [1.2.x/README.md](1.2.x/README.md) |
| 1.3.x | 功能版本 | 1.3.0 Workspace 工作区（`ezmk workspace` 命令组 + `ezmk-workspace.toml`；批量 + 并行）+ i18n 语言变体（dev.4，`zh-TW` 继承式变体）+ 消费命令总是自动构建（dev.5）（**已发布**，2026-08-21，tag `v1.3.0`）；1.3.1 区间语言标准 + 标准兼容校验（**已完成**，2026-08-24）；1.3.2 单元测试机器可读报告（**已完成**，2026-08-24）；1.3.3 workspace 双字母命令简写（**已发布**，2026-08-25，tag `v1.3.3`）；1.3.4 watch 重建后自动运行（**已完成**，2026-08-25）；1.3.5 pack 多格式输出（**已完成**，2026-08-25）；1.3.6 代码质量收口（**已发布**，2026-08-26，tag `v1.3.6`） | [1.3.x/README.md](1.3.x/README.md) |
| 1.4.x | 功能版本 | 1.4.0 调试配置自动化（`project export vscode` 三件套，per-platform 调试器）+ 语言标准收尾（工具链能力表 `max_supported_std` + 校验严格化开关 + 编译协商语义 B + CMake `CXX_STANDARD` 导入映射）+ 功能收口（watch `--` 透传 / `workspace watch` / `tgz` 别名 / sha256 边车自动校验）+ 代码质量审计（8 P0 + 高价值 P1 + 4 恒真测试）+ workspace scan（用户确认插队：现有目录树一键采纳）（**2026-08-30 已发布**，tag `v1.4.0`）；1.4.1 `pkg install` 支持 git 仓库 URL（**2026-09-03 已发布**，tag `v1.4.1`）；1.4.2 代码质量审计修复第二轮（✅ 已发布，2026-09-13，tag `v1.4.2`）；1.4.3 man 手册 4 页（`ezmk.1`/`ezmk-lua.1`/`ezmk.toml.5`/`ezmk-workspace.toml.5` + 防漂移校验 + 三渠道分发；✅ 已发布，2026-09-19，tag `v1.4.3`）；1.4.4 历史遗留清理（`install.ps1 -DryRun` / 测试告警 / `.gitignore` / 过期 TODO / `macos-x64` job / docs-sync 接线；✅ 已发布 2026-09-26，tag `v1.4.4`，全量 1099/6349 零回归）；1.4.5 生成物格式统一（`ezmk.lock` → `ezmk.lock.json`、`list.toml` → `list.json`（三作用域）+ 旧格式双读 + 自动迁移 + 原子写 + `active_path()` 缓存签名 + i18n 6 键（406→412）+ REMOVALS R-03/R-04；✅ 已发布 2026-10-02，tag `v1.4.5`，全量 1113/6491 零回归）；1.4.6 代码质量审计修复（第三轮）✅ 已发布（2026-10-03，tag `v1.4.6`）；1.4.7 MSVC 工具链支持修复 + 优先级调整 ✅ 已发布（2026-10-03，tag `v1.4.7`，三渠道分发）；1.4.8 内嵌依赖与 CI 依赖更新（miniz 3.1.2 / Lua 5.4.9 / Catch2 3.16.0 / Actions 主版本；✅ 已发布 2026-10-04，tag `v1.4.8`）；1.4.9 构建钩子 profile 解析修复 + 按 profile 导出对象归档（✅ 已发布 2026-10-07，tag `v1.4.9`；三渠道）；1.4.10 可选递归源文件查找（✅ 已发布 2026-10-13，tag `v1.4.10`；全量 1156/6675 零失败；三渠道） | [1.4.x/README.md](1.4.x/README.md) |
| 1.5.x | 功能版本 | 1.5.0 用户/全局配置文件（dev.1 加载器 / dev.2 路径与工具 / dev.3 项目创建与行为 / dev.4 日志 / dev.5 运行默认值 / dev.6 代码审查 / dev.7 文档收口 / **pre.1 收口完成（CI 绿）** / **dev.8 项目级 agent skills（已收口）** / **dev.9 编译器/连接器输出策略（已收口）** / **dev.10 工具链/缓存/网络/安装前缀配置（已收口）** / **dev.11 首次无配置生成默认模板（已收口）** / **dev.12 全量代码审核修复（第二轮，阶段零 31 项 + 阶段一~五；已收口，CI 43609114462 绿）** / **pre.2 发布前聚合收口（已收口，全量 1243/7928，CI 43700818244 绿）** / **1.5.0 正式版（已发布，tag v1.5.0）** / **1.5.1 targets/CI 模式（已发布，tag v1.5.1）** / **1.5.2 仓库信任等级（已发布，tag v1.5.2）** / **1.5.2.1 DSH agent 资产迁移（已完成，维护补丁）** / **1.5.3 glob（已发布，tag v1.5.3）** / **1.5.4 审计（已发布，tag v1.5.4）/ 1.5.5 config（已发布，tag v1.5.5）** / **1.5.6 帮助精简（已发布，tag v1.5.6）**） | [1.5.x/README.md](1.5.x/README.md) |
| 1.99.x | 2.0.0 预览 | 1.99.0（2.0.0-preview）计划：9 个 dev + pre.1（文档全量审计，已立项未启动）。dev.1 结构整理；dev.2 目录、命名与格式整理；dev.3 配置模型、实验性开关与默认值（warning/true）；dev.4 默认模板与默认创建（含 `project new --in-cwd`）；dev.5 project export 命令组 & build-script；dev.6 CMake 互操作增强；dev.7 vcpkg 包兼容性与依赖提示；dev.8 依赖检查、代码质量、清理与 example 弃用（移除 `CliArgs`）；dev.9 文档、i18n 与 dev 收口；pre.1 文档全量审计与宣传语整理（dev 完成后执行）。**dev.1 ✅ 已完成（2026-12-26；本地全量 1282/8819，6 跳过）；dev.2 ✅ 已完成（2026-12-26；本地全量 1282/8819，6 跳过）；dev.3 ✅ 已完成（2027-01-02；本地全量 1294/9013，6 跳过）；dev.4~dev.9 待执行，pre.1 已立项未启动** | [1.99.x/README.md](1.99.x/README.md) |

## 依赖关系图

```mermaid
graph TD
    v0xx["0.x.x 早期开发"]
    v100["1.0.0 正式版发布"]
    v11x["1.1.x 正式版 + 补丁系列"]
    v12x["1.2.x 正式版 + 补丁系列"]
    v13x["1.3.x 功能版本（1.3.0 Workspace + i18n 变体 + 消费命令总是构建）"]
    v131["1.3.1 区间语言标准 + 标准兼容校验（已完成 2026-08-24）"]
    v132["1.3.2 单元测试机器可读报告（已完成 2026-08-24）"]
    v133["1.3.3 workspace 双字母命令简写（已发布 2026-08-25）"]
    v134["1.3.4 watch 重建后自动运行（已完成 2026-08-25）"]
    v135["1.3.5 pack 多格式输出（已完成 2026-08-25）"]
    v136["1.3.6 代码质量收口（已发布 2026-08-26）"]
    v140["1.4.0 调试配置自动化 + 语言标准收尾（已发布 2026-08-30）"]
    v141["1.4.0-dev.1 调试配置生成（已完成 2026-08-27）"]
    v142["1.4.0-dev.2 能力表 + 校验严格化（已完成 2026-08-27）"]
    v143["1.4.0-dev.3 编译协商（已完成 2026-08-27）"]
    v144["1.4.0-dev.4 CMake 互操作补全（已完成 2026-08-27）"]
    v145["1.4.0-dev.5 功能收口（已完成 2026-08-27）"]
    v146["1.4.0-dev.6 代码质量审计（已完成 2026-08-29）"]
    v147["1.4.0-dev.7 workspace scan（已完成 2026-08-30）"]
    v148["1.4.0-pre.1 发布前收口（已完成 2026-08-30）"]
    v141p["1.4.1 pkg install 支持 git 仓库 URL（已发布 2026-09-03）"]
    v142p["1.4.2 代码质量审计修复（已发布）"]
    v143p["1.4.3 man 手册 4 页（已发布 2026-09-19）"]
    v144p["1.4.4 历史遗留清理（已发布 2026-09-26）"]
    v145p["1.4.5 生成物格式统一：lockfile / 注册表 JSON 化（已发布 2026-10-02）"]
    v146p["1.4.6 代码质量审计修复第三轮（已发布 2026-10-03）"]
    v147p["1.4.7 MSVC 工具链支持修复 + 优先级（已发布 2026-10-03）"]
    v148p["1.4.8 内嵌依赖与 CI 依赖更新（已发布 2026-10-04）"]
    v149p["1.4.9 钩子 profile 解析修复 + 按 profile 导出对象归档（已发布 2026-10-07）"]
    v1410["1.4.10 可选递归源文件查找（已发布 2026-10-13）"]
    v200["2.0.0 (未来，破坏性变更：见 2.0.x/removals.md)"]

    v0xx --> v100
    v100 --> v11x
    v11x --> v12x
    v12x --> v13x
    v13x --> v131
    v13x --> v132
    v13x --> v133
    v13x --> v134
    v13x --> v135
    v13x --> v136
    v136 --> v140
    v140 --> v141
    v140 --> v142
    v142 --> v143
    v143 --> v144
    v140 --> v145
    v140 --> v146
    v146 -.-> v147
    v147 --> v148
    v148 --> v141p
    v141p --> v142p
    v142p --> v143p
    v143p --> v144p
    v144p --> v145p
    v145p --> v146p
    v146p --> v147p
    v147p --> v148p
    v148p --> v149p
    v149p --> v1410
    v131 -.-> v140
    v12x -.-> v200
    v13x -.-> v200

    classDef done fill:#d4edda,stroke:#28a745,color:#155724;
    classDef active fill:#fff3cd,stroke:#ffc107,color:#856404;
    classDef todo fill:#e2e3e5,stroke:#6c757d,color:#383d41;

    class v0xx,v100 done;
    class v11x done;
    class v12x done;
    class v13x done;
    class v131 done;
    class v132 done;
    class v133 done;
    class v134 done;
    class v135 done;
    class v136 done;
    class v140 done;
    class v141 done;
    class v142 done;
    class v143 done;
    class v144 done;
    class v145 done;
    class v146 done;
    class v147 done;
    class v148 done;
    class v141p done;
    class v142p done;
    class v143p done;
    class v144p done;
    class v145p done;
    class v146p done;
    class v147p done;
    class v148p done;
    class v149p done;
    class v1410 done;
    class v200 todo;
```

> 说明:绿色=已完成,黄色=当前执行,灰色=待执行;虚线为可选依赖。各系列内版本的详细依赖见系列 README 的版本列表。

---

## 跨版本关注点

以下关注点跨越多个版本,需在各版本计划中协同考虑:

### 向后兼容性
- `ezmk.toml` 格式扩展添加可选字段(`msvc_flags`,`[utils]`,`want.lib`,`compile.macros`),不影响已有配置
- `record.json` 的 `version` 字段支持缓存格式演进
- CLI 接口保持稳定(新增 flag 不破坏已有 flag);0.2.6 的命令简写(`pb`/`ki`/…)与全局 `--color=<mode>` 均为纯增量,现有写法不受影响
- i18n 键治理:0.2.6 起以 `include/ezmk/i18n-keys.def`(X-macro)为单一数据源,枚举与 `key_name()` 自动派生,新增键只需改 `.def` + 两份 JSON,杜绝 `{???}` 失配

### 发布门槛（1.1.0-pre.3 起生效）
- **没有完成实现，或破坏了兼容性的版本，不得正式发布**
- 发布前必须同时满足：① 计划清单（缺陷/未实现项）全部完成或明确收口；② 公共 API 无破坏性变更（破坏性变更仅在 `2.0.0` 引入）；③ 全量测试零回归（`bash build.sh test` + `test-all`）
- 详细 Gate 定义见 `plans/1.1.x/1.1.0-pre.3.md`「⛔ 发布门槛」

### 安全模型
- 全局安装确认(已有,`pkg.cpp`):0.1.6 测试已覆盖
- SHA-256 校验(已有):0.1.6 测试已覆盖,0.2.0 的 Lua API 中也可使用
- Lua sandbox(0.2.0):`os.execute`/`io.popen` 编译期移除,文件写入限制,独立环境表,脚本间隔离
- Utils 权限管理(0.2.5):细粒度白名单控制(read/write/run),向后兼容(未声明权限的旧包行为不变 + deprecation warning)
- repo 校验(已有):`index.toml` 解析 + clone 失败清理;0.2.5 增强本地仓库校验(file 存在性,sha256 格式)
- 解压路径包含校验(1.1.2):归档条目名经 `safe_extract_path()` 校验,拒绝 `..`/绝对路径/盘符/UNC,并设 tar.gz 解压大小上限
- Lua 沙箱收敛(1.1.2):沙箱 `__index` 从裸 `_G` 改为受限全局表,不暴露 `dofile`/`loadfile`/`load`/`require`/`debug`(详见 [`plans/1.1.x/1.1.2.md`](1.1.x/1.1.2.md#34-s4lua-沙箱收敛))

### 跨平台一致性
- 0.1.8 编译器探测 + 0.2.1 MSVC 支持:同一份 `ezmk.toml` 可在 Windows/MSVC 和 Linux/GCC 下编译
- 缓存记录中的 `compiler` 字段天然隔离不同编译器的缓存
- 路径处理:Windows 用反斜杠,Linux/macOS 用正斜杠
- 进程执行:`run_command()` 在 Windows 走 `CreateProcess` 独立管道,POSIX 走临时文件重定向;0.2.6 起 POSIX 侧用花括号组 `{ cmd ; } 1>out 2>err` 包裹,确保被调命令自身的 fd 重定向(如 `>&2`)不会污染 stdout/stderr 捕获
