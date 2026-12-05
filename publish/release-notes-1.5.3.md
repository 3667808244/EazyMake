# EazyMake 1.5.3 — src_dirs / include_dirs glob

1.5.3 是 1.5.2 之后的补丁版本：`[compile].src_dirs` / `include_dirs`（以及 `[test].dirs`）支持受控 glob，同时保持字面目录与旧 `/**` 语义不变。

### 重点

- **glob 语法**：`*` / `?` / `**` / `[]`，相对项目/包根；`**` 必须是完整路径段；支持反斜杠转义。
- **src_dirs**：匹配目录→收集直接子源文件；匹配文件→按扩展名收录；排序/去重。
- **include_dirs**：glob 只接受目录；匹配文件告警跳过；缺失字面条目告警跳过。
- **test.dirs**：复用同一展开器。
- **剪枝/上限**：hidden/`build`/目录符号链接剪枝；单次展开上限 100,000。
- **子系统**：pack 对 glob 复制展开后的源文件；export 输出显式文件列表；compile_commands/workspace 复用同一路径；缓存签名纳入展开 include。

### 兼容性

- 字面目录、旧 `/**`、`src_dirs = []` 报错、`include_dirs = []` 回落等语义不变。
- 含 `*` / `?` / `**` / `[]` 的条目从字面目录名变为 glob；真实名字含这些字符时需转义。
- 非法模式（不配对 `[`、`a**`、`..` 逃逸）在配置解析期报错。
- 默认仍为 `src_dirs = ["src"]` 的 flat 扫描；2.0.0 的默认递归化不在此版。

### 已知限制

- glob 不提供 brace 展开与 `!` 否定；需要时写多个条目。
- 单次展开超过 100,000 个匹配会直接报错。
- 旧 `src_dirs` 字面条目的“整棵子树”打包行为保持不变；glob 条目只复制展开后的源文件。

### 测试

- 全量 test-all（`EZMK_TEST_OFFLINE=1`）：**1256 用例 / 8052 断言 / 8 跳过 / 0 失败**；CI run `47511005483` 全绿（Ubuntu test-all / Windows unit / man / zsh）。
- `check_i18n`（432 键）、`check_man_sync`、`check_config_docs`、groff 全绿。

**安装**：install.sh（Linux/macOS）、install.ps1（Windows）、winget install EazyMake.EazyMake、brew install 3667808244/eazymake/ezmk、publish/arch/PKGBUILD（Arch/MSYS2）。

**完整变更**：见 CHANGES.md 的 1.5.3 节；设计与执行计划见 plans/1.5.x/1.5.3.md。
