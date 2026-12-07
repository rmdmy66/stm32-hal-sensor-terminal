# Git 与 GitHub 使用手册（本项目管理版）

## 1. 当前仓库状态

本地 `main` 已跟踪 `origin/main`，远程仓库是 [rmdmy66/stm32-hal-sensor-terminal](https://github.com/rmdmy66/stm32-hal-sensor-terminal)。日常发布从 [第 7 节](#7-更新已有的-github-仓库) 开始。第 2–6 节供在另一台电脑配置身份或新建仓库时参考。

## 2. 一次性配置提交身份

把名字和邮箱换成你的 GitHub 信息：

```powershell
git config --global user.name "你的名字"
git config --global user.email "你的邮箱"
```

如果只想对当前项目生效：

```powershell
git -C "D:\mcu+freertos项目" config user.name "你的名字"
git -C "D:\mcu+freertos项目" config user.email "你的邮箱"
```

建议使用 GitHub 的 noreply 邮箱保护隐私。GitHub 设置里开启后，格式通常是：

```text
你的GitHub用户名@users.noreply.github.com
```

检查：

```powershell
git config user.name
git config user.email
```

## 3. 第一次提交

```powershell
cd "D:\mcu+freertos项目"
git status
git commit -m "chore: initialize STM32F103C8T6 project"
git log --oneline
```

提交信息建议使用英文类型前缀：

- `feat:` 新功能
- `fix:` 修 bug
- `docs:` 文档
- `test:` 测试
- `chore:` 工程配置

例子：

```text
feat: add USART1 printf retarget
fix: recover I2C bus after sensor timeout
docs: update F103 wiring table
test: add frame parser CRC cases
```

## 4. 在 GitHub 创建仓库

1. 打开 GitHub，点右上角 `+ -> New repository`。
2. 仓库名建议：`stm32-f103-sensor-terminal`。
3. 选择 `Public` 或 `Private`。如果希望公开展示项目，选 Public。
4. **不要**勾选 `Add a README file`、`.gitignore`、`license`，因为本地已经有文件。
5. 点 `Create repository`。
6. 复制 HTTPS 地址，例如：

```text
https://github.com/你的用户名/stm32-f103-sensor-terminal.git
```

## 5. 关联远程仓库并推送

```powershell
cd "D:\mcu+freertos项目"
git remote add origin https://github.com/你的用户名/stm32-f103-sensor-terminal.git
git branch -M main
git push -u origin main
```

以后只需要：

```powershell
git push
```

## 6. 认证方式怎么选

GitHub 不接受账户密码作为 Git 密码。三选一：

### 方式 A：GitHub Desktop（最适合新手）

1. 安装 GitHub Desktop，登录 GitHub。
2. `File -> Add local repository`。
3. 选择 `D:\mcu+freertos项目`。
4. 点 `Publish repository`，填写仓库名和公开/私有。
5. 以后在界面里点 `Commit` 和 `Push` 即可。

### 方式 B：Personal Access Token（命令行）

1. GitHub 头像 -> `Settings` -> `Developer settings`。
2. `Personal access tokens` -> `Fine-grained tokens`。
3. 生成 token，给目标仓库 `Contents: Read and write` 权限。
4. 执行 `git push` 时：
   - 用户名：你的 GitHub 用户名
   - 密码：粘贴 token，不是账户密码
5. token 不要发到聊天、截图或提交到仓库。

### 方式 C：GitHub CLI

如果安装了 GitHub CLI：

```powershell
gh auth login
gh repo create stm32-f103-sensor-terminal --public --source=. --remote=origin --push
```

## 7. 更新已有的 GitHub 仓库

### 7.1 提交第二周工程和第三周手册

在 PowerShell 切到仓库根目录，检查分支和改动。此处的命令针对 `main` 分支。

```powershell
Set-Location "D:\mcu+freertos项目"
git status --short --branch
git remote -v
git diff -- docs/week2.md
```

先保存第二周工程。新目录在暂存后才能用 `git diff --cached` 检查。源码、`.ioc`、CubeIDE 工程配置、链接脚本和工程依赖都应出现在提交里。当前 `.gitignore` 会过滤 `Debug/`、`.settings/`、`.mxproject` 和常见构建产物。

```powershell
git add -- docs/week2.md project/sensor_terminal_week2
git diff --cached --stat
git diff --cached --name-only
git commit -m "feat: add week 2 FreeRTOS sensor terminal"
```

再提交第三周手册、Git 指南和 README 入口。

```powershell
git add -- README.md docs/week3.md docs/git_github_guide.md
git diff --cached --stat
git diff --cached --check
git commit -m "docs: add week 3 reliability lab"
git push origin main
```

`git add` 选择下次提交要包含的文件，`git commit` 将这批改动保存为本地版本，`git push` 把本地提交上传到 GitHub。上传后在仓库首页切到 `main`，打开 **Commits** 检查两条提交，再从 README 点进第三周手册。

### 7.2 日常更新

开始修改前，先确认工作区状态，再同步最新提交。

```powershell
git status --short
git pull --ff-only
```

完成一个可验证的小功能后，提交并推送。

```powershell
git status --short
git diff
git add -- 你这次修改的文件路径
git diff --cached --stat
git commit -m "feat: monitor task progress with independent watchdog"
git push
```

把 `git add` 后的路径和提交信息换成这次的改动。如果推送报 `non-fast-forward`，先把本地改动提交好，参照 [常见问题](#rejected-non-fast-forward) 同步远程提交，解决冲突后再推送。

## 8. 分支工作流（可选）

做一个较大的功能时：

```powershell
git switch -c feature/uart-dma
```

完成后：

```powershell
git add .
git commit -m "feat: add USART1 DMA IDLE receiver"
git push -u origin feature/uart-dma
```

然后在 GitHub 上发起 Pull Request，合并到 `main`。

## 9. 常用检查命令

```powershell
git status                 # 当前改了什么
git diff                   # 未暂存的差异
git diff --staged          # 已暂存的差异
git log --oneline --graph  # 提交历史
git remote -v              # 远程仓库地址
git branch -vv             # 本地分支和跟踪关系
git show --stat HEAD       # 最近一次提交的文件
```

## 10. 常见问题

### `src refspec main does not match any`

还没有提交。先执行 `git commit`，再推送。

### `Authentication failed`

GitHub 不再接受账户密码。改用 GitHub Desktop、PAT 或 GitHub CLI。

### `rejected non-fast-forward`

远程比本地新。先拉取：

```powershell
git pull --rebase origin main
git push
```

### `dubious ownership`

项目目录所有者和当前 Git 用户不一致。只对当前目录放行：

```powershell
git config --global --add safe.directory "D:/mcu+freertos项目"
```

### 不想提交构建产物

先检查 `.gitignore` 是否覆盖 `Debug/`、`Release/`、`.metadata/`、`.settings/`、`*.o`、`*.elf`、`*.hex`。已经误加时：

```powershell
git rm -r --cached Debug
git commit -m "chore: stop tracking build output"
```

### `LF will be replaced by CRLF`

这是 Windows 换行提示，通常不影响。项目已加入 `.gitattributes` 统一文本文件换行。

## 11. 本项目建议的提交节奏

| 阶段 | 提交信息示例 |
|---|---|
| 第 0 课 | `feat: add F103 LED and USART1 log` |
| UART DMA | `feat: add USART1 DMA IDLE receiver` |
| 环形缓冲 | `feat: add UART ring buffer` |
| ADC | `feat: add TIM triggered ADC DMA sampling` |
| I2C | `feat: add SHT30 I2C driver` |
| FreeRTOS | `feat: split acquisition and communication tasks` |
| 协议 | `feat: integrate frame parser and CRC16` |
| 上位机 | `feat: add Python serial plotter` |
| 可靠性 | `fix: recover I2C bus after timeout` |

