# 提线傀儡师专属动画资源

## 包内路径与槽位

- 扩展包目录：`ext_zombies/puppeteer/`（登记于 `ExtensionPlants::PuppeteerSlot = 7`）
- 首领骨骼：`ext_zombies/puppeteer/Puppeteer.reanim`（18 张 2× RGBA PNG，30 轨道，186 帧，12 FPS）
- 傀儡骨骼：`ext_zombies/puppeteer/Puppet.reanim`（15 张 2× RGBA PNG，24 轨道，127 帧，12 FPS）
- 合计 33 张透明 PNG + 2 份 `.reanim`，离线存放于 `D:\pvz2_work\boss\puppeteer\`，通过 `Tools/Scripts/Pack-ExtZombies.py --puppeteer` 增量合入 `ext_zombies.pak`。

使用原生 Reanimation 分层轨道和逐帧变换，不使用整张角色序列帧替代骨骼结构。

## 首领动画（`Puppeteer.reanim`，186 帧）

| 轨道 | 帧区间 | 帧数 | 动作 |
|---|---|---|---|
| `anim_enter` | 0–17 | 18 | 从上方降落 |
| `anim_summon` | 18–29 | 12 | 操纵控制器并召唤傀儡 |
| `anim_idle` | 30–53 | 24 | 常态操纵 |
| `anim_idle2` | 54–77 | 24 | 常态备用 |
| `anim_exposed` | 78–101 | 24 | 傀儡死亡后的虚弱状态 |
| `anim_exit` | 102–125 | 24 | 收线并升空 |
| `anim_walk` | 126–149 | 24 | 行走及原生初始化 |
| `anim_pull` | 150–161 | 12 | 牵引植物 |
| `anim_death` | 162–185 | 24 | 死亡 |

部件贴图（18 张，位于 `ext_zombies/puppeteer/`）：
`Puppeteer_cape.png`、`Puppeteer_leg_far_upper.png`、`Puppeteer_leg_far_lower.png`、`Puppeteer_foot_far.png`、`Puppeteer_leg_near_upper.png`、`Puppeteer_leg_near_lower.png`、`Puppeteer_foot_near.png`、`Puppeteer_torso.png`、`Puppeteer_hat.png`、`Puppeteer_arm_far_upper.png`、`Puppeteer_arm_near_upper.png`、`Puppeteer_head.png`、`Puppeteer_arm_far_lower.png`、`Puppeteer_book.png`、`Puppeteer_hand_far.png`、`Puppeteer_arm_near_lower.png`、`Puppeteer_controller.png`、`Puppeteer_hand_near.png`。

## 傀儡动画（`Puppet.reanim`，127 帧）

| 轨道 | 帧区间 | 帧数 | 动作 |
|---|---|---|---|
| `anim_idle` | 0–23 | 24 | 等待 |
| `anim_walk` | 24–47 | 24 | 行走 |
| `anim_eat` | 48–87 | 40 | 啃食 |
| `anim_death` | 88–111 | 24 | 死亡 |
| `anim_return` | 112–126 | 15 | 返回本体 |

部件贴图（15 张，位于 `ext_zombies/puppeteer/`）：
`Puppet_leg_far_upper.png`、`Puppet_leg_far_lower.png`、`Puppet_foot_far.png`、`Puppet_torso.png`、`Puppet_leg_near_upper.png`、`Puppet_leg_near_lower.png`、`Puppet_foot_near.png`、`Puppet_head.png`、`Puppet_jaw.png`、`Puppet_arm_far_upper.png`、`Puppet_arm_far_lower.png`、`Puppet_hand_far.png`、`Puppet_arm_near_upper.png`、`Puppet_arm_near_lower.png`、`Puppet_hand_near.png`。

## 分层及牵引锚点

各部件采用 2× RGBA PNG（宽高为正偶数且不超过 4096 像素），保留独立旋转中心，禁止将牵引线绘入贴图。角色的整体升降及植物的跨格移动由游戏逻辑负责。

无贴图独立变换锚点轨道：

- `anchor_controller`：控制器出线位置（首领与傀儡）
- `anchor_shoulder`：肩部连接位置（首领与傀儡）
- `anchor_head`：头部连接位置（首领与傀儡）
- `anchor_mouth`：嘴部锚点（傀儡，配合 `jaw` 轨道）

当前运行时兼容回退锚点（专属锚点优先）：

- `Zombie_outerarm_upper`
- `Zombie_outerarm_hand`
- `anim_head1`
