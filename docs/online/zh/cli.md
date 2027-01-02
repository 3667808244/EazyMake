# 命令行参考

`ezmk` 命令行和环境变量的权威参考文档。本文档是唯一真相来源；README 中的命令表格是快速上手的子集。行为细节请参阅各专题文档（`pkg.md`、`repo.md`、`utils.md`、`project-config.md`、`cache.md`、`safety.md`）。

## 概要

```
ezmk <command> [subcommand] [options] [arguments]
ezmk <shorthand> [options] [arguments]
```

全局选项可出现在任何命令中（参见[全局选项](#全局选项)）。

---

## 安装

### Linux / macOS / MSYS2

```bash
curl -fsSL https://raw.githubusercontent.com/3667808244/EazyMake/main/install.sh | bash
```

从源码构建并安装 `ezmk` 到 `$HOME/.local/bin`。自定义选项和环境变量参见 [README](../../../README_ZH.md#快速开始)。

安装脚本还会一并安装手册页——`man ezmk`、`man 1 ezmk-lua`、`man 5 ezmk.toml`、`man 5 ezmk-workspace.toml`——位于 `$PREFIX/share/man/man1` 与 `$PREFIX/share/man/man5`。设 `EZMK_NO_MAN=1` 可跳过；使用非标准 `PREFIX` 时脚本会打印需要追加的 `MANPATH`。详见[手册页（man）](technical.md)。

### Windows（winget）

```powershell
winget install EazyMake.EazyMake
```

安装 Windows Release 压缩包里的便携版 `ezmk.exe`，并把 `ezmk` 命令放进 `PATH`（无需管理员权限；清单发布在社区仓库 `microsoft/winget-pkgs`）。升级用 `winget upgrade EazyMake.EazyMake`。同一压缩包内还带 `ezmk-lua.exe`。Windows 无 `man` 命令，故不安装手册页。

### Windows（原生，无需 MSYS2）

```powershell
# 下载并运行 PowerShell 安装脚本：
.\install.ps1

# 或一行远程执行：
irm https://raw.githubusercontent.com/3667808244/EazyMake/main/install.ps1 | iex
```

从 GitHub Releases 下载预编译的 `ezmk.exe`，校验 SHA-256，安装到 `%LOCALAPPDATA%\ezmk\bin`，并配置用户 PATH。支持 `-Version`、`-InstallDir`、`-NoPath`、`-DryRun` 参数。详见 [README](../../../README_ZH.md#快速开始)。

### 国内网络（Gitee 镜像）

GitHub 的 `raw` 与 Release 资产在部分网络下不可达。把安装脚本地址换成 Gitee 镜像即可——脚本会自动把二进制下载、源码 `git clone` 与官方包仓库注册都降级到 Gitee。

```bash
# Linux / macOS / MSYS2
curl -fsSL https://gitee.com/egglzh/EazyMake/raw/main/install.sh | bash
```

```powershell
# Windows
irm https://gitee.com/egglzh/EazyMake/raw/main/install.ps1 | iex
```

设 `EZMK_INSTALL_MIRROR` 可指向自建镜像；置为空字符串则只走 GitHub。

---

## 顶层别名（1.1.0+）

为方便使用，最常用的 `project` 子命令也可作为顶层命令使用：

| 别名 | 完整形式 |
|------|----------|
| `ezmk build` | `ezmk project build` |
| `ezmk run` | `ezmk project run` |
| `ezmk clean` | `ezmk project clean` |
| `ezmk watch` | `ezmk project watch` |
| `ezmk install` | `ezmk project install` |
| `ezmk test` | `ezmk project test` |
| `ezmk pack` | `ezmk project pack` |

两种形式完全等价——所有标志和参数行为一致。日常使用推荐短形式；完整 `project <action>` 形式保留用于脚本和习惯。

> **为什么保留两种形式？** 顶层别名在 1.1.0-pre.1 引入，目的是降低新用户的使用门槛——日常 `ezmk build` 比 `ezmk project build` 好记得多。完整形式保留是为了脚本与既有习惯不被破坏、语义无歧义。

---

## `project` — 构建你的代码

| 命令 | 描述 |
|---|---|
| `ezmk project new <name> [--type <t>]` | 创建新项目 |
| `ezmk build [build-opts]` | 增量构建（完整形式：`ezmk project build`） |
| `ezmk run [build-opts] [-- <program args>]` | 构建并运行（完整形式：`ezmk project run`） |
| `ezmk clean` | 清除缓存和临时文件（完整形式：`ezmk project clean`） |
| `ezmk install [install-opts]` | 安装构建产物到指定前缀，1.1.0+（完整形式：`ezmk project install`） |
| `ezmk pack [--output <dir>] [--precompiled] [--format <tar.gz\|tgz\|zip>]` | 打包为 `.tar.gz`（默认**源码包**，平台无关；`--precompiled` 生成预编译包，仅 `static`；`--format zip` 选 zip 归档器，1.3.5+；`tgz` = `tar.gz` 别名，1.4.0-dev.5+），1.1.0+（完整形式：`ezmk project pack`） |
| `ezmk watch [build-opts] [--no-build-on-start]` | 监视源码并自动重新构建（完整形式：`ezmk project watch`） |
| `ezmk test [test-opts]` | 构建并运行项目测试，1.1.0+（完整形式：`ezmk project test`） |
| `ezmk project cc [-o <path>] [--profile <p>]` | 生成 `compile_commands.json`（clangd/LSP），1.2.0+ |
| `ezmk project export <cmake\|vscode> [flags]` | 从 `ezmk.toml` 生成构建配置（单向快照）——`cmake`: `CMakeLists.txt`，1.2.0+；`vscode`: `.vscode/` 调试三件套，1.4.0-dev.1+ |
| `ezmk project import [--from <fmt>] [--overwrite]` | 把 CMake 项目导入为 `ezmk.toml`（实验性，单向快照），1.2.0+ |

**`--type <t>`**（用于 `new`）：`executable`（默认）· `static` · `shared` · `utils`。

**`ezmk.toml` 向上查找（1.2.0-dev.7+）：** 所有需要项目配置的命令（`build` / `run` / `clean` / `install` / `pack` / `watch` / `test` / `project cc` / `project export` 等）会从当前目录**向上查找最多 5 层父目录**寻找 `ezmk.toml`——进入项目子目录后直接运行 `ezmk build` / `ezmk test` 即可，如同 `git` 的行为。找到的目录即项目根，产物、缓存与 `.ezmk/*`（cache / pkg / repo）都落在该根下；5 层内未找到时给出明确报错（`clean` 回退到当前目录）。`project new` / `project import` 这类创建命令不依赖已有配置。

**`project import`** 把当前目录的 `CMakeLists.txt` 转换为全新的 `ezmk.toml`
（单向快照——导入后以 `ezmk.toml` 为唯一事实源）。`--from` 默认 `cmake` 且大小写不敏感。
已存在 `ezmk.toml` 时默认拒绝，需显式 `--overwrite` 才覆盖；遇到不支持的非声明式写法
（自定义命令、生成器表达式、`function()`/`macro()`、`pkg_check_modules`）会**事务性中止**，
不产出半成品。**实验性**——导入后请手动校对库链接与平台宏。支持/不支持清单与手动迁移步骤
见 [migrate-from-cmake.md](migrate-from-cmake.md)。

**语言标准会随导入保留（1.4.0-dev.4+）：** `set_target_properties` 的
`CXX_STANDARD N` / `C_STANDARD N` 与 `target_compile_features` 的
`cxx_std_N` / `c_std_N` 映射为区间 `[project].language = ">=CPP<N>"`
（或 `">=C<N>"`；`CXX_EXTENSIONS ON` → GNU 前缀 `">=GNUCPP<N>"`）——与 CMake
"至少 N" 语义一致，兼容 1.3.1 区间语法。未声明标准时保持 `LANGUAGES` 回退
（`CXX` → `C++17`、`C` → `C17`）。

**`project export cmake` 能力确认（1.4.0-dev.4+）：** 当导出的 `CXX_STANDARD` /
`C_STANDARD` 超过目标工具链能力（`max_supported_std`）时，生成的 CMakeLists.txt
带注释（`# CXX_STANDARD 17 exceeds the target toolchain capability (CPP11)`）
而非静默改值——由 CMake 项目自行决定。

**`project export vscode`（1.4.0-dev.1+）** 从 `ezmk.toml` 生成 `.vscode/` 下的
VS Code 调试三件套——`launch.json` + `tasks.json` + `settings.json`（单向快照；
重新生成，勿手改）：

- **launch.json** 按平台/工具链选调试器：Windows+MSVC → `cppvsdbg`（依赖 VS Code
  C++ 扩展 / Visual Studio）；Linux（GCC/Clang）与 Windows（GCC/Clang）→ `cppdbg`，
  `miDebuggerPath` 按检测到的编译器取 `gdb`/`lldb`；macOS（Clang）→ `lldb`。
  `program` 指向 `${workspaceFolder}/build/<name>`（Windows 带 `.exe`），
  `preLaunchTask: "ezmk-build"` 保证调试前先增量构建。
- **tasks.json** 定义 `ezmk-build` shell 任务（`ezmk build`，给定 `--profile` 时追加
  `--profile <name>`——含 `[compile].default_profile` 回退）。依赖包的 include/宏
  **不硬编码**：构建侧由 `ezmk build` 注入（单一数据源）。
- **settings.json** 优先 `compile_commands.json`（`[compile].compile_commands = true`
  或文件已存在）→ `clangd.arguments`；否则回退 `C_Cpp.default.includePath`
  （项目 include + `-I` 目录 + 已安装依赖包 include）与 `C_Cpp.default.defines`
  （EZMK_* 标准宏 + `[compile].macros`）。

已存在文件默认拒绝覆盖，需显式 `--overwrite`。cmake 专属 flag（`-o` / `--resolve` /
`--glob` / `--no-glob`）在本目标下直接报错。这些文件镜像的配置字段见
[project-config.md](project-config.md)。

**伴侣运行时：`ezmk-lua`（1.2.0-dev.8+）。** `ezmk project export cmake`
把 `[hooks]` 的 `pre_build` / `post_build` 映射为 `add_custom_command` 调用，
由独立 `ezmk-lua` 二进制执行（随 `ezmk` 进入所有安装渠道）：

```
ezmk-lua <hook.lua> [--project-root <目录>] [--profile <名称>] [--output <路径>]
```

它在**无沙箱**的 Lua 环境运行钩子（构建沙箱的严格超集），并从 CLI 参数构建
`ctx` 表（`output` / `project_root` / `profile`）。生成的 CMake 通过
`find_program(EZMK_LUA ezmk-lua)` 定位；未安装时回退为 `message(WARNING)`
（跳过钩子后处理，非致命）。`on_failure` 在 CMake 中无等价物，不导出。
完整映射见 [project-config.md](project-config.md) 的 `hooks` 节。

**`build-opts`**（`build` / `run` / `watch` 共用）：

| 标志 | 用途 |
|---|---|
| `--disable-cache` | 强制重新编译；不写入缓存条目并清空记录（1.4.2） |
| `--verbose` / `-v` | 显示完整编译命令和缓存命中情况 |
| `-j <N>` / `--jobs <N>` | 并行编译任务数；`0` = 自动（`hardware_concurrency`），默认值 |
| `--profile <name>` | 应用 `[compile.profile.<name>]` / `[link.profile.<name>]` 中的构建配置 |
| `--auto-update` | 构建前运行 `ezmk repo update -pug`（默认关闭） |
| `--compile-commands` | **1.1.1+** 链接成功后为本次调用写出 `compile_commands.json`（等价于 `[compile].compile_commands = true`）。自 1.99.0-dev.3 起 `[settings].auto_update_compile_command = true`（默认）也会自动生成；全局/用户配置显式设为 `false` 时本标志仍可强制生成 |

> **为什么 `-j 0` 是默认值？** 自动并行（`hardware_concurrency`）无需任何配置就能获得不错的加速。注意自 1.4.2 起 `--disable-cache` **不再**写入任何缓存条目，并会把 `record.json` 清空——它是一次性回到干净增量状态的逃生门，而不是缓存永久失效模式；下一次构建同样从零开始。

> **构建耗时明细（1.2.0+）：** `ezmk build -v` 始终按耗时降序打印每个源文件的编译耗时明细。不带 `-v` 时，若构建总耗时超过 5 秒，则自动打印最慢的 10 个编译单元。无需配置、无新增标志——仅列出实际编译（非缓存命中）的文件。明细与总耗时两行都要求并行路径（job 数 **且** 源文件数都 > 1）；`-j 1` 或单源构建时**不打印任何耗时输出**。

**`new` 专属标志：**

| 标志 | 用途 |
|---|---|
| `--disable-git-init` | 跳过 `git init` |
| `--disable-gitignore` | 跳过 `.gitignore` 生成 |

**生成的模板（1.2.0+）：** `project new` 生成的模板内建 `[compile.profile.debug]`（`-g -O0` / `/Zi /Od`）与 `[compile.profile.release]`（`-O2 -DNDEBUG` / `/O2 /DNDEBUG`）两个 profile，并设置 `default_profile = "debug"`——裸 `ezmk build` 开箱即可调试，`ezmk build --profile release` 切换到优化构建。基准 `[compile].flags` 仅为警告标志（`-Wall -Wextra`）。**1.4.9+：** `release` profile 还默认启用 `export_objs = true`，`ezmk build --profile release` 会额外产出 `build/obj_files.zip`。

**按类型生成的源码模板（1.2.1+）：** `project new` 按 `--type` 差异化生成源码：

| `--type` | 生成物 |
|---|---|
| `executable`（默认） | `src/main.cpp`（Hello world 入口，不变） |
| `static` / `shared` | `include/<name>.hpp`（公共 API 示例）+ `src/<name>.cpp`（实现），**不生成 `main.cpp`** |
| `utils` | 无 C++ 代码，仅 `utils/` 目录（放 Lua 脚本） |

库模板的**文件名保留原始项目名**（`my-lib` → `include/my-lib.hpp` + `src/my-lib.cpp`），C++ **namespace 将 `-` / `.` / 空格替换为 `_`**（`my-lib` → `namespace my_lib`）；头文件用 `#pragma once` 保护。生成的 `ezmk.toml` 末尾还附带**注释掉的 `[test]` 示例节**（`# [test]` / `# framework` / `# dirs` / `# default_profile` / `# include_dirs` / `# link_targets`）——取消注释并填写后即可 `ezmk test`；纯注释对解析零影响，字段与 `[test]` 配置完全一致（含 1.2.0-dev.12 新字段，刻意不展示已弃用的 `flags`）。

**`watch` 专属标志：**

| 标志 | 用途 |
|---|---|
| `--no-build-on-start` | 跳过初始构建，等待文件首次变更 |
| `--run` / `-r` | **1.3.4+** 每次**成功**重建后阻塞运行产物；程序退出后 watch 恢复监听 |

**`watch --run`（1.3.4+）：** 每次成功重建后在 watcher 线程上**阻塞运行**新产物——程序运行期间天然暂停变更检测，退出后自动恢复（零进程管理）。非零退出只**警告**（watch 是持续循环）。仅适用于 `executable` 项目（`static`/`shared`/`utils` + `--run` → 启动报错）。**初始构建不运行**——首次运行发生在第一次变更之后。无 `--run` 时行为完全不变。Ctrl+C 与子进程同前台进程组一起终止（用户意图"全停"）。长驻程序（服务器/GUI）会暂停监听直到退出——按 Ctrl+C 停止。

**`watch --run -- <args>`（1.4.0-dev.5+）：** `--` 之后的参数在**每次**运行时透传给被监视的产物——`ezmk watch --run -- --verbose input.txt` 等价于 `./exe --verbose input.txt`。不带 `--` 时产物无参数运行（行为不变）。`--` 先终止 flag 解析（GNU 约定），因此参数本身可以 `-` 开头。

**watch 的健壮性语义（1.4.2）：**
- **失败不再"假死"**：底层监视线程因硬错误退出（或所有被监视目录都打不开）时，`ezmk watch` 会打印 `file watcher stopped unexpectedly; leaving watch mode` 并以 **exit 1** 退出，而不是继续空转（此前界面看起来仍在监视，实际已无任何监视）。成功停止（Ctrl+C）仍为 exit 0。
- **目录消失后可恢复**：运行期间被监视的目录被删除/重命名时，对应的内核监视会失效并**每 2 秒重试补挂**，目录恢复后自动重新生效（每个目录只警告一次）。
- **不因自己的产物触发重建**：`build/`、`.ezmk/` 以及 `.o` / `.d` / `.tmp` 产物被忽略，因此构建输出不会反过来触发新一轮构建。
- **递归监视（1.5.0-dev.12）**：Linux/macOS 现在监视整棵子树——现有子目录各建一个 watch，新增子目录由 2 秒 repair 周期补挂；隐藏目录与 `build/` 剪枝，不跟随目录符号链接。Windows 继续用 `ReadDirectoryChangesW` 子树监视。

**`install` 专属标志：**

| 标志 | 用途 |
|---|---|
| `--prefix <path>` | 覆盖 `[install].prefix` |
| `--dry-run` | 仅显示将要安装的内容，不实际复制 |
| `--no-headers` | 跳过头文件安装 |
| `--no-data` | 接受但当前**无任何效果**——数据文件安装尚未实现；实际只安装二进制、库与头文件 |

**`pack` 专属标志：**

| 标志 | 用途 |
|---|---|
| `--output <dir>` | 输出目录（默认 `.`）；任何项目类型都可用 |
| `--precompiled` | **1.2.5+** 产出预编译包（`include/` + `lib/` + 标记）而非默认的平台无关源码包——**仅 `type = "static"`** |
| `--format <tar.gz\|tgz\|zip>` | **1.3.5+** 归档格式（默认 `tar.gz`，行为不变；`zip` 走 vendored miniz）。**1.4.0-dev.5+** `tgz` 是 `tar.gz` 的大小写不敏感别名（解析时归一化，归档名仍为 `name-version.tar.gz`）。各格式内容逐文件等价（同一 stage 流程），均产出 `<archive>.sha256` 边车 |

> **`pack` 产出 `.sha256` 边车（1.3.5+）：** 每次成功打包写 `<archive>.sha256`（`<hash>  <filename>`，tar.gz 与 zip 统一）——纯新增文件，不影响既有消费。`.deb` / `.rpm` 明确不做（用 `fpm` + `ezmk project install --prefix <staging>` 配方）。

**`test` 专属标志：**

| 标志 | 用途 |
|---|---|
| `--framework` / `-f <catch2\|ezmk>` | 临时覆盖 `test.framework` |
| `--filter <pattern>` | 过滤测试名称（Catch2: 测试名；ezmk: **文件名子串**匹配，不支持通配符） |
| `--profile <name>` | **1.2.0-dev.12+** 临时覆盖 `test.default_profile`（与 `ezmk build --profile` 对称） |
| `--verbose` / `-V` | 打印测试构建的编译/链接命令与每个测试自身的 stdout。**不会**给 Catch2 传 `-s`，因此通过用例不会逐条列出 |
| `--report <格式>[:<路径>]` | **1.3.2+** 生成机器可读测试报告。格式 `junit`（缺省路径 `<项目根>/.ezmk/test-results/junit.xml`）；自定义相对 `<路径>` 按项目根解析。**Catch2** 额外接受任意 Catch2 reporter 名（`json`、`xml`、`sonarqube`…）——透传为 `-r <格式>::out=<文件>`，控制台摘要不受影响。**EZMK** 内置框架仅支持 `junit`（其他格式报错并提示改用 Catch2）。报告是附加产物，不改变测试退出码。`--filter` 与 `--report` 可组合（报告只含过滤后的用例）。`ezmk workspace test --report ...` 将标志透传给每个成员，各写各的报告文件 |

`ezmk run`（及其完整形式 `ezmk project run`）将 `--` 之后的所有内容传递给构建后的程序。

> **`test` 总是先构建（1.3.0+）：** `ezmk test` 总是先执行一次**增量构建**再收集/编译/运行测试——产物新鲜时开销趋近于零（仅一行提示 + 缓存命中）；这消除了「改了源码但旧产物仍在 → 测试跑旧代码」的陈旧产物陷阱。`utils` 类型项目无编译产物，跳过构建。

> **`pack --precompiled` 总是先构建（1.3.0+）：** `--precompiled` 生成预编译包前总是先执行一次**增量构建**，保证打包的是新鲜产物；打包前复核产物存在，构建异常不静默打包过期产物。默认源码包（平台无关、消费者侧编译）不触发构建。

---

## `workspace` — 批量管理项目集合（1.3.0+）

工作区（workspace）是**一个目录下若干独立项目（成员）的集合**：`ezmk-workspace.toml` 声明成员，`ezmk workspace build / test / clean` 批量管理；成员间可声明**单向非循环依赖**，构建时拓扑排序 + 并行 + 兄弟产物自动注入——覆盖最常见的 monorepo 形态：共享基础库 + 多个可执行文件。

| 命令 | 描述 |
|---|---|
| `ezmk workspace list` | 列出成员（名称 / 类型 / workspace 依赖），无效成员标注原因 |
| `ezmk workspace build [-j N] [--stop-on-error] [--member <name>...]` | 拓扑构建全部成员（依赖层先构建、同层并行） |
| `ezmk workspace test [-j N] [--stop-on-error] [--member <name>...] [--report <格式>[:<路径>]]` | 运行成员测试；无测试的成员跳过（不报错）。**1.3.2+** `--report` 透传给每个成员，各写各的报告文件 |
| `ezmk workspace watch [-j N] [--stop-on-error] [--member <name>...] [-r]` | **1.4.0-dev.5+** 监视**全部**成员，变更自动重建（成员级 watch；Ctrl+C 一起停止所有成员 watcher） |
| `ezmk workspace clean [--member <name>...]` | 按依赖逆序清理成员（与单项目 `ezmk clean` 语义一致：清缓存/临时目录，`build/` 产物保留） |
| `ezmk workspace scan [<dir>] [--dry-run] [-y]` | **1.4.0-dev.7+** 扫描目录树中的 ezmk 项目，创建或合并更新 `ezmk-workspace.toml`（现有项目一键采纳） |

配置文件为 **`ezmk-workspace.toml`**（独立于 `ezmk.toml`；根可同时是项目与工作区）：

```toml
[workspace]
name = "my-ws"                    # 可选
members = ["apps/tool-a", "apps/tool-b", "libs/strutil"]   # 必填，非空

[workspace.options]
default_jobs = 4                  # 可选，默认 0 = 自动（硬件并发）
stop_on_error = false             # 可选，默认 false
```

成员各自持有 `ezmk.toml`；声明兄弟依赖只需加一行（成员自己的配置零其他改动）：

```toml
[depends]
workspace = ["strutil"]           # 兄弟成员（末段或完整相对路径）
```

依赖约束：**单向非循环**（环 / 自环在配置期拒绝）+ 被依赖成员必须是 `type = "static"`（产物 `build/lib<name>.a` 复用）；无版本（开发中即改即用，版本/快照语义走包）。详见 [`project-config.md`](project-config.md) 的 `[depends]` 节。

**`-w` / `--workspace` 重定向（附在 `build` / `test` / `watch` / `clean` 上）：** `ezmk build -w` ≡ `ezmk workspace build`，`ezmk watch -w` ≡ `ezmk workspace watch`（从工作区内任意子目录自动向上定位工作区根）。**不是**「项目 + workspace 都构建」；不加 `-w` 的成员内 `ezmk build` 仍是单项目语义（只构建当前成员，注入**已存在**的兄弟产物）。

**`--member <name>` = 目标成员 + 依赖闭包：** 只构建指定成员及其**依赖**（依赖按拓扑先构建，保证产物新鲜）；`--member apps/tool-a` 与 `--member tool-a`（末段）等价。只想构建**单个成员、不构建闭包** → `cd <member> && ezmk build`。未知成员 → 报错。

**`--stop-on-error`（`build` / `test`）：** 首个失败发生后**停止派发新任务**——本层未启动的成员与所有后续层标记 `skipped`；已在运行的成员**自然结束、不 kill**。摘要含 succeeded / failed / skipped；任一失败退出码非零。不设该标志 → 全部成员跑完再汇总。`clean` **不支持**该标志（无依赖语义）。

**`workspace watch`（1.4.0-dev.5+）：** 在每个**选定成员**里并行跑 `ezmk watch`（成员级 watch——各成员保持自己的项目语义、增量缓存与输出），成员输出带 `[member]` 前缀聚合。选定成员的 watcher 同时启动、Ctrl+C 一起停止（每个成员 watch 自行处理 SIGINT）——自 1.4.2 起 `-j` **被接受但不限制 watch 并发**（watch 任务长驻，按成员各起一个线程；`-j` 仅仍出现在启动信息里）。`--member <name>` 选择目标成员 + 依赖闭包；`--run`/`-r` 只透传给 **executable** 成员（`static` 成员不带 `--run` watch——库无此语义）。**并发注意：** 依赖者重建时会读取被依赖成员的 `build/` 产物——被依赖成员重建期间，依赖者可能短暂读到半成品兄弟产物（下次重建自愈）。成员按拓扑序启动（依赖先）以缩小窗口；若因此偶发链接抖动，用 `--member` 只监视所需子集。

**`-j N` / `--jobs N`：** 层内并行任务数；优先级 `-j` > `[workspace.options].default_jobs` > 硬件并发。

**兄弟产物注入（成员自发现，零环境变量）：** 成员构建进程自行定位工作区、解析自身 `[depends] workspace`，注入 `-I <ws>/<m>/include`（存在才加）+ `-L <ws>/<m>/build -l<m>`（`lib<m>.a` 存在才加）——**不读取任何 `EZK_WS_*` 环境变量**，注入长度与工作区规模无关。注入 `-I` 进入编译签名：注入参数变化 → 依赖者自动重编。兄弟产物缺失（独立构建时）→ 提示「先 `ezmk workspace build`」后继续，链接失败会自然报错。

**增量语义：** 改库 `.cpp` → 库重编 + 依赖者**只重链接**；改库 `.h` → 依赖者**自动重编**（depfile 收录注入头）。无需手动 `clean`。

**纯容器根：** 目录只有 `ezmk-workspace.toml`、没有 `ezmk.toml` 时，`ezmk build` 会提示改用 `ezmk workspace build`（或 `ezmk build -w`）；根同时是项目时行为不变。

**`workspace scan`（1.4.0-dev.7+）：** 一键采纳现有目录树——递归扫描，把**含 `ezmk.toml` 的子目录**收集为成员并写入/更新 `ezmk-workspace.toml`，省去手写 `members`。要点：

- **定位**：`<dir>` 缺省为当前目录；若 `<dir>` 自身或向上存在 workspace 根，则以该根为扫描根（在成员子目录里执行 scan 也会更新根文件）；否则以 `<dir>` 为新根创建。
- **跳过规则**：隐藏目录（`.` 前缀，含 `.git`/`.ezmk`）**静默跳过**；**嵌套 workspace 根**（含自身 `ezmk-workspace.toml` 的整棵子树）与符号链接逃出根的目录会**打印跳过原因**；扫描根自身即使有 `ezmk.toml` 也不是成员。
- **写盘**：文件不存在 → 直接创建（`[workspace] members = [...]`）；**已存在 → 合并更新**——保留 `name` / `[workspace.options]` / 已有成员 / 注释，只追加缺失成员（路径去重、现有顺序保留），重扫即同步。已消失的成员**不会**被移除（移除是手工操作）。
- **确认**：合并前交互确认（[y/N]），`-y` 跳过；`--dry-run` 只预览不写盘。无成员时提示且不写盘。
- **简写**：`ws` → `workspace scan`。成员依赖（`[depends] workspace`）扫描**不自动推断**——是用户意图，采纳后手工声明。
- 示例：`ezmk ws`（当前目录生成）、`ezmk ws -y`（跳过确认合并）、`ezmk workspace scan some/dir --dry-run`（预览）。

---

## `pkg` — 管理包

| 命令 | 描述 |
|---|---|
| `ezmk pkg install [scope] [pkg-opts] <file\|url\|name>` | 安装包 |
| `ezmk pkg remove [scope] <name>` | 移除包 |
| `ezmk pkg search [scope] <name>` | 在已注册仓库中搜索 |
| `ezmk pkg info [scope] <name>` | 显示包详情 |
| `ezmk pkg list [scope]` | 列出已安装的包（0.2.3+） |
| `ezmk pkg update [scope] <name>` | 从仓库更新包（0.2.3+） |
| `ezmk pkg update [scope] --all` | 更新所有已安装的包（0.2.4+） |

**`install` 选项**（`-y` 自 1.4.2 起也被 `pkg update` 接受；`--sha256`、`--locked`、`--no-lock`、`--branch` 仍为 install 专属）：

| 标志 | 用途 |
|---|---|
| `--sha256 <hash>` | 安装前校验归档文件完整性 |
| `-y` / `--yes` | 跳过确认提示（非交互模式）——`pkg update` 同样接受 |
| `--locked` | 仅按现有 `ezmk.lock.json` 安装，不一致则报错（1.1.0+） |
| `--no-lock` | 跳过 `ezmk.lock.json` 生成（1.1.0+） |
| `--branch <ref>` | Git URL 源：克隆该分支/标签/提交（1.4.1+）——优先级高于 URL 的 `#<ref>` 片段 |

> **`pkg update`（1.4.2+）：** 接受 `-y` / `--yes` 以便无人值守更新；任一条目更新失败时退出码**非零**；`--all` 分别统计 已更新 / 已取消 / 失败（取消不计入已更新）。

**`install` 的源参数** 可以是本地文件/归档、本地目录、下载 URL、已注册仓库的**名称**，或 **git 仓库 URL**（1.4.1+）：`git@host:user/repo.git`、`git://host/repo.git`、`file:///path/repo.git`，或任意 `…repo.git` URL——可带 `#<ref>` 片段选择分支/标签/提交。git 源以 commit SHA 为指纹，`ezmk.lock.json` 记录 `source = "git"`（详见 [`pkg.md`](pkg.md)）。

**本地归档 `.sha256` 边车自动校验（1.4.0-dev.5+）：** 安装**本地**归档（`pkg install <file>.tar.gz`）且**未**显式给 `--sha256`（或 index 未提供哈希）时，若同目录存在 `<archive>.sha256` 边车（`ezmk project pack` 的产出格式 `<hash>  <filename>`），自动读取边车哈希并校验——`ezmk pkg install mylib-1.0.0.tar.gz` 免费获得完整完整性校验。优先级与安全：显式 `--sha256` / index.toml `sha256` 始终优先（边车只填空的期望哈希）；URL 安装**从不**信任伴生边车（只认显式 `--sha256`）；**缺失或格式非法**的边车（非 64 位十六进制）直接跳过校验，绝不阻断安装。

包格式和依赖解析参见 [`pkg.md`](pkg.md)。

---

## `repo` — 管理仓库

| 命令 | 描述 |
|---|---|
| `ezmk repo add [scope] <git_url\|path> [--name <n>] [--branch <b>] [--trust_level <no\|normal\|full>]` | 注册并克隆仓库 |
| `ezmk repo remove [scope] <name>` | 取消注册并删除缓存 |
| `ezmk repo update [scope] [<name>]` | `git pull` 刷新（省略 `<name>` 则刷新全部） |
| `ezmk repo list [scope]` | 列出已注册仓库 |
| `ezmk repo info [scope] <name>` | 显示仓库详情（包列表、版本） |

支持本地目录（`type = "local"`）。参见 [`repo.md`](repo.md)。

**官方默认仓库：** `install.sh` 会自动预注册官方仓库（用户作用域，`--name official`），使 `ezmk pkg install` 可直接按包名安装。设置 `EZMK_NO_DEFAULT_REPO=1` 可在安装时跳过此步骤。

> **为什么预注册官方仓库？** 这样用户安装完 `ezmk` 后无需先配置任何仓库，就能直接 `ezmk pkg install <name>` 按名安装。`EZMK_NO_DEFAULT_REPO=1` 供离线或自建仓库的场景跳过。

| URL | 目标 |
|-----|------|
| `https://github.com/3667808244/ezmk-repo.git` | GitHub（全球） |
| `https://gitee.com/egglzh/ezmk-repo.git` | Gitee 镜像（国内） |

手动注册（如果在安装时跳过，或需添加镜像作为备用）：

```bash
ezmk repo add -u https://github.com/3667808244/ezmk-repo.git --name official
ezmk repo update -u official
```

注册为用户作用域（`-u`），因此可通过 `ezmk repo remove -u official` 移除。

---

## `config` — 查看与编辑配置（1.5.5+）

| 命令 | 描述 |
|---|---|
| `ezmk config show [--user\|--global]` | 把有效合并的 TOML 配置输出到 stdout |
| `ezmk config edit [--user\|--global] [--editor=<command>]` | 用编辑器打开配置文件；文件缺失时先创建模板 |
| `ezmk config reset [--user\|--global] [--no_backup]` | 备份并删除配置文件，然后重建用户级模板 |

默认作用域为 `--user`，`--user` / `--global` 互斥。本组只管理标准用户级与全局级 `config.toml`，不读取项目 `ezmk.toml`；同时给出 `--config` / `--no-config` 会明确报错，避免编辑到错误的文件。

`show` 按内置默认 → 全局级 → 用户级合并；`--global` 只合并到全局层。输出不包含运行时覆盖（项目配置、命令行选项、`EZMK_CI_MODE` 等环境变量），但会列出全部键及其有效默认值。顺序稳定：先 `[settings]`（按文档/声明顺序），再 `[base_dir]`。输出为纯 TOML（无 ANSI 转义；`jsonl` 模式下也不会包成 JSON），适合管道与 diff。

`edit` 打开目标文件并把路径作为编辑器的唯一参数。文件缺失时会先写入全注释模板（用户级模板保持 0600 权限）。编辑器选择顺序：`--editor` → `EZMK_EDITOR` → 仅 Linux/macOS 的 `VISUAL`、`EDITOR` → `[settings].editor` → 平台候选清单（Linux：`nano`、`nvim`、`vim`、`vi`、`micro`、`hx`、`emacs`；Windows：`edit`、`nvim`、`nano`、`vim`、`vi`、`micro`、`notepad`）。`--editor` 只接受单个命令名或路径，不拆分参数；含空白且不是已存在的可执行路径会被拒绝（需要额外参数请用包装脚本）。CI 模式生效时（`[settings].ci_mode` 或 `EZMK_CI_MODE` 不为 `off`），`edit` 只打印目标路径并返回 0，不建文件、不启动编辑器。编辑器非零退出码会原样返回。

`reset` 先把现有文件复制到同目录下的 `config.toml.bak.YYYYMMDD-HHMMSS`（UTC；同名时追加数字后缀，不覆盖旧备份），然后删除并在 `--user` 下重建全注释模板；`--global` 只删除全局级文件。全局文件不存在时提示无需重置并返回 0；用户级文件不存在时创建模板。`--no_backup` 跳过备份。不会触碰项目配置、已安装包、仓库或缓存。

---

## `utils` — 基于 Lua 的工具（0.2.0+）

| 命令 | 描述 |
|---|---|
| `ezmk utils <name> [args...]` | 运行已安装 `type = "utils"` 包中的 Lua 工具 |

`<name>` 之后的所有内容透传给工具。工具按 project → user → global 作用域查找。

## `example` — 内置示例（1.2.3+）

| 命令 | 描述 |
|---|---|
| `ezmk example` / `ezmk example list` | 列出全部内置示例（名称 + 一句话说明） |
| `ezmk example <name> [-o <dir>]` | 生成示例到 `./<name>/`（或 `<dir>/<name>/`） |

内置 6 个示例（hello / greeter / with-packages / with-tests / with-hooks / cmake-interop），
与教程章节一一对应，内容随二进制同版本（构建期从仓库 `res/examples/` 源目录嵌入）——
**离线可用**。示例生成后即为完整可构建项目：`cd <name> && ezmk build`。其中两个示例声明了
包依赖——`with-packages`（`fmt`）与 `with-tests`（`catch2`）——首次构建会安装依赖、需要联网；
`hello`、`greeter`、`with-hooks`、`cmake-interop` 无依赖。示例名**未知**会报错并列出可用项；
目标目录**已存在**会报错并给出该路径。示例索引见仓库 `res/examples/README.md`。

### 官方工具（`ezmk-official-utils` 包，1.1.0+）

安装脚本自动预装 `ezmk-official-utils` 包（全局作用域），提供以下工具：

| 命令 | 描述 |
|---|---|
| `ezmk utils cc [--output <path>]` | 生成 `compile_commands.json`（clangd 兼容）——**自 1.2.0 起弃用**，请用 `ezmk project cc`（2.0.0 移除） |
| `ezmk utils link add <name> <path>` | 添加 `.ezmk/links.json` 链接 |
| `ezmk utils link remove <name>` | 删除链接 |
| `ezmk utils link list` | 列出所有链接 |
| `ezmk utils link show <name>` | 查看链接详情 |
| `ezmk utils gen-build-package [--output <dir>] [--name <name>]` | 生成自包含构建包 `.tar.gz` |

手动安装：`ezmk pkg install -g ezmk-official-utils -y`

### `.ezmk/links.json` 与 `@link:` 语法（1.1.0+）

项目根目录下的 `.ezmk/links.json` 定义跨目录链接映射（名称 → 相对路径），用于多项目共享源文件。在 `ezmk.toml` 中通过 `@link:<name>` 语法引用：

```toml
[compile]
src_dirs = ["src", "@link:shared/src"]
include_dirs = ["include", "@link:shared/include"]
```

支持链式解析（A→B→C，深度限制 10 层）和循环检测。链接值仅支持相对路径（保证项目可移植性）。

> **为什么只支持相对路径？** 链接可能指向项目根目录之外，绝对路径会把机器特定的位置写进配置，项目被共享或迁移时就不可移植。深度限制与循环检测用于拦截配置错误的链接链。

插件 API 参见 [`utils.md`](utils.md)。

---

## `version` · `help`

| 命令 | 描述 |
|---|---|
| `ezmk version` / `-V` / `--version` / `v` | 显示版本信息 |
| `ezmk help` / `-h` / `--help` / `h` | 显示使用帮助 |
| `ezmk help --all` | 输出完整命令与选项参考 |

**帮助分层（1.5.6+）：** 默认 `ezmk help` 是快捷页，只列常用命令、全局命令、命令组名和全局选项。命令组帮助使用组自己的 help 命令——例如 `ezmk project help`（另有 `ezmk pkg help`、`ezmk repo help`、`ezmk workspace help`、`ezmk config help`；同位置的 `--help`/`-h` 等价）。`ezmk help --all` 输出完整参考；`help` 后其他参数会报错。

---

## 作用域标志

| 标志 | 作用域 | 安装路径 |
|---|---|---|
| `-p` | 项目 | `<project>/.ezmk/pkg/` |
| `-u` | 用户 | `~/.local/ezmk/pkg/`（Unix）· `%LOCALAPPDATA%\ezmk\pkg\`（Windows） |
| `-g` | 全局 | `<ezmk_install_dir>/pkg/` |

`pkg install` 和 `repo add` 只接受**一个**作用域标志，未指定时缺省为**项目作用域**。其他命令接受组合标志，如 `-pug`（等价于 `-p -u -g`），未指定时缺省为**三个作用域全选**——`ezmk pkg list` 不带标志会列出 项目 + 用户 + 全局。

> **为什么 `install`/`add` 只接受一个作用域？** 它们会把包/仓库写入某个具体位置（project / user / global），目标必须唯一明确。而 `list` / `info` / `search` 是只读查询，可以跨作用域聚合，所以允许 `-pug` 组合。

---

## 命令简写（0.2.6+）

简写仅在命令位置（`argv[1]`）生效；`ezmk project pn` 仍为未知子命令。简写仅为输入便利，**不属于** zsh 补全。

> **为什么只作用于命令位置且不属于补全？** 简写只是交互输入时的便利；限定在 `argv[1]` 可避免与子命令命名空间冲突。补全列表展示规范完整命令，保持可发现性，也不至于翻倍膨胀。

| 简写 | 展开为 | 简写 | 展开为 | 简写 | 展开为 |
|---|---|---|---|---|---|
| `pn` | `project new` | `ki` | `pkg install` | `ra` | `repo add` |
| `pb` | `project build` | `kr` | `pkg remove` | `rr` | `repo remove` |
| `pr` | `project run` | `ks` | `pkg search` | `rl` | `repo list` |
| `pc` | `project clean` | `kn` | `pkg info` | `ru` | `repo update` |
| `pi` | `project install` | `kl` | `pkg list` | `ri` | `repo info` |
| `pw` | `project watch` | `ku` | `pkg update` | | |
| `pp` | `project pack` | | | | |
| `pt` | `project test` | | | | |
| `wl` | `workspace list`（1.3.3+） | `wc` | `workspace clean`（1.3.3+） | | |
| `wb` | `workspace build`（1.3.3+） | `ww` | `workspace watch`（1.4.0-dev.5+） | | |
| `wt` | `workspace test`（1.3.3+） | `ws` | `workspace scan`（1.4.0-dev.7+） | | |
| `u` | `utils` | | | `h` / `v` | `help` / `version` |

> **workspace 简写（1.3.3+）：** `wl`/`wb`/`wt`/`wc`（以及 1.4.0-dev.5+ 的 `ww`、1.4.0-dev.7+ 的 `ws`）在命令位置展开，与 p/k/r 简写完全一致（`ezmk wb` ≡ `ezmk workspace build`；`ezmk workspace wb` 仍为未知子命令）。与 `-w` 重定向 flag（build/test/watch/clean 的**参数位**选项）正交。`w` 单字母与 `example` 组**刻意不做**简写——见 1.3.3 计划。

---

## 选项语法（GNU 约定）

- **长选项：** `--flag=value` 和 `--flag value` 等价。
- **短选项合并：** `-pug` 等价于 `-p -u -g`。
- **附带值：** `-j4` 等价于 `-j 4`。
- **交错排列：** 选项和位置参数可自由混合。
- **`--` 终止符：** `--` 之后的所有内容均为位置参数（透传给 `utils` 和 `project run`）。

---

## 全局选项

以下选项可出现在任何命令中，并在各命令解析之前处理。

### `--color=<mode>`（0.2.6+）

| 模式 | 别名 | 行为 |
|---|---|---|
| `always` | `enable` / `on` / `16colors` / `256colors` / `truecolor` | 强制彩色输出（同时启用在旧版 Windows 终端上的 VT100 支持） |
| `auto` | `default` | 仅在交互终端输出彩色（**默认**） |
| `never` | `disable` / `off` | 禁用彩色输出 |

选项值不区分大小写。`--color=always` 和 `--color always` 均接受。显式指定 `always` / `never` 会覆盖 `NO_COLOR`；仅 `auto` 遵守 `NO_COLOR`（行为与 git/ls 对齐）。`--` 之后的 token 保持原样以用于透传。

> **为什么只有 `auto` 遵守 `NO_COLOR`？** 显式指定 `--color=always|never` 比环境变量的意图更强，应优先（与 git/ls 行为一致）；`auto` 才是让环境变量生效的模式。

### `--config <file>` / `--no-config`（1.5.0+）

`--config <file>` 用指定文件替换**用户级** `config.toml`（全局级仍生效）；文件不存在会直接报错。`--no-config` 跳过全局级与用户级两层，使用内置默认值。两者互斥。

### `--lang <tag>`（1.5.0+）

覆盖本次调用的界面语言，优先级高于 `EZMK_LANG` 与 `[settings].natural_language`。**无效/未内置的标签会被忽略**，继续按 `EZMK_LANG` → `[settings].natural_language` → 系统语言回退；全部缺失时英文兜底。

---

## 环境变量

| 变量 | 作用范围 | 用途 |
|---|---|---|
| `EZMK_LANG` | 运行时 | 界面语言（`en` / `zh` / 变体标签如 `zh-TW`，1.3.0+），覆盖系统检测（`src/common/i18n/i18n.cpp`） |
| `EZMK_CI_MODE` | 运行时 | CI 模式：`off` / `normal` / `jsonl`（大小写不敏感），覆盖 `[settings].ci_mode`；未设置时回退到该配置。`normal` 拒绝隐式确认；`jsonl` 额外把每条日志输出为单行 JSON（1.5.1+） |
| `EZMK_GLOBAL_CONFIG_DIR` | 运行时 | 全局级 `config.toml` 所在目录（默认 `/etc/ezmk` / `C:\.ezmk\config`，1.5.0+） |
| `EZMK_USER_CONFIG_DIR` | 运行时 | 用户级 `config.toml` 所在目录（默认 `$XDG_CONFIG_HOME/ezmk` / `%USERPROFILE%\.ezmk\config`，1.5.0+） |
| `XDG_CONFIG_HOME` | 运行时 | Unix 用户级配置默认根目录（1.5.0+） |
| `NO_COLOR` | 运行时 | 禁用彩色输出（仅 `--color=auto` 时遵守）（`src/common/util.cpp`） |
| `CXX` / `CC` | 运行时 + 构建 | 覆盖编译器检测（0.1.8+） |
| `EZMK_TOOLCHAIN` | 运行时 + 构建 | 强制选择工具链：`gcc` / `clang` / `msvc`（1.4.7+）；不设置=自动（GCC/Clang 优先，MSVC 回退）（`src/common/build/toolchain.cpp`） |
| `CXXFLAGS` | 构建 | 额外编译器标志，由 `build.sh` 透传 |
| `SOURCE_DATE_EPOCH` | 构建 | `[compile] deterministic = true` 时的确定性构建时间戳。优先级：`[compile].source_date_epoch` → 本变量 → git HEAD 提交时间 → `ezmk.toml` mtime（`src/common/build/cache.cpp`） |
| `EDITOR` / `VISUAL` | 运行时 | 审查**旧式 shell** 安装钩子时打开的编辑器（受 `[utils.permissions]` 门控的 Lua 钩子从不打开；`-y` 完全跳过编辑器）。在 Unix 上也是 `ezmk config edit` 的后备编辑器（次于 `EZMK_EDITOR`） |
| `EZMK_EDITOR` | 运行时 | `ezmk config edit` 优先级最高的环境变量编辑器（次于 `--editor`，先于 `VISUAL`/`EDITOR`）；只接受单个命令名或路径，不拆参数（1.5.5+） |
| `EZMK_VERSION` | 构建 | 编译进二进制的版本字符串（`build.sh`） |
| `PREFIX` | 安装 | 安装前缀；二进制安装至 `$PREFIX/bin`（默认 `$HOME/.local`）（`install.sh`） |
| `EZMK_REF` | 安装 | 要构建的 git tag/分支/提交（`install.sh`） |
| `EZMK_NO_COMPLETIONS` | 安装 | 设为 `1` 跳过 zsh 补全安装（`install.sh`） |
| `EZMK_NO_MAN` | 安装 | 设为 `1` 跳过手册页安装（`install.sh`） |
| `EZMK_NO_DEFAULT_REPO` | 安装 | 设为 `1` 跳过官方仓库预注册（`install.sh`） |
| `EZMK_TEST_BIN` | 测试 | 集成测试使用的 `ezmk` 二进制路径（默认 `build/ezmk[.exe]`） |

**界面语言变体（1.3.0+）：** `EZMK_LANG` 接受 BCP 47 风格标签并归一化——`zh_CN` / `zh-CN` / `zh_CN.UTF-8` / 大小写混合统一为规范形（如 `zh-CN`）。变体标签（如 `zh-TW`）命中对应变体文案（`res/locale/zh-TW.json`），未转写的键**继承**基础语言；回退链为 **变体 → 基础语言 → 英文**，任一环节缺失静默降级，永不出现 `{???}`。未设置时系统检测（Windows 区域 / POSIX `$LANG`）同样走标签归一化——`zh-TW` 系统自动使用繁体。

---

## 相关文档

- [`project-config.md`](project-config.md) — 完整的 `ezmk.toml` 规范
- [`pkg.md`](pkg.md) — 包格式与管理
- [`repo.md`](repo.md) — 仓库系统
- [`utils.md`](utils.md) — Lua 插件 API
- [`cache.md`](cache.md) — 构建缓存算法
- [`safety.md`](safety.md) — 安全模型（确认机制、sha256、sandbox）
