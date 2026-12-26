# 2. 你的第一个项目

## 脚手架

```bash
$ ezmk project new hello
$ cd hello
```

这会创建：

```
hello/
  ezmk.toml        # 项目配置
  src/
    main.cpp       # 一个 "Hello world!" 入口文件
  include/         # 你的头文件放在这里
  .gitignore
  .git/            # 已初始化的 git 仓库
```

> 使用 `--disable-git-init` / `--disable-gitignore` 可以跳过 git 或 `.gitignore` 的生成。
> 使用 `--type static|shared|utils` 可以选择不同的项目类型（默认为 `executable`）。

> **库项目模板（1.2.1+）：** `--type static` / `--type shared` 不会生成 `main.cpp`，
> 而是生成库骨架 `include/<name>.hpp`（示例公共 API）+ `src/<name>.cpp`（实现），
> 开箱即可 `ezmk build` 编译归档；`--type utils` 不生成任何 C++ 代码，只有 `utils/` 目录放 Lua 脚本。

生成的 `src/main.cpp`：

```cpp
#include <iostream>

int main(int argc, char **argv){
    std::cout << "Hello world!" << std::endl;
    return 0;
}
```

## 构建

```bash
$ ezmk build
[ezmk] Building hello (executable, C++17)...
[ezmk]   0 cached, 1 compiled
[ezmk]   Linking hello...
[ezmk] Build successful: build/hello
```

> `ezmk build` 等价于 `ezmk project build`——按你的喜好选择。

`ezmk` 编译 `src/` 下的所有源文件，将它们链接，然后将可执行文件输出到
`build/`。（在 Windows/MSYS2 上，二进制文件是 `hello.exe`。）

## 运行

```bash
$ ezmk run
[ezmk] Building hello (executable, C++17)...
[ezmk]   1 cached, 0 compiled
[ezmk]   Linking hello...
[ezmk] Build successful: build/hello
[ezmk] Running hello...
Hello world!
```

`run` 会先构建（如果需要的话），然后执行。在 `--` 之后可以传递参数给*你的*程序：

```bash
$ ezmk run -- --name world
```

`--` 之后的所有内容都会直接传给你的程序，而不是传给 `ezmk`。

## 命令简写

除 `example` 外，每个命令都有两字母的别名：

```bash
$ ezmk pn hello     # project new
$ ezmk pb           # project build
$ ezmk pr           # project run
$ ezmk pc           # project clean
```

大多数 `project` 操作也提供**顶层别名**（`ezmk build`、`ezmk run`、`ezmk clean`、…）——标志相同，输入更短。完整列表参见 [CLI 参考](../../../online/zh/cli.md#顶层别名110)。

> 💡 想直接跑完整示例？运行 `ezmk example hello` 生成到当前目录（示例列表见 [`res/examples/README.md`](../../../../res/examples/README.md)）。

下一步：[理解 `ezmk.toml` →](03-config.md)
