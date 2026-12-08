# Embedded-Systems-Final-Project
Desktop Digital Pet

## 桌面电子宠物

学校 TM4C123 主板处理按钮、触摸、彩屏、小游戏和尾巴舵机。小智 ESP32-S3 板通过串口接收通关事件，播放鼓励语，并提供联网语音对话。

| 工程 | 入口 |
|---|---|
| 学校主板 | [TM4C/main.c](DeskPet_Source/TM4C/main.c) |
| 小智板 | [ESP32-S3/main/main.cc](DeskPet_Source/ESP32-S3/main/main.cc) |

接线、文件分工和编译步骤见[源码说明](DeskPet_Source/README_先看.md)。小智依赖按锁文件解析。带预置小智组件的完整 ZIP 在 [Releases](https://github.com/niangao-0813/Embedded-Systems-Final-Project/releases)。
