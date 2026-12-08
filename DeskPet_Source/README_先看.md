# 桌面电子宠物完整源码

这个文件夹包含学校 TM4C 主板和小智 ESP32-S3 板的两套工程。两个工程各自编译，通关时通过 UART 连线传递结果。

## 从哪些文件开始看

| 路径 | 内容 |
|---|---|
| [TM4C/main.c](TM4C/main.c) | 学校主板入口。初始化、处理输入、更新状态与画面，并在通关时启动庆祝。 |
| [TM4C/pet_app.c](TM4C/pet_app.c) · [pet_app.h](TM4C/pet_app.h) | 宠物的食物、能量、心情与菜单。实现 FEED、NAP、BOOST 和 PLAY、CATCH、SHAKE 三款游戏，也包含触摸动画的时间与状态。 |
| [TM4C/pet_ui.c](TM4C/pet_ui.c) · [pet_ui.h](TM4C/pet_ui.h) | A 版宠物像素图、表情、耳朵和爱心动画、游戏绘制。 |
| [TM4C/board.c](TM4C/board.c) · [board.h](TM4C/board.h) | 五色按钮和 TTP223 触摸输入、消抖、SysTick、蜂鸣器、UART、SG90 舵机。 |
| [TM4C/ST7735.c](TM4C/ST7735.c) · [ST7735.h](TM4C/ST7735.h) | 128 × 160 彩屏的 SPI 驱动。 |
| [ESP32-S3/main/main.cc](ESP32-S3/main/main.cc) | 小智板入口。ESP32-S3 工程用 C++。 |
| [ESP32-S3/main/boards/esp-box-lite/esp_box_lite_board.cc](ESP32-S3/main/boards/esp-box-lite/esp_box_lite_board.cc) | 本项目的亚博板适配。初始化 OLED 和音频，接收通关消息并选播鼓励语。 |
| [ESP32-S3/main/assets/common/](ESP32-S3/main/assets/common/) | 三段鼓励语 `game_play_win.ogg`、`game_catch_win.ogg`、`game_snake_win.ogg` 和固件的公共音频资源。 |

`TM4C/` 内有 CCS 工程配置、启动代码、链接脚本、`driverlib` 与 `inc`。  
`ESP32-S3/` 内有小智 2.2.6 的应用、板级源码、分区表、构建脚本、配置以及依赖锁文件。首次构建时，ESP-IDF 会按锁文件下载组件。活跃板型使用 `esp-box-lite` 这个原有工程名称，里面已经适配了项目的亚博 ESP32-S3 板。

## 学校主板怎么编译

1. 在 Code Composer Studio 用新工作区导入 `TM4C/` 内的 CCS 工程。工程显示名为 `project_1202`，目标是 TM4C123GH6PM。原工程使用 CCS 12.8 和 TI Arm 编译器 20.2.7.LTS。
2. 选择 `Debug` 配置并执行 **Build Project**，得到 `Debug/project_1202.out`。要在自己的板上运行时，使用 `targetConfigs/TM4C123GH6PM.ccxml` 连接 Stellaris ICDI。
3. 展示时可从 `main.c` 的获胜判定一路追到 `Board_CelebrateWin`，顺着它查看串口和舵机是怎样触发的。

## 小智板怎么编译

在 ESP-IDF 5.5.4 终端进入 `ESP32-S3/`。如果移动项目，优先使用简短的英文路径。下面是 PowerShell 中的构建命令。

```powershell
$env:IDF_TARGET = 'esp32s3'
idf.py -B build-game '-DSDKCONFIG=sdkconfig.game.generated' '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.game' '-DCMAKE_NINJA_FORCE_RESPONSE_FILE=ON' build
```

这个命令让 Ninja 使用响应文件，避免 Windows 上编译命令过长。生成的应用文件为 `build-game/xiaozhi.bin`。工程使用 16 MB Flash 和 Octal PSRAM 的配置，以及当前项目的分区表。当前构建配置保留设备上原有的小智资源分区。新空白板若需要安装，须按该板的分区和资源方案准备后再烧录。

## 两块板如何联动

学校主板的 PC5（UART4 TX）接小智的 GPIO2（UART1 RX），两板共地，串口为 115200、8N1。学校主板在通关时发出 `WIN PLAY`、`WIN CATCH` 或 `WIN SNAKE` 加换行。小智根据消息播板载语音，学校主板同时从 PB2 输出 PWM 控制尾巴舵机。小智的 Wi-Fi 等运行时设置保存在设备上。
