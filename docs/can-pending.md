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

## 已知缺口：ACK 没有带值

现在的确认判据是"ID + 设备号匹配"，不是"值匹配"。连续按两下时，如果第二条命令在 STM32 侧被软件 FIFO 丢弃（硬件已 ACK、软件没读走），第一条的 ACK 会把 `state` 直接设成**最新**的 `pending_state`，而硬件停在上一个值——屏幕与硬件静默分叉，且因为 pending 已经被清空，不会再触发超时告警。

修法：ACK 帧带上执行值（`data = {value, device_number}`），回调里比对 `value == pending_state` 才确认，否则保持 pending 等超时。

## 代码位置

| 文件 | 内容 |
|---|---|
| `components/My_Can/my_can.c` | `can_send_device` 发命令、`can_receive_ack` 解析 ACK、`my_can_poll` bus-off 恢复状态机 |
| `components/UI_manager/device_manager.c` | `can_send_pending`（置位 → 发送 → 失败回滚） |
| `main/main.c` | `can_ack` 回调、`Task_OLED_Display` 中的超时扫描 |
| `hardware/README.md` | 帧格式与接线（0x100 / 0x101 命令、0x200 应答） |
