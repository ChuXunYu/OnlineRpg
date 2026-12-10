# OnlineRpg v2.1 — C++ 在线回合制 RPG（Web 网页端 + 终端双客户端）

[![OnlineRpg CI](https://github.com/ChuXunYu/OnlineRpg/actions/workflows/ci.yml/badge.svg)](https://github.com/ChuXunYu/OnlineRpg/actions/workflows/ci.yml)

基于纯 C++17 + 原生 Socket（Winsock/POSIX）+ SQLite3 构建的多人在线 RPG 游戏，**服务端内置零依赖 HTTP + WebSocket（RFC 6455）网关**。启动服务端后，既可以直接在浏览器打开暗黑奇幻风格 Web 界面游玩，也可以继续使用原 C++ 终端客户端，两者共享同一大厅与 PvP/PvE 战斗系统。

## 核心玩法与特性 (v2.1)

- **全新暗黑奇幻 Web 网页端（零依赖内置网关）**
  - 启动 `server` 后直接访问 `http://127.0.0.1:8080` 即可游玩，支持登录/注册与 4 职业卡片选择。
  - 冒险者大厅集成了 **PvE 副本卡片、角色档案与经验条、冒险者商店一键购装、Top 10 排行榜**，以及右侧独立的 **在线玩家列表与实时酒馆聊天室**（异步聊天与 PvP 决斗邀请弹窗绝不打断当前操作）。
  - 战斗竞技场具备动态 HP/MP 进度条、受击抖动反馈、状态徽章、实时冷却技能按钮（支持键盘 `0-3` / `H` / `M` 快捷键）与战后结算弹窗。
- **四大差异化职业（各 4 个技能 + 专属机制与被动天赋）**
  - **Warrior（战士）**：怒气机制，受击与普攻回怒；低血量触发被动「钢铁意志」（防御 +30%）；雷霆重击（眩晕）、钢铁壁垒（回血+铁壁）、狂暴顺劈（流血）。
  - **Mage（法师）**：奥术护盾机制，每回合被动「魔力涌动」自动回蓝；烈焰火球（灼烧）、冰霜新星（减速+冰冻）、奥术护盾（护盾+净化）。
  - **Assassin（刺客）**：能量与连击点爆发机制，高暴击/高闪避；淬毒之刃（剧毒）、暗影步（高闪避+下次必暴）、剔骨终结（消耗连击点爆发）。
  - **Paladin（圣骑士）**：攻守兼备，施放技能触发被动「圣光庇护」自愈；制裁之锤（眩晕）、圣光术（强疗+净化）、祝福护佑（铁壁+再生）。
- **深度回合制战斗与 4 阶 PvE 副本**
  - 支持暴击、闪避、灼烧、中毒、流血、再生、铁壁、狂怒、减速、暗影闪避、眩晕、必暴等 10 种状态效果、技能冷却校验与战斗内红/蓝药水。
  - 单人即可挑战 4 阶副本：**哥布林掠夺者 (Lv.1)**、**狂暴兽人督军 (Lv.3)**、**寒冰巫妖·凯尔 (Lv.5)**、**炎魔古龙·伊格尼斯 (Lv.8 Boss)**。
- **RPG 成长、经济、装备与安全保障**
  - SQLite 持久化经验升级、金币、战绩、药水与 8 件武器/防具，并支持旧表自动迁移。
  - 密码采用加盐 **PBKDF2-SHA256** 存储；协议具备反斜杠转义防注入；全链路并发安全并支持优雅关闭。

## 免编译直接体验（Releases）

前往本仓库的 [Releases](https://github.com/ChuXunYu/OnlineRpg/releases) 页面下载对应系统（Windows / Linux / macOS）的预编译压缩包，解压后包含 `server`、`client` 与 `web/` 目录：

```bash
# Linux / macOS
./server 8888 data/game.db 8080

# Windows (PowerShell)
.\server.exe 8888 data/game.db 8080
```

随后在浏览器打开 `http://127.0.0.1:8080` 即可游玩，或运行 `./client 127.0.0.1 8888` 使用终端客户端联机。

## 从源码构建与运行

### Linux / macOS
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# 启动服务器（参数：TCP端口 数据库路径 Web端口，默认 8888 data/game.db 8080；Web端口填 0 可禁用网页端）
./build/bin/server 8888 data/game.db 8080

# 或一键构建、跑单测并启动服务
./demo.sh
```

### Windows (PowerShell + MSVC / MinGW)
```powershell
# 可选：检查 CMake 与编译器环境
.\check_env.ps1

# 一键构建 Release 版本并运行单元测试
.\build.ps1

# 按脚本末尾提示的路径启动服务端（MSVC 多配置在 build\bin\Release\，MinGW/Ninja 在 build\bin\）
.\build\bin\Release\server.exe 8888 data/game.db 8080
```

## 质量保障与自动化测试

仓库配置了跨平台 GitHub Actions CI 矩阵，每次推送均自动执行：

- **四平台构建与单元测试**：Ubuntu GCC、Ubuntu Clang、Windows MSVC、macOS AppleClang。
- **内存与并发检测 + 模糊测试**：ASan + UBSan 与 TSan 下运行全部单元测试及 `tests/stress_and_fuzz.py`（20 客户端并发压测 + 畸形 HTTP/WebSocket/TCP 帧与 Slowloris 超时防护测试）。
- **真实浏览器 E2E 测试**：Playwright Chromium 运行 `tests/web_e2e.js`，校验 JS 语法、DOM ID 绑定、注册登录、大厅商店/排行榜与 PvE 战斗交互零报错。
