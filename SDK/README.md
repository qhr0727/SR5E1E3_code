# StellarESDK 1.5.0 工程子集

本目录收录当前工程使用的 StellarESDK 1.5.0 模块和公共构建资源。保留整个 Modules 目录与 Projects/SDKTests/CommonBuild，仅省略其他测试工程和示例工程。供应商源码中的版权与许可声明随文件保留。

platform.mk 默认从本目录解析 SDK。GNU Arm Embedded 编译器、GNU Make 和 SDK 构建脚本使用的 GNU 命令行工具由构建环境提供，本目录不包含这些可执行工具。

更新 SDK 时，替换本目录对应版本的 Modules 与 Projects/SDKTests/CommonBuild，保留版本信息和供应商声明，并用干净构建验证。