# STM32 Industrial Workstation Environment Monitoring Terminal

> 基于 STM32F103 的工业工位环境监测终端原型，集成环境采集、本地人机交互、照明与状态指示控制，并通过 RS485/Modbus RTU 提供现场数据读取与参数控制能力。

## 项目简介

本项目是一个基于 STM32F103 标准外设库的裸机嵌入式原型，面向工位环境监测与现场照明控制场景。主循环分时更新传感器缓存，OLED 和按键提供本地操作；USART3 配合 RS485 提供 Modbus RTU 从站通信。

项目用于验证多传感器采集、本地交互、照明控制与 Modbus RTU 通信链路，并不代表已经部署到生产现场，也不声明具备工业安全、EMC 或认证能力。

| 环境数据页面 | 本地主菜单 |
| --- | --- |
| ![环境数据页面](docs/images/sensor-dashboard.jpg) | ![本地控制菜单](docs/images/main-menu-industrial.png) |

## 主要功能

### 环境数据采集

- BH1750：环境照度（lx）
- DHT11：温度、湿度（各保留一位小数）
- HC-SR04：接近距离测量（cm）
- DS1302：本地日期与时间

### 本地人机交互

- OLED 菜单与四按键操作
- 环境数据显示
- DS1302 时间设置
- 预设与自定义作业计时
- 照明通道、照明档位与 RGB 状态指示设置

### 照明与状态指示

- 照明通道 1 开关
- 照明通道 2：0～4 档软件 PWM 档位
- 辅助照明开关
- RGB PWM 状态指示：固定颜色与动态效果（模式 0～10）
- 基于照度、距离和倒计时的语音命令槽触发

### 工业通信

- USART3 + RS485，Modbus RTU 从站
- 从站地址 `0x01`，`9600 8N1`
- 功能码：`0x03`、`0x04`、`0x06`
- CRC-16/A001 校验（低字节先发送）
- USART RX 中断接收、TIM2 检测约 3.65 ms 的 3.5 字符帧间隔
- 双接收缓冲与主循环 `Modbus_Poll()` 协议解析
- 非法功能、地址和数据值的异常响应

## 软件架构

```mermaid
flowchart LR
    BH[BH1750] --> CACHE[Sensor cache]
    DHT[DHT11] --> CACHE
    HCSR[HC-SR04] --> CACHE
    RTC[DS1302] --> UI[Local UI]
    KEYS[Keys] --> UI
    CACHE --> OLED[OLED]
    CACHE --> MB[Modbus register map]
    UI --> LIGHT[Lighting control]
    UI --> IND[RGB indicator]
    UI --> VOICE[USART2 voice command slots]
    RS485[RS485] --> U3[USART3 RX ISR]
    U3 --> GAP[TIM2 3.5T frame gap]
    GAP --> DOUBLE[Double receive buffers]
    DOUBLE --> POLL[Modbus_Poll]
    POLL --> CRC[CRC/function validation]
    CRC --> MB
    MB --> LIGHT
    MB --> IND
```

传感器采集和 Modbus 请求处理保持解耦：BH1750、DHT11、HC-SR04 按 400 ms 步进轮流更新，单个缓存约每 1.2 s 更新一次。Modbus 读取缓存值，不在请求路径中执行可能阻塞的传感器读取。

## Modbus 寄存器表

寄存器地址、从站地址、波特率、功能码和取值范围均保持原实现不变。

| 类型 | 地址 | 数据 | 说明 |
| --- | ---: | --- | --- |
| Input | `0x0000` | 环境照度 | lx |
| Input | `0x0001` | 温度 ×10 | 0.1 °C |
| Input | `0x0002` | 湿度 ×10 | 0.1 %RH |
| Input | `0x0003` | 接近距离 | cm |
| Input | `0x0004` | 作业计时预设索引 | `0`～`4`；`4` 表示预设计时到期 |
| Holding | `0x0100` | 照明通道 1 状态 | `0` 关，`1` 开 |
| Holding | `0x0101` | 照明档位 | `0`～`4` |
| Holding | `0x0102` | RGB 状态指示模式 | `0`～`10` |
| Holding | `0x0103` | 辅助照明状态 | `0` 关，`1` 开 |
| Holding | `0x0104` | RGB 状态指示速度 | `0`～`2` |

`0x03` 读取保持寄存器，`0x04` 读取输入寄存器，`0x06` 写单个保持寄存器。超出映射范围的请求返回 `Illegal Data Address`，超出允许数值范围的写操作返回 `Illegal Data Value`。

## 目录结构

```text
User/
  main.c / main.h              主循环、菜单状态、传感器缓存与统一控制接口
  stm32f10x_it.c/.h            Cortex-M3 异常处理
System/
  Modbus_RTU.c/.h              Modbus RTU 从站、CRC、帧解析与寄存器映射
  RS485.c/.h                   USART3 与 RS485 收发方向控制
  UART.c/.h                    USART2 原有命令链路
  Time.c/.h                    TIM1 节拍、计时与软件 PWM
  IIC.c/.h, Delay.c/.h         基础总线与延时
Hardware/
  BH1750, DHT11, HCSR04        环境与距离传感器驱动
  RTC                          DS1302 RTC 驱动
  OLED, Key, LED, BEEP         本地交互与执行器驱动
Start/, Library/               STM32 启动文件与标准外设库
Project.uvprojx                Keil MDK 工程
```

## 设计要点

1. **裸机主循环调度**：`Modbus_Poll()`、传感器缓存更新和页面逻辑均在主循环协作执行，缩短中断服务时间。
2. **分步传感器采集**：将阻塞式读取分散到多个 400 ms 时间片，避免同一轮循环连续读取全部传感器。
3. **Modbus RTU 收帧**：USART3 接收中断仅追加字节并重启 TIM2；检测到 3.5T 静默后封存帧、切换接收缓冲，主循环再完成 CRC、功能码与寄存器处理。
4. **统一控制接口**：本地 UI、USART2 命令链路和 Modbus 写寄存器通过 `Lighting_Set_*` / `Indicator_Set_*` 更新相同的设备状态。

## OLED 与语音模块说明

OLED 的中文显示依赖 `Hardware/OLED_Data.c` 中的静态 GB2312 字模。当前字库不含“作业计时”“环境”等完整新标签所需的全部汉字，因此本次将涉及旧业务语义的 OLED 标签改为 ASCII 标签（如 `WORK TIMER`、`ENV DATA`、`RGB IND`），**没有新增或伪造中文字模数据**。

`voice_frame_*` 数组是外部语音模块的固定命令帧/曲目槽位，不包含实际音频。源码只重命名槽位并保持字节内容不变；若用于工业化提示，必须在外部语音模块中重新烧录或配置相应音频资源。

## 构建与烧录

1. 使用 Keil MDK 打开 `Project.uvprojx`。
2. 选择与硬件一致的 STM32F103 目标配置后编译。
3. 按实际板卡调试接口烧录。

## 当前限制

- 主业务和页面状态仍集中在 `User/main.c`，后续可按 UI、采集和控制层进一步拆分。
- BH1750、DHT11 和 HC-SR04 的读取均可能阻塞；当前通过主循环分步采集降低连续阻塞影响。
- OLED 中文显示受静态字模限制。
- 语音内容不在仓库内，需与外部模块资源同步维护。
- 仅实现 Modbus RTU `0x03`、`0x04`、`0x06`。
- 距离测量用于接近距离监测，不应表述为经过认证的安全传感功能。
