# CAN 命令-确认机制（pending）

## 为什么需要

电机和 LED 搬到了 STM32 节点上，ESP32 按下按键那一刻**并不知道执行结果**：帧可能根本没发出去（总线错误、bus-off），也可能发出去了但对端没执行（接收 FIFO 溢出后软件丢弃，而硬件早已在总线上 ACK）。

如果直接改 `node->state` 再刷新 OLED，屏幕显示的是"我以为的状态"，而不是"硬件真实的状态"。pending 机制把这两件事分开：

| 字段 | 含义 |
|---|---|
| `node->state` | **已确认**的设备状态（OLED 显示的就是它） |
| `pending_state` | 本次命令的目标档位 |
| `pending_valid` | 是否有一条命令正在等确认 |
| `pending_deadline` | 等确认的截止时刻（500 ms） |

## 时序

![pending 机制时序](images/can-pending.png)

图源 [`can-pending.drawio`](can-pending.drawio)，用 draw.io 打开可编辑。

## 三条路径

**1. 发送并置 pending**（`can_send_pending`，`components/UI_manager/device_manager.c`）

先写好 `pending_state / pending_valid / pending_deadline` 再发帧；**发送失败则回滚**成旧值，不留一个永远等不到的确认。

**2. 收到 ACK**（`can_receive_ack` → `can_ack` 回调，`components/My_Can/my_can.c` / `main/main.c`）

只有 ID `0x200` 且设备号匹配的帧才算确认：`pending_valid` 清零、`node->state` 取确认值，然后往 `key_queue` 投一条刷新消息重绘 OLED。

**3. 超时**（`Task_OLED_Display` 循环开头，`main/main.c`）

`signed(now − deadline) >= 0` 时把 `pending_valid` 清掉并打一条 WARN；**状态保持上一次已确认的值**，OLED 不会跳到一个没有被执行过的档位。

## 两个容易写错的点

- **超时检查必须由队列的 100 ms 接收超时驱动。** 如果把 `xQueueReceive` 写成 `portMAX_DELAY`，只有按键或刷新事件到来时才会检查超时；没人操作时永远不会报，这个机制就静默失效了。
- **deadline 用有符号差值比较**（`(int)(xTaskGetTickCount() - deadline) >= 0`），tick 回绕时才不会瞬间判定超时。

## ACK 原样回显执行值

ACK 的 `data[2]` 是 **STM32 实际执行的那个值**（0 / 128 / 200 / 255），原样回显；ESP32 拿自己发出去的值来比对：

```c
if (node && node->pending_valid && gear == node->state_index[node->pending_state]) {
    node->pending_valid = false;
    node->state = node->pending_state;      // state 是索引
}
```

值对不上就不确认，pending 保持有效，到点自然走超时路径——这正是"第二条命令被对端 FIFO 丢掉"时想要的行为。

**为什么不在执行端（STM32）把值查表换成索引再回传**：这样能跑，但等于把发送方的档位梯子复制到了执行端。一旦某一侧改了 `GEAR_MIDDLE` 的数值，另一侧查不到表就不回 ACK，现象是**"确认超时，但硬件其实动了"**——最难查的一类故障。ACK 的语义应当只是"I 执行了 X"，这样两端都不需要知道对方的表，msh 里手工发的非标值（如 `can_send 0x101 1 150`）也能正常确认。

## 验证

| 场景 | 期望 | 实测 |
|---|---|---|
| 连按 4 次 | 每次都被确认，档位依次递增 | 0 → 1 → 2 → 3 → 0，全中 |
| STM32 断电时按键 2 次 | 各 500 ms 后 WARN，显示保持原档位 | 两次 `no ack in time` |
| 上电后再按键 | 立即恢复确认 | 恢复后第一次按键即收到 ACK |
| 快速连按 10 次 | 一次不丢（考验对端 3 层 FIFO） | 10 条 ACK，间隔约 290 ms，无丢失 |

## 代码位置

| 文件 | 内容 |
|---|---|
| `components/My_Can/my_can.c` | `can_send_device` 发命令、`can_receive_ack` 解析 ACK、`my_can_poll` bus-off 恢复状态机 |
| `components/UI_manager/device_manager.c` | `can_send_pending`（置位 → 发送 → 失败回滚） |
| `main/main.c` | `can_ack` 回调、`Task_OLED_Display` 中的超时扫描 |
| `hardware/README.md` | 帧格式与接线（0x100 / 0x101 命令、0x200 应答） |
