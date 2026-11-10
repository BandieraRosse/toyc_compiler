# Cscript 初版

Cscript 是由 C 实现、可用 Toyc 编译的 Linux x86_64 AST 解释器，脚本后缀为 `.cs`。
初版围绕两个演示：播放 MP3，以及启动一个按命令退出码播放不同提示音的 Bash。

## 构建与演示

在 Linux 或 WSL 中，从仓库根目录执行：

```sh
make app-cscript            # build/cscript，同时构建 build/mp3_player
make self-app-cscript       # build/cscript_self，解释器与库使用 Toyc 构建
make test-cscript           # 两种构建的自动回归，需要 Python 3、Bash 和 PTY
```

两种解释器默认都调用自身所在目录下的 `mp3_player`。这个播放器由 GCC 构建；若要
单独验证 Toyc 播放器，可运行 `make self-app-mp3_player`，并通过 `CSCRIPT_PLAYER`
显式指定。解释器本身仍为 freestanding Tinylibc 应用，不链接宿主 libc。
WSL 音频沿用播放器已有的 `paplay`/WSLg 路径。

单曲演示：将自己的 MP3 放到 `examples/cscript/song.mp3`，执行：

```sh
build/cscript examples/cscript/play.cs
```

声音 Shell 已附带成功音效 Man!（`examples/cscript/success.mp3`）和
失败音效 What can I say?（`examples/cscript/failed.mp3`），执行：

```sh
build/cscript examples/cscript/sound-shell.cs
# 在启动的 Bash 提示符中依次输入：
true
false
exit
```

`true` 对应成功音，`false` 对应失败音。输入 `exit` 返回启动脚本的原 Shell。
相对音频路径始终以脚本所在目录为基准，因此在声音 Shell 内 `cd` 不影响音效定位。
MP3 属于用户提供的资源，不随源码保存。

## 脚本示例

```text
fn command_finished(code) {
    if code == 0 {
        play("success.mp3")
    } else {
        play("failed.mp3")
    }
}

print("声音 Shell 已启动，输入 exit 退出")
let code = shell(command_finished)
print("Bash 已退出：", code)
```

## 语言范围

- 值：64 位整数、布尔、UTF-8 字符串、`null`、函数引用。
- 语句：`let`、赋值、`if/else`、`while`、`fn`、`return` 和块。
- 表达式：调用、括号、`+ - * / %`、`== != < <= > >=`、一元 `- !`。
- 注释为 `//`；分号可省略，换行一般视为空白。无返回值时使用 `return;`。
- 字符串使用双引号，支持 `\n`、`\r`、`\t`、`\"`、`\\`，不支持跨行字符串。
- 块和函数有局部作用域；赋值查找最近的已有变量。函数只能在顶层声明，调用时
  可访问全局变量和自身参数；支持递归和函数引用，不支持闭包。声明执行后才能使用。
- 条件中，`null`、零、`false` 和空字符串为假，其余值为真。相等比较要求同类型。
- 整数加减乘和取负按 64 位回绕；除零和有符号除法溢出报告错误。

暂不支持浮点、列表、字典、字符串拼接、模块、文件 API、通用进程 API 或音频控制。
这些是后续工作，不应从 Toyc 的 C 特性支持情况推断为 Cscript 已支持。

## 内置函数

| 函数 | 行为 |
| --- | --- |
| `print(...)` | 空格分隔输出参数，末尾换行；返回 `null` |
| `play(path)` | 同步调用播放器，成功返回 `true`，失败输出诊断并返回 `false` |
| `shell(callback)` | 启动交互式 Bash，回调接收一个整数退出码；Bash 退出后返回其退出码 |

参数数量和类型不符合要求时，属于脚本运行时错误。解释器输出文件、行列和调用位置，
以状态 1 退出；正常执行完毕为 0。`shell()` 的非零返回值不会自动变成解释器退出码。
独立播放时 Ctrl+C 终止播放，解释器返回 130。

`CSCRIPT_PLAYER=/absolute/path/to/player` 可替换播放器。解释器直接通过 `execve`
传递一个音频文件参数，不做 Shell 字符串拼接，也不从 `PATH` 搜索播放器。该接口
同时供无音频设备的自动测试使用。

## Bash 会话语义

`shell()` 启动 `/bin/bash --noprofile --rcfile ... -i`，要求真实终端或 PTY。
启动时先加载可读的 `~/.bashrc`，再追加 Cscript 设置；保留用户提示符、别名和颜色配置。
不加载登录 profile，不修改 `.bashrc` 文件或父 Shell 的配置。
钩子加入 `PROMPT_COMMAND` 数组首位，兼容原有字符串或数组配置；先捕获命令退出码，
再执行用户已有钩子。首次提示符不通知；用户钩子仍按 Bash 原有语义执行。
启动配置经继承管道读取，不创建临时启动文件；fd 9 保留作通知通道，请勿重定向或关闭。

Bash 与解释器并行运行：同步播放只阻塞解释器回调，终端仍可输入。回调依次执行，
一批通知合并为最新状态；管道写端非阻塞，极端高频事件可能丢弃。它适合短提示音，
不保证逐条命令的审计完整性。声音 Shell 内播放器标准输出重定向到 `/dev/null`，避免普通播放日志覆盖提示符；
独立 `play()` 保留输出。回调中的 `print` 和标准错误诊断仍可能在提示符后出现。

`false; true` 的最终状态为 0；管道遵循 Bash 自身配置；后台任务结束不单独通知；
直接 `exit` 不产生下一次提示符，因此不播放退出音。Ctrl+C 产生的非零状态也会
进入失败分支。支持正常前台命令、Ctrl+C、Ctrl+Z 和 `fg`。

一个解释器只允许一个活动 Bash 会话，不支持在回调中嵌套 `shell()`。播放失败可以
继续使用 Bash；脚本运行时错误会终止会话。Bash 退出时停止尚未结束的播放器及其
同组子进程，回收 Bash 并恢复终端前台进程组。

## 实现边界

- `app/cscript/main.c`：加载源码、路径和 AST 内存生命周期。
- `parse.c`：词法分析、递归下降语法分析与 AST。
- `eval.c`：值、作用域、函数调用、语句求值和内置函数参数检查。
- `audio.c`：播放器进程、等待和中止清理。
- `shell.c`：Bash 启动配置、通知协议与终端控制。
- `app/cscript.c`：将组件合并到单个翻译单元，适配现有 App 构建规则。

源码限制小于 1 MiB；AST/字符串分配次数限制 16384；参数最多 16 个；每层作用域
最多 256 个名字；解析嵌套、调用深度与求值步数都有上限。每次 Shell 回调重新计算
步数预算。运行期间无字符串构造操作，局部值随栈帧释放，打印缓冲立即释放；AST 和
字面量统一在解释器退出时释放。初版不需要 GC。

中断清理依赖 `lib/core/sig_restore.S` 的信号返回入口：必须直接执行 `rt_sigreturn`，
不能带 C 函数栈帧。这是为本次中断行为单独修复的 Tinylibc 问题。

自动测试使用假播放器检验路径、退出状态、清理，并通过 PTY 启动真正的 Bash；
不以测试通过代替音频实机听感验收。
