# 提线傀儡师

竞速模式巡回首领，通过操纵傀儡、牵引植物和召唤普通僵尸辅助进攻。

## 战斗机制

- 本体生命13500，傀儡生命2700。
- 按玩家席位顺序巡回，单场停留30秒，跨场地继承生命。
- 傀儡被击破后，本体进入8秒破防状态。
- 植物牵引保留原植物对象及叠层关系，移动时间0.9秒。
- 本体死亡后结束巡回。

## 联机

服务端维护巡回归属、代次及生命状态。
客户端通过 PUPPETEER 获取状态，通过 PUPPETEER_END 报告离场及死亡。

服务端配置 boss_puppeteer.enabled 控制启用，默认关闭。

## 资源

动画轨道及锚点见 art-contract.md，部件清单见分层贴图规格.txt。

贴图采用2x RGBA PNG，支点使用原始像素坐标。

资源转换：

    python3 validate_art.py rig-template.json <资源目录> <支点JSON> rig.json
    python3 build_skeleton.py rig.json <资源目录>/ext_plants

生成的动画与贴图一并打入 ext_plants.pak。
缺少专属资源时使用普通僵尸动画。

## 验证

ARM64构建、服务端308项测试及专属动画资源加载通过。
正式贴图和多人战斗效果待联调。
