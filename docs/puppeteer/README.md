# 提线傀儡师

竞速模式巡回首领，通过操纵傀儡、牵引植物和召唤普通僵尸辅助进攻。

## 战斗机制

- 本体生命 13500，傀儡生命 2700。
- 按玩家席位顺序巡回，单场停留 30 秒，跨场地继承生命。
- 傀儡被击破后，本体进入 8 秒破防状态。
- 植物牵引保留原植物对象及叠层关系，移动时间 0.9 秒。
- 本体死亡后结束巡回。

## 联机与扩展槽位

- 服务端维护巡回归属、代次及生命状态；客户端通过 `PUPPETEER` 获取状态，通过 `PUPPETEER_END` 报告离场及死亡。
- 服务端配置 `boss_puppeteer.enabled` 控制启用，默认关闭。
- 客户端资源登记在 `ExtensionPlants.h` 槽位 `7`（`ExtensionPlants::PuppeteerSlot = 7`），目录前缀为 `ext_zombies/puppeteer/`。

## 离线资源与增量打包

- 美术与骨骼产物（33 张 2× RGBA PNG + 2 份 `.reanim`）与离线制作脚本统一存放在仓库外工作目录 `D:\pvz2_work\boss\puppeteer\`，**严禁提交入 Git**。
- 动画轨道与锚点规格见 `art-contract.md`。
- 在主仓根目录使用增量打包模式合入现有 `ext_zombies.pak`（保留其他既有僵尸槽位零漂移）：

```powershell
python -B Tools/Scripts/Pack-ExtZombies.py --base-pak <现有 ext_zombies.pak 路径> --puppeteer D:\pvz2_work\boss\puppeteer -o <输出 ext_zombies.pak 路径>
```

- 缺少专属资源时回退使用普通僵尸动画（`reanim/Zombie.reanim`）。
