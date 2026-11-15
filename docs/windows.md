# 双平台工具链与用户程序原型

> 状态：Windows x64 三轮自举可收敛；Linux x64 保留原有静态工具链

目标是实用的 C99 附近能力，按实际程序补缺，不承诺完整 C99 一致性。宿主平台与输出目标分开：五个工具可以在 Windows 原生运行，toyc/toyas 仍输出自有 ELF64 对象；toyld 默认输出 Linux ELF，`--pe` 输出 Windows PE32+ 控制台 EXE。

## 当前目标边界

Windows 用户程序内部保持 Toyc 现有 LP64／SysV ABI（long 与指针均为 64 位），系统调用边界由 toyld 生成 Microsoft x64 整数／指针参数桥接；这不是 MSVC 的 LLP64 ABI，不支持混合链接 MSVC／MinGW COFF 对象。原生 Windows 宿主工具使用宿主 ABI，内部整数值和 ELF 字段使用显式 64 位类型，不能依赖宿主 long 宽度。

自有运行库静态链接，程序只导入 Windows 系统 DLL，不要求玩家安装 GCC、LLVM、MSVC 或 CRT DLL。开发时使用 MinGW GCC 构建种子工具，再由 Toyc／toyld 原生构建五个工具的三轮自举版本；默认用户程序包携带第 3 轮工具。编译器和用户程序的后续构建不调用外部汇编器或链接器。

PE 后端提供 RX 代码、RW 数据与零初始化区、系统导入、基址重定位、ASLR 与 NX；导入列表目前固定为原型运行库需要的 API，仅桥接至多十个整数／指针参数，不支持浮点 API 或任意 Windows SDK。没有 DLL 输出、SEH／展开表、PDB、TLS、COFF 或完整库兼容。生成程序暂用完整提交的 16 MiB 栈避免缺少栈探测时跨过保护页；后续应补栈探测及可配置额度，不作为大数组所有权方案。

## 构建与检查

```powershell
.\windows\Build.ps1
.\windows\SelfHost.ps1 -SkipSeedBuild
$env:TOYC_TEST_BIN = (Resolve-Path build-windows/selfhost/stage3).Path
python -B tests/windows_host_test.py
python -B tests/windows_pe_test.py
python -B tests/windows_semantics_test.py
python -B tests/command_macros_test.py build-windows/selfhost/stage3
python -B tests/extern_arrays_test.py build-windows/selfhost/stage3 build-windows/selfhost/stage3/runtime.o
.\windows\BuildUserland.ps1 -SkipTools
python -B tests/userland_test.py build-windows/userland/bin
Remove-Item Env:TOYC_TEST_BIN
```

MinGW 默认位置由 Build.ps1 参数给出。产物在忽略的 `build-windows/`；`BuildUserland.ps1` 默认执行自举，生成 bin、最小静态运行库对象、源码集合与 toolchain.json 构建来源。`-SeedTools` 可显式打包 GCC 种子，仅作诊断。此运行库是原型子集，不代表整个 Tinylibc 已移植。

SelfHost 以种子编译器和链接器生成 stage1，再由 stage1 生成 stage2、stage2 生成 stage3，逐一比较五个 stage2/stage3 EXE 的 SHA-256。此收敛检查与程序语义回归分开；不以散列相同替代功能测试。已有 Windows 工具时可用 `SelfHost.ps1 -SkipSeedBuild -SeedDirectory <含五个工具的绝对目录>` 自举，不需要本机 GCC。源码包附带此脚本及所需编译器源码，不携带 Git 记录；独立工具链开发仍在原仓库进行。

编译器和 toypp 支持 `-DNAME[=VALUE]`、`-UNAME`（可分开参数），按命令行顺序处理；源文件的对象宏重定义覆盖命令行值。仍使用自有头文件，不自动搜索宿主 Windows SDK／系统 libc。

```sh
make
make userland
python3 -B tests/userland_test.py build/userland
make build/toypp
python3 -B tests/command_macros_test.py build
python3 -B tests/extern_arrays_test.py build build/userland/runtime.o
make test-all test-toyld test-cscript
```

Linux 新用户程序同样使用普通 main、参数、标准流和库函数，由 Toyc 与 toyld 静态构建。Windows PE 程序可在宿主工具命令行用 `toyc source.c -Iinclude -o source.o`，再用 `toyld --pe build-windows/userland/sdk/lib/runtime.o source.o -o program.exe` 构建。

## Shell 与工具

新源码位于 `app/userland/`，不与历史 app 构建混合：hello、echo、cat、cp、wc、yes、pwd、ls、mkdir、rm、rmdir、mv、sh。cp 首版只创建新文件，mv 仅执行不覆盖目标的重命名；rm 不递归，rmdir 只删除空目录；ls 逐行输出名称，不排序。wc 当前只统计单个输入，受有符号 32 位计数上限约束。cat 保持二进制字节，yes 用于持续输出与取消验证。

sh 支持普通参数、单双引号、明确反斜线转义、空参数、注释、CRLF/LF 脚本、cd、help、exit 和退出码；程序名从自身所在目录查找。Windows 名称限字母、数字、下划线与短横线，不传入宿主 Shell。首版不提供 PATH、变量、管道、重定向、条件、后台或完整 POSIX 兼容。脚本默认失败继续，`sh -e SCRIPT` 在首个非零状态停止，适合编译脚本；exit 或文件结束返回最后状态，参数和行长度受明确上限约束。

Linux 优先使用 renameat2 的不覆盖语义；不支持该操作的文件系统（例如部分 WSL 挂载）回退为文件硬链接后删除源文件，因此不保证原子性，也不保证目录移动可用。

Windows 的 toy_run 使用系统进程、继承标准句柄并等待，Linux 使用 fork/exec/wait；这是用户库平台实现，不要求 SS 模拟 fork。文件操作目前直达宿主目录，不提供 SS VFS 隔离。Cscript、音频与 Bash PTY 功能仍为 Linux 专有，原源码与回归保留，不把基础工具的双平台结果推广为 Cscript 已移植。

## 后续顺序

1. 扩充实际需要的 Tinylibc 服务与 shell/coreutils，并保持双平台用例。
2. 按实际失败补 C99 机制与诊断，完善目标选项、预定义宏、ABI 标识及无声失败拒绝。
3. 栈探测、展开信息、PE 输入校验与更完整重定位；是否需要 COFF 互操作另行决定。
4. 扩大自举版真实应用覆盖、可重复发布与许可集合审计。
5. SS 文件服务、交互输入、重定向及窗口服务；普通工具不提前引入 ss_context。
