# 提线傀儡师专属动画资源

## 文件入口

- ext_plants/Puppeteer.reanim
- ext_plants/Puppet.reanim

使用原生 Reanimation 分层轨道和逐帧变换，不使用整张角色序列帧替代骨骼结构。

## 首领动画

| 轨道 | 动作 |
|---|---|
| anim_enter | 从上方降落 |
| anim_summon | 操纵控制器并召唤傀儡 |
| anim_idle | 常态操纵 |
| anim_idle2 | 常态备用 |
| anim_exposed | 傀儡死亡后的虚弱状态 |
| anim_exit | 收线并升空 |
| anim_walk | 行走及原生初始化 |
| anim_pull | 牵引植物 |
| anim_death | 死亡 |

## 傀儡动画

| 轨道 | 动作 |
|---|---|
| anim_idle | 等待 |
| anim_walk | 行走 |
| anim_eat | 啃食 |
| anim_return | 返回本体 |
| anim_death | 死亡 |

## 分层及牵引锚点

头、帽子、躯干、上下臂、手、上下腿、脚和控制器分别提供透明PNG。
各部件应保留独立旋转中心，禁止将牵引线绘入贴图。

当前运行时兼容锚点：

- Zombie_outerarm_upper
- Zombie_outerarm_hand
- anim_head1

专属锚点优先于兼容锚点。
角色的整体升降及植物的跨格移动由游戏逻辑负责，不在贴图中重复制作位移。

## 当前状态

已接入独立资源类型及缺失资源回退。
尚未取得正式美术素材，尚未验证专属资源实际加载效果。

## 专属锚点补充

正式资源应提供无贴图的独立变换轨道：

- anchor_controller：控制器出线位置。
- anchor_shoulder：傀儡肩部连接位置。
- anchor_head：头部连接位置。

引擎优先读取专属轨道，缺失时回退原僵尸轨道。
锚点需与对应部件逐帧同步，不能仅提供静态坐标。

rig-template.json 是制作清单及初始坐标参考。
正式贴图及像素支点确定后，由骨骼模板生成对应动画文件。
