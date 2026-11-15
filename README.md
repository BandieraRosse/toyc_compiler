# Toyc

[English](README_en.md)

正在扩展 Linux x64／Windows x64 双平台。Windows 五工具已支持原生三轮自举，默认用户包携带收敛的 Toyc 自编译工具及 PE 示例；最小用户库、Shell、构建与验证见 [双平台说明](docs/windows.md)。Windows 产物内部采用 Toyc LP64／SysV ABI，不承诺 MSVC 对象兼容；完整 Tinylibc 和 Cscript 的 Windows 移植仍待推进。

Toyc 是一个面向 Linux x86_64 的小型、自托管 C 工具链，源自
[Tinylibc](https://github.com/WHU-SC7/Tinylibc) 和 ToyCCompiler。工具链自身不链接
libc，运行时直接使用 Linux 系统调用；仓库同时包含 Tinylibc、示例程序和一个小型
GPT-2 实现。

当前 `main` 主线恢复到游戏开发前的库与应用基线，并保留全部最新编译器源码。
已实现由 Toyc 编译的 Cscript 脚本解释器初版，支持音乐播放和声音 Shell；文件操作与输入待扩展。
维护入口见 [docs/README.md](docs/README.md)，来源与验证边界见[基线记录](docs/baseline.md)。

## 工具链

| 程序 | 用途 |
|---|---|
| `toyc` | C 源码 → ELF64 目标文件 |
| `toyas` | x86_64 汇编 → ELF64 目标文件 |
| `toyld` | 目标文件/归档 → 静态可执行文件 |
| `toyar` | ar 归档创建、查看与提取 |
| `toypp` | 独立预处理器（可选目标） |

## 构建

需要 Linux x86_64、GNU make、GCC 和 GNU binutils（`as`、`ld`、`ar`）。默认构建
由 GCC/binutils 生成工具链；`self-*` 目标才使用生成的 Toyc。

```sh
make                    # build/{toyc,toyas,toyld,toyar}
make build/toypp        # 可选：构建独立预处理器
make self-lib           # 用 build/toyc 构建 Tinylibc
make self-app           # 用 build/toyc 构建全部应用
make clean              # 删除 build/ 和 tmp/
```

也可使用 `make lib`、`make app` 或 `make app-<name>` 由 GCC 构建库、全部应用或单个
应用；`make self-app-<name>` 是对应的自托管构建。

Cscript 构建与演示：

```sh
make app-cscript         # build/cscript 和 build/mp3_player
make self-app-cscript    # build/cscript_self
make test-cscript        # GCC/Toyc 两种构建，需 Python 3、Bash 和 PTY
build/cscript examples/cscript/sound-shell.cs
```

演示已附带 `success.mp3`（Man!）、`failed.mp3`（What can I say?）。运行后输入 `true`、`false` 听不同
提示音，`exit` 返回原 Shell。完整语法和行为边界见 [Cscript 文档](docs/cscript.md)。
`test-cscript` 为单独目标，不包含在 `test-all` 中。

2026-11-10 在 Debian WSL x86_64 验证：Cscript 的 GCC/Toyc 构建各通过 29 项测试；
`make test-lib` 编译 30/30、功能套件 12/12。两种解释器调用真实 MP3 播放器，经
WSL/PulseAudio 输出两段短提示音均返回成功；听感仍需人工确认。

`bootstrap/` 保存版本控制内的种子二进制。它们用于阶段性的自举检查，不参与默认
`make`，而且可能落后于源码：

```sh
make update-bootstrap       # 有意更新种子；会修改跟踪的二进制
./bootstrap-selfhost.sh     # 种子 → stage 2，并运行自包含测试
./bootstrap-to-10.sh        # 验证 stage 2…10 字节级收敛
```

## 测试

```sh
make test               # 常规编译/运行测试
make test-selfhost      # 无 toyc_rt 的自包含测试
make test-source        # 编译器源码级测试
make test-lib           # 库编译和功能测试
make test-error         # 诊断测试
make test-toyld         # 使用 toyld 的链接/运行测试
make test-toyar         # 归档器测试
make test-toyld-archive # 归档链接测试
make test-toyld-self    # toyld 两阶段字节一致性
make test-llm           # 29 个 GPT-2 数值/前向传播测试
make test-llm-qwen2     # Qwen2 算子、checkpoint 和单 token 前向测试
make test-all           # 核心聚合目标；不包含 test-toyld 和 test-llm
```

Qwen2.5 推理器可直接读取 Hugging Face 的单文件 `model.safetensors`，支持 BF16
和 F32 权重。旧的 FP32 导出目标仍保留用于格式兼容和调试：

```sh
make export-qwen2 \
  QWEN2_MODEL_DIR=/path/to/Qwen2.5-0.5B-Instruct \
  QWEN2_CHECKPOINT=llm/models/qwen2.5-0.5b-instruct/model-f32.bin
```

只需下载标准 Hugging Face 模型文件，不需要安装 Python 包：

```sh
make download-qwen2
make llm-qwen2
./build/llm-qwen2 \
  --model llm/models/qwen2.5-0.5b-instruct \
  --prompt "你好，请介绍一下自己。" --steps 32 --context 2048
```

C 端直接解析 `config.json`、`tokenizer.json` 和单文件 `model.safetensors`，执行
byte-level BPE prompt 编码、UTF-8 token 解码、采样和 KV-cache 推理。
使用 ModelScope 的 Qwen2.5-0.5B-Instruct 实测时，C 与 PyTorch 参考实现的
最后位置 logits argmax 和 top-10 完全一致，最大绝对误差约为 `5.01e-5`；greedy
生成可正常输出中文并连续推进 KV cache。

`make test-self-app` 只测试已经存在的 `build/*_self`，因此应先运行
`make self-app`；否则缺少的程序会被跳过。

### 2026-07-31 实测

以下是恢复基线携带的历史结果，不代表当前分支；当前验证见[基线记录](docs/baseline.md)。当时在受限容器中：

- `make test`：58/58；`make test-source`：8/8；`make test-error`：16/16。
- `make test-toyar`：5/5；`make test-toyld-archive`：2/2；
  `make test-toyld-self`：两阶段字节一致。
- `make test-llm`：29/29。
- `make test-selfhost` 和 `make test-toyld`：均为 40/42。两个用例调用根目录路径上的
  `renameat2`，容器返回 `EROFS`，而测试固定期待 `ENOENT`；这是环境相关的断言差异。
- `make test-lib`：编译 29/29，功能 11/12。`procfs` 套件读取容器 PID 1 时得到
  `starttime=0`，其余 19/20 个断言通过。

当时的 `make test-all` 在 `test-selfhost` 处停止；当前分支已迁入相关环境断言适配。

## 目录

```text
compiler/        编译器、汇编器、链接器、归档器与运行时
compiler-tests/  编译器、链接器和 Tinylibc 测试
include/         Toyc/Tinylibc 头文件
lib/             Tinylibc 源码
app/             示例与自托管应用
llm/             GPT-2、Qwen2 推理实现与共享数值基础设施
bootstrap/       版本控制内的自举种子
```

更细的语言特性记录见 [toyc-c-features.md](toyc-c-features.md)，种子说明见
[bootstrap/README.md](bootstrap/README.md)。

### WSL 音乐播放

`make self-app-mp3_player` 后运行 `./build/mp3_player_self Godknows.mp3`。
播放器检测 `WSL_DISTRO_NAME` 或 `WSL_INTEROP`，自动将自行解码的 S16_LE PCM
通过管道交给 `/usr/bin/paplay`，需要 WSLg 音频服务及 `pulseaudio-utils`。
`PULSE_SERVER` 由 WSLg 环境提供；指定 PCM 设备参数时仍使用 ALSA。
