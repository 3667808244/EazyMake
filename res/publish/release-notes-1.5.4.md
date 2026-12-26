# EazyMake 1.5.4 — 代码质量与潜在漏洞审计

1.5.4 是 1.5.3 之后的审计与质量修复版本，不新增功能。本版对第一方代码、构建/发布脚本做了一轮系统审计，修复全部 10 项 P1 问题，并把 31 项 P2/P3 登记进审计台账。

### 重点

- **CI 不再假绿**：Ubuntu / Windows 测试步骤启用 `pipefail`，`tee test-report.log` 不再吞掉测试失败退出码。
- **POSIX `run_command` 修复**：大括号分组改为换行分隔，以 `&` 后台启动或以 `#` 注释结尾的命令不再语法报错；Ubuntu 上 8 个 watch 集成测试恢复。
- **`[test].dirs` glob 真正生效**：`build` 与 `workspace test` 的测试源收集与成员检测都走 glob 展开；此前 `test/**/*.cpp` 会被当作字面目录，workspace 甚至当成员无测试而跳过。
- **`pkg update` 重新经过仓库信任门**：更新不再把缓存归档当本地文件直装；CI 模式下 `trust_level=no` 的仓库被拒绝，lockfile 的 `source` 保持 `repo`、`source_url` 保持仓库名。
- **Lua 指令预算不可被 `pcall` 逃逸**：预算 hook 触发后不再被 `pcall` 捕获并继续执行，直到外层 `lua_pcall` 返回。
- **`project pack` 拒绝路径逃逸**：`src_dirs` 中的 `../..` 等条目若把 staging 目标带出 stage 目录立即报错，不再读取/写入项目外文件。
- **设置合并修正**：user 配置未显式写 `[settings].ci_mode` 时保留 global 层的 `normal` / `jsonl`，不再重置为 `off`。
- **Windows 非 ASCII 参数**：用 `GetCommandLineW` + `CommandLineToArgvW` 重建 UTF-8 argv，中文路径的 `--config` 与 `-D` 宏不再被 ANSI 代码页损坏。
- **MSVC 环境解码**：按控制台输出代码页（无控制台回落 OEM 代码页）解码 `cmd set` 输出，中文 Windows 下 TEMP / PATH / INCLUDE 不再乱码。
- **测试跨平台修正**：仓库注册表 round-trip 用例改用临时目录真实绝对路径，修复 POSIX 下的断言失败。

### 兼容性

- 不新增功能；公共 API 无破坏性变更（`pkg` 的 `install()` 公共签名不变）。
- 行为收紧属于安全修复：越界打包路径、不可信的 `pkg update` 来源、逃逸的 Lua 预算现在会被明确拒绝。
- 审计发现的 P2/P3（共 31 项）只登记不阻塞本版；逐项位置、影响与目标版本见 [审计台账](https://github.com/3667808244/EazyMake/blob/v1.5.4/plans/1.5.x/1.5.4-audit.md)。

### 验证

- 本地全量 test-all（`EZMK_TEST_OFFLINE=1`）：**1264 用例 / 8087 断言 / 8 跳过 / 0 失败**（基线 1.5.3：1256 / 8052）。
- CI run `50335139603`（实现收口）：Ubuntu、Windows、man pages、zsh completions 4 个 job 全部 success。
- `check_i18n`、`check_man_sync`、`check_config_docs` 通过。
- 审计：P0 = 0，P1 = 10（全部修复），P2 = 23，P3 = 8。

### 已知限制

- 本版不处理第三方依赖版本/CVE，不改 `src/vendor/`。
- 台账中的 P2/P3（如 Windows 超时子孙进程、原子写/安装事务、HTTP 下载边界、文件监听溢出等）已在 [审计台账](https://github.com/3667808244/EazyMake/blob/v1.5.4/plans/1.5.x/1.5.4-audit.md) 中登记，按条目所列目标版本跟进。

**安装**：install.sh（Linux/macOS）、install.ps1（Windows）、`winget install EazyMake.EazyMake`、`brew install 3667808244/eazymake/ezmk`、`publish/arch/PKGBUILD`（Arch/MSYS2）。

**完整变更**：见 CHANGES.md 的 1.5.4 节；设计与执行计划见 plans/1.5.x/1.5.4.md。
