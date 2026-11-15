# Toyc 维护入口

本仓库以 Linux x86_64 Toyc 工具链、Tinylibc 和应用为基础，包含由 Toyc 编译的 Cscript 脚本解释器初版。

当前扩展为 Linux x64／Windows x64 双平台；实际能力、ABI 限制、构建与后续顺序见 [双平台工具链](windows.md)。Cscript 原有 Linux 路线保留。

- [基线与恢复记录](baseline.md)：源码来源、保留边界与验证结果。
- [脚本解释器计划](script-plan.md)：下一阶段的范围与完成条件。
- [Cscript 初版](cscript.md)：语法、构建、音乐播放与声音 Shell 演示。
- [用户入口](../README.md)：构建和测试。
- [C 语言支持](../toyc-c-features.md)：编译器能力与限制。
- [自举种子](../bootstrap/README.md)：种子与验证方式。

维护文档统一放在 `docs/`；已完成的恢复记录与尚未实施的计划分开维护。
