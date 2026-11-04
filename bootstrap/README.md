# 自举种子（Bootstrap Seeds）

本目录包含 toyc 项目的自举种子二进制：

- `toyc` — C 编译器（git 追踪）
- `toyas` — x86_64 汇编器（git 追踪）
- `toyld` — x86_64 静态链接器（git 追踪）
- `toyar` — ar 归档器（git 追踪）

## 用途

`bootstrap/{toyc,toyas,toyld,toyar}` 仅用于阶段性的种子自举检查。
默认 `make` 使用 GCC 和 GNU binutils；`self-*` 目标使用构建出的 Toyc。

## 构建

```sh
make                              # GCC/binutils 构建工具链
make update-bootstrap             # 用 build/ 产物更新种子
make clean                        # 清除 build/
```

## 测试

```sh
make test                         # 常规测试
make test-selfhost                # 自包含测试
make test-toyld                   # toyld 链接测试
make test-error                   # 错误报告测试
make test-lib                     # Tinylibc 库完整测试
make test-toyld-self              # toyld 自举验证（字节级收敛）
make test-all                     # 全部测试套件
```

## 自举收敛验证

```sh
make test-toyld-self              # toyld 自链接 stage-1→stage-2 字节级收敛
./bootstrap-selfhost.sh           # seed → stage-2 → 全部 selfhost 测试
./bootstrap-to-10.sh              # stage-2→10 字节级收敛验证
```

> **阶段性检查**：自举收敛验证仅在种子更新时（`make update-bootstrap`）执行，
> 不要求每次代码改动后通过。种子可能滞后于最新代码（旧种子编译新源码
> 可能崩溃或失败）。普通修改保留种子；只有有意更新种子时才运行更新命令。

## 历史

种子最初由宿主机 C 编译器和链接器生成。仓库保留种子驱动的多阶段自举脚本，
但默认构建使用宿主工具链。字节级收敛是否成立，以对应源码和种子的实际检查结果为准。
