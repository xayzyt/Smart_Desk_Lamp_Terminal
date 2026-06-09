# STM32 Smart Desk Lamp Terminal

基于 STM32F10x 的智能学习台灯控制终端。项目将 OLED 菜单、学习倒计时、环境数据采集、灯光控制、串口指令和语音提醒整合到一个裸机应用中，用于练习多传感器驱动与人机交互。

> A bare-metal STM32F10x smart desk lamp terminal featuring an OLED menu, study timer, environmental sensing, lighting control, serial commands, and voice reminders.

![C](https://img.shields.io/badge/C-00599C?style=flat-square&logo=c&logoColor=white)
![STM32](https://img.shields.io/badge/STM32F10x-03234B?style=flat-square&logo=stmicroelectronics&logoColor=white)
![Keil](https://img.shields.io/badge/Keil_MDK-1F6FEB?style=flat-square)

![智能台灯环境数据显示](docs/images/sensor-dashboard.jpg)

## 功能

- OLED 中文菜单：学习模式、时间设置、环境数据显示和灯光设置
- 学习倒计时：提供预设时长和自定义时长
- 环境采集：光照度、距离、温度和湿度
- 时间管理：DS1302 日期时间读取与菜单内设置
- 灯光控制：多路灯开关、亮度挡位和 RGB 灯效速度
- 串口控制：通过 USART2 接收灯光控制指令
- 语音提醒：学习剩余时间、坐姿距离、环境过亮或过暗等提示

## 实物效果

| 环境数据页 | 主菜单 |
| --- | --- |
| ![环境数据显示](docs/images/sensor-dashboard.jpg) | ![OLED 主菜单](docs/images/main-menu.jpg) |

环境数据页展示了光照度、距离、湿度和温度；主菜单提供学习模式、时间设置和数据显示入口。

## 系统架构

```mermaid
flowchart LR
    Keys["实体按键"] --> App["菜单与学习模式"]
    UART["USART2 控制端"] --> App
    RTC["DS1302 时钟"] --> App
    Light["BH1750 光照"] --> App
    Temp["DHT11 温湿度"] --> App
    Distance["HC-SR04 距离"] --> App
    PIR["HC-SR501 人体感应"] --> App
    App --> OLED["OLED 显示"]
    App --> Lamps["多路灯光"]
    App --> RGB["TIM3 PWM / RGB 灯"]
    App --> Voice["串口语音模块"]
    App --> Beep["蜂鸣器"]
```

## 模块说明

| 模块 | 作用 | 主要接口 |
| --- | --- | --- |
| OLED | 中文菜单、倒计时与环境数据显示 | 软件 I2C |
| BH1750 | 环境光照度采集 | I2C |
| DHT11 | 温湿度采集 | 单总线 GPIO |
| HC-SR04 | 使用距离检测，可用于坐姿提醒 | GPIO + TIM4 |
| HC-SR501 | 人体存在检测接口 | GPIO |
| DS1302 | 日期与时间保持 | 三线串行接口 |
| RGB LED | 颜色与动态灯效 | TIM3 三通道 PWM |
| USART2 | 外部控制与语音数据发送 | UART, 9600 baud |

## 交互与数据流

```mermaid
stateDiagram-v2
    [*] --> MainMenu
    MainMenu --> StudyMode: 选择学习模式
    MainMenu --> TimeSetting: 设置时间
    MainMenu --> SensorView: 显示数据
    MainMenu --> LampSetting: 灯光设置
    StudyMode --> Countdown: 预设或自定义时长
    Countdown --> Reminder: 时间 / 距离 / 光照异常
    Reminder --> Countdown
    TimeSetting --> MainMenu: 保存或返回
    SensorView --> MainMenu: 返回
    LampSetting --> MainMenu: 返回
```

学习模式运行时会读取距离和光照数据，并根据代码中的阈值发送语音提醒：

- 距离小于 `10 cm`：提示调整坐姿
- 光照低于 `300 lx`：提示环境过暗
- 光照高于 `3000 lx`：提示环境过亮
- 倒计时剩余 5 分钟：发送学习时间提醒

## 代码结构

```text
User/
  main.c                 菜单、学习模式和灯光业务逻辑
  stm32f10x_it.c         中断入口
Hardware/
  BH1750.c               光照传感器
  DHT11.c                温湿度传感器
  HCSR04.c               超声波测距
  HC_SR501.c             人体感应
  RTC.c                  DS1302 时钟
  OLED.c                 OLED 显示
  LED.c                  灯光与 RGB PWM
  Key.c / BEEP.c         按键与蜂鸣器
System/
  IIC.c / UART.c         软件 I2C 与串口
  Delay.c / Time.c       延时和定时基础
Library/                 STM32 标准外设库
Start/                   CMSIS 与启动文件
```

## 构建与烧录

### 环境

- STM32F10x 开发板
- Keil MDK 与 STM32F1 Device Family Pack
- ST-Link 或兼容下载器
- BH1750、DHT11、HC-SR04、DS1302、OLED 等对应外设

### 步骤

1. 使用 Keil 打开 `Project.uvprojx`。
2. 检查目标芯片、时钟、下载算法和硬件接线。
3. 编译工程并烧录到开发板。
4. 上电后使用板载按键进入不同菜单。
5. 如需串口控制或语音模块，将 USART2 配置为 `9600 8N1`。

## 我的实现

- 完成 STM32 标准外设库工程集成和各硬件模块驱动
- 编写 OLED 中文菜单、页面切换和按键交互
- 实现学习倒计时、时间设置及环境数据显示
- 实现多路灯控制、RGB PWM 灯效和串口指令处理
- 将距离、光照和剩余时间条件接入语音提醒逻辑

## 当前限制

- 主业务集中在 `User/main.c`，页面和灯效逻辑较长，后续可按状态机拆分
- 多个传感器读取包含阻塞式延时，会影响菜单刷新和指令响应
- HC-SR04 等待 Echo 电平时没有超时保护，传感器异常时可能阻塞
- 当前阈值直接写在业务代码中，尚未提供掉电保存和菜单配置
- 照片展示的是开发板联调状态，尚未安装到完整台灯外壳

## 使用说明

本项目用于嵌入式学习与作品展示。硬件连接和阈值应根据实际开发板、电源和使用环境重新校准。
