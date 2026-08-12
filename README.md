<div align="center">

# Smart Desk Lamp Terminal

### 基于 STM32F103C8T6 的智能学习台灯控制终端

集 OLED 菜单、环境感知、学习计时、灯光控制、语音提醒与 Modbus RTU 于一体的裸机嵌入式项目。

[![MCU](https://img.shields.io/badge/MCU-STM32F103C8T6-03234B?style=flat-square&logo=stmicroelectronics&logoColor=white)](https://www.st.com/en/microcontrollers-microprocessors/stm32f103c8.html)
![Language](https://img.shields.io/badge/Language-C-00599C?style=flat-square&logo=c&logoColor=white)
![Toolchain](https://img.shields.io/badge/Toolchain-ARMCC_5.06-1F6FEB?style=flat-square)
![Protocol](https://img.shields.io/badge/Protocol-Modbus_RTU-E34F26?style=flat-square)
![Bare Metal](https://img.shields.io/badge/System-Bare_Metal-6A5ACD?style=flat-square)

[功能亮点](#功能亮点) · [系统架构](#系统架构) · [Modbus RTU](#modbus-rtu) · [构建烧录](#构建与烧录) · [目录结构](#目录结构)

<img src="docs/images/sensor-dashboard.jpg" alt="智能台灯环境数据页面实机效果" width="760">

</div>

## 项目简介

本项目以 STM32F103C8T6 为主控，将台灯控制、学习辅助和环境监测整合到同一套裸机程序中。用户可以通过四枚实体按键操作 OLED 中文菜单，也可以通过 USART2 语音指令或 USART3/RS485 Modbus RTU 主站读取传感器数据、控制灯光。

项目采用 STM32 标准外设库开发，不依赖 RTOS。传感器数据由主循环分时采集并缓存，Modbus 请求只读取最近一次有效数据，以缩短协议响应时间；HC-SR04 的 Echo 等待带有超时保护，异常时不会永久阻塞系统。

## 功能亮点

| 功能 | 实现内容 |
| --- | --- |
| 人机交互 | 0.96 英寸 OLED 中文菜单、四按键导航、日期与时间显示 |
| 学习辅助 | 预设/自定义倒计时、剩余时间提醒、学习状态管理 |
| 环境感知 | BH1750 光照、DHT11 温湿度、HC-SR04 距离、HC-SR501 人体感应 |
| 灯光控制 | 两路台灯、大灯、RGB 固定颜色及动态灯效、亮度和速度调节 |
| 语音交互 | USART2 接收控制指令并向语音模块发送提醒数据 |
| 工业通信 | USART3 + RS485，支持 Modbus RTU `0x03`、`0x04`、`0x06` |
| 稳定性设计 | Modbus 双接收缓冲、CRC 校验、异常响应、传感器缓存、测距超时退出 |

## 实物效果

| 环境数据页 | 主菜单 |
| :---: | :---: |
| <img src="docs/images/sensor-dashboard.jpg" alt="环境数据显示" width="430"> | <img src="docs/images/main-menu.jpg" alt="OLED 主菜单" width="430"> |
| 光照、距离、湿度与温度 | 学习模式、时间设置与数据显示 |

## 系统架构

```mermaid
flowchart LR
    subgraph Input[输入与感知]
        KEY[四枚按键]
        BH[BH1750]
        DHT[DHT11]
        US[HC-SR04]
        PIR[HC-SR501]
        RTC[DS1302]
    end

    subgraph Core[STM32F103C8T6]
        APP[菜单与学习逻辑]
        CACHE[传感器缓存]
        MB[Modbus RTU 从站]
    end

    subgraph Output[显示与执行]
        OLED[OLED 中文界面]
        LAMP[多路台灯]
        RGB[RGB 灯效]
        VOICE[语音模块]
        BEEP[蜂鸣器]
    end

    BH --> CACHE
    DHT --> CACHE
    US --> CACHE
    PIR --> APP
    RTC --> APP
    KEY --> APP
    CACHE --> APP
    CACHE --> MB
    MASTER[RS485 主站] <-->|USART3| MB
    VOICE <-->|USART2| APP
    APP --> OLED
    APP --> LAMP
    APP --> RGB
    APP --> BEEP
    MB --> LAMP
    MB --> RGB
```

### 外设与定时器分工

| 资源 | 用途 | 关键参数 |
| --- | --- | --- |
| USART2 | 语音模块与控制指令 | `9600 8N1` |
| USART3 | RS485 / Modbus RTU | `9600 8N1`，从站地址 `0x01` |
| TIM1 | 1 ms 系统节拍、学习倒计时、RGB 动态效果 | 更新中断 |
| TIM2 | Modbus RTU 帧间隔检测 | 3.5 字符时间约 `3.65 ms` |
| TIM3 | RGB LED 三通道 PWM | CH1 / CH2 / CH3 |
| TIM4 | HC-SR04 Echo 脉宽计时 | 10 μs 计数，40 ms 超时 |

### 主要硬件连接

| 模块 | STM32 引脚/接口 |
| --- | --- |
| USART2 | PA2 (TX)、PA3 (RX) |
| RS485 | PB10 (TX)、PB11 (RX)、PC13 (DE/RE) |
| HC-SR04 | PB6 (Trig)、PB7 (Echo) |
| DHT11 | PA5 |
| DS1302 | PA12 (CE)、PA8 (CLK)、PA11 (DATA) |
| OLED | PB8、PB9，软件 I²C |
| BH1750 | PC15 (SCL)、PC14 (SDA)，软件 I²C |
| 按键 | PB12、PB13、PB14、PB15 |
| RGB LED | PA6、PA7、PB0，TIM3 PWM |

> 实际接线前请同时核对原理图与各模块供电电压，不要仅依赖本表。

## Modbus RTU

设备作为地址为 `0x01` 的 Modbus RTU 从站，通过 USART3 和 RS485 收发器通信。支持读取保持寄存器、读取输入寄存器和写单个保持寄存器。

### 输入寄存器（功能码 `0x04`）

| 地址 | 数据 | 单位/换算 | 访问 |
| --- | --- | --- | --- |
| `0x0000` | 光照度缓存 | lx | 只读 |
| `0x0001` | 温度缓存 | 实际值 × 10 | 只读 |
| `0x0002` | 湿度缓存 | 实际值 × 10 | 只读 |
| `0x0003` | 距离缓存 | cm | 只读 |
| `0x0004` | 学习模式状态 | 枚举值 | 只读 |

### 保持寄存器（功能码 `0x03` / `0x06`）

| 地址 | 控制对象 | 合法值 | 访问 |
| --- | --- | --- | --- |
| `0x0100` | 台灯 1 | `0` 关，`1` 开 | 读写 |
| `0x0101` | 台灯 2 档位 | `0` ~ `4` | 读写 |
| `0x0102` | RGB 模式 | `0` ~ `10` | 读写 |
| `0x0103` | 大灯 | `0` 关，`1` 开 | 读写 |
| `0x0104` | RGB 动态速度 | `0` ~ `2` | 读写 |

协议实现会拒绝 CRC 错误帧，并对非法功能码、非法寄存器地址和非法写入值返回标准异常响应。`0x06` 写入成功后原样回显完整 8 字节请求帧。

## 软件设计

### 传感器缓存

BH1750、DHT11 和 HC-SR04 由主程序按 `400 ms` 步进轮流采集，每种传感器约 `1.2 s` 更新一次。OLED 和 Modbus 共用最近一次有效缓存，避免 Modbus 请求处理直接触发阻塞式采集。

### 主循环调度

```text
Modbus_Poll()
    ↓
Sensor_Cache_Update()
    ↓
按键与 USART2 指令处理
    ↓
当前页面刷新 / 学习模式逻辑
```

### 提醒规则

- 距离小于 `10 cm`：提醒调整坐姿
- 光照低于 `300 lx`：提醒环境过暗
- 光照高于 `3000 lx`：提醒环境过亮
- 倒计时剩余 5 分钟：发送学习时间提醒

## 构建与烧录

### 开发环境

- Keil MDK 5
- ARM Compiler 5.06 update 5 (build 528)
- STM32F1 Device Family Pack
- ST-Link 或兼容下载器

### Keil MDK

1. 克隆仓库并进入项目目录。

   ```bash
   git clone https://github.com/xayzyt/Smart_Desk_Lamp_Terminal.git
   cd Smart_Desk_Lamp_Terminal
   ```

2. 使用 Keil 打开 `Project.uvprojx`。
3. 确认目标器件为 `STM32F103C8`，编译器为 ARM Compiler 5。
4. 检查下载算法、调试器和实际硬件接线。
5. 执行 Build，随后通过 ST-Link 下载运行。

### EIDE / VS Code

仓库包含 `Project.code-workspace`。安装 EIDE 并导入 `Project.uvprojx` 后，可在 VS Code 中完成构建和烧录。本地生成的 `.eide/`、`.vscode/` 与 `build/` 已加入忽略规则，不会污染版本历史。

最近一次本地构建结果：

```text
ARM Compiler 5.06 update 5
Code: 28,310 B    RO-data: 4,534 B
RW-data: 220 B    ZI-data: 2,964 B
ROM: 32.29 KiB / 64 KiB
RAM: 3.11 KiB / 20 KiB
```

## 目录结构

```text
Smart_Desk_Lamp_Terminal/
├─ User/                  主程序、业务逻辑与中断入口
├─ Hardware/              OLED、RTC、传感器、按键及灯光驱动
├─ System/                延时、I²C、串口、RS485 与 Modbus RTU
├─ Library/               STM32 标准外设库
├─ Start/                 CMSIS、系统启动与芯片头文件
├─ DebugConfig/           Keil 调试配置
├─ docs/images/           README 实机图片
├─ Project.uvprojx        Keil MDK 工程文件
└─ Project.code-workspace VS Code 工作区
```

## 当前状态

- [x] OLED 中文菜单与按键交互
- [x] 学习倒计时与语音提醒
- [x] 光照、温湿度和距离采集
- [x] 多路灯光及 RGB 动态灯效
- [x] USART2 语音控制
- [x] USART3 / RS485 Modbus RTU
- [x] Modbus CRC、异常响应与寄存器范围校验
- [x] 传感器缓存与 HC-SR04 超时保护
- [ ] 参数掉电保存
- [ ] 主业务状态机模块化
- [ ] 完整台灯外壳与 PCB 集成

## 说明

本项目用于嵌入式系统学习、课程设计和作品展示。传感器阈值、引脚连接与供电方案应根据实际硬件重新校准。若内容对你有帮助，欢迎 Star 或提交 Issue 交流。
