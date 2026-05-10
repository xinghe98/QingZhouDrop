# QingDrop LED 状态灯说明

## 硬件

- **类型**: WS2812 RGB LED（单颗）
- **引脚**: GPIO 48
- **配置**: `config.h` 中 `PIN_LED 48`

---

## 状态定义

共 6 种主状态 + CDC 连接子状态，通过颜色和闪烁模式区分：

| 编号 | 状态名 | CDC 未连接 | CDC 已连接 | 含义 |
|------|--------|-----------|-----------|------|
| 0 | `LED_BOOT` | 黄色快闪 200ms | 同左 | 开机初始化中 |
| 1 | `LED_IDLE` | 白色呼吸 | **绿色呼吸** | 就绪，无待下载文件 |
| 2 | `LED_READY` | 蓝色呼吸 | **蓝色常亮** | 有文件等待 PC 下载 |
| 3 | `LED_UPLOADING` | 紫色脉冲 300ms | 同左 | 手机正在上传文件 |
| 4 | `LED_TRANSFERRING` | 青色快闪 150ms | 同左 | PC 正在 GET 下载文件 |
| 5 | `LED_ERROR` | 红色常亮 | 同左 | SD 卡异常 / 初始化失败 |

### CDC 连接检测

- **检测方式**: 串口收发活动追踪
- **超时时间**: 5 秒无串口活动自动判定断开
- **触发**:
  - PC 打开串口并发送任意命令 → CDC 已连接（绿色/蓝色常亮）
  - PC 关闭串口 / 5 秒无交互 → CDC 未连接（白色/蓝色呼吸）
- **用途**: 一眼区分"PC 已连"和"PC 未连"

---

## 状态转换图

```
[上电]
   │
   ▼
 BOOT (黄色快闪)
   │
   ├── SD 失败 ──→ ERROR (红色常亮)
   │
   ├── SD 成功，无文件 ──→ IDLE
   │                         ├── 白色呼吸 = PC 未连接
   │                         └── 绿色呼吸 = PC 已连接
   │
   └── SD 成功，有文件 ──→ READY
                             ├── 蓝色呼吸 = PC 未连接
                             └── 蓝色常亮 = PC 已连接

 IDLE ◄────────────────────────────┐
   │                                │
   │ 手机开始上传                    │ ACK 后无更多文件
   ▼                                │
 UPLOADING (紫色脉冲)               │
   │                                │
   │ 上传完成                        │
   ▼                                │
 READY (蓝色) ─────────────────────┘
   │                                │
   │ PC 发送 GET                     │ ACK 后仍有文件
   ▼                                │
 TRANSFERRING (青色快闪)            │
   │                                │
   │ GET 传输完成                    │
   └────────────────────────────────┘
        (有文件→READY / 无文件→IDLE)
```

---

## 触发条件详解

### 主状态切换

| 转换 | 触发位置 | 触发条件 |
|------|----------|----------|
| → BOOT | `main.cpp setup()` | 上电启动 |
| → ERROR | `main.cpp setup()` | `initSD()` 返回 false |
| → IDLE | `main.cpp setup()` | 初始化完成且 `gIdxCnt == 0` |
| → IDLE | `serial_protocol.cpp cAck()` | ACK 删除后无更多文件 |
| → IDLE | `serial_protocol.cpp cDelete()` | DELETE 后无更多文件 |
| → READY | `main.cpp setup()` | 初始化完成且 `gIdxCnt > 0` |
| → READY | `http_upload.cpp hUploadFinish()` | 手机上传完成 |
| → READY | `serial_protocol.cpp cGet()` | GET 传输完成且仍有文件 |
| → READY | `serial_protocol.cpp cAck()` | ACK 删除后仍有文件 |
| → READY | `serial_protocol.cpp cDelete()` | DELETE 后仍有文件 |
| → UPLOADING | `http_upload.cpp hUploadStart()` | 手机调用 /upload/start |
| → TRANSFERRING | `serial_protocol.cpp cGet()` | PC 发送 GET 命令 |

### CDC 连接状态

| 触发 | 位置 | 条件 |
|------|------|------|
| CDC → 已连接 | `serial_protocol.cpp pollSerial()` | 收到串口数据（任意字节） |
| CDC → 已连接 | `serial_protocol.cpp sSend()` | 发送协议响应 |
| CDC → 未连接 | `serial_protocol.cpp pollSerial()` | 5 秒无串口收发活动 |

---

## 软件接口

```cpp
// 初始化 LED（在 setup() 最开始调用）
void ledInit();

// 设置主状态
void ledSetState(LedState s);

// 获取当前主状态
LedState ledGetState();

// 设置 CDC 连接状态（serial_protocol 自动调用）
void ledSetCdc(bool active);

// 非阻塞更新（在 loop() 中每次循环调用）
void ledUpdate();
```

---

## RGB 颜色值

| 状态 | R | G | B | 说明 |
|------|---|---|---|------|
| BOOT (黄) | 200 | 180 | 0 | 温暖黄色 |
| IDLE - PC 未连 (白) | 120 | 120 | 120 | 柔和白呼吸 |
| IDLE - PC 已连 (绿) | 0 | 200 | 80 | 绿色呼吸，表示串口已连接 |
| READY - PC 未连 (蓝) | 0 | 80 | 220 | 蓝色呼吸 |
| READY - PC 已连 (蓝) | 0 | 80 | 220 | 蓝色常亮 |
| UPLOADING (紫) | 160 | 0 | 200 | 紫色脉冲 |
| TRANSFERRING (青) | 0 | 200 | 200 | 高速青色闪烁 |
| ERROR (红) | 200 | 0 | 0 | 警告红色 |
