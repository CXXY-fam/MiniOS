# 在 CLion 中完成首次提交

1. 组长确认左上角为 main。按 Ctrl+K 打开 Commit，展开 Unversioned Files（尚未纳入 Git 的文件）。
2. 勾选初始源码、文档、工具、两个 bin/*.dll、配置模板、.run 运行配置与 .idea/encodings.xml。若文件仍在未跟踪组，可选中后右键 Git → Add，再核对 Changes。
3. 排除 common/MemberConfig.h、个人日志、exe、构建目录和其他 IDE 私有设置。log/README.txt 可以提交。
4. 输入 `chore: 导入 MiniOS 学生工程并配置 CLion 和团队文档`，点 Commit。此时本地已有一个版本。
5. 按 Ctrl+Shift+K，核对 main → origin/main 和仓库 Roxy0mo/MiniOS，点 Push。刷新 GitHub，检查 README 和提交记录。
6. 后续从 main 创建个人分支。点左上角 main → New Branch，组长输入 leader 并勾选 Checkout branch。第一次提交未推送前先不要切换分支。

如果推送被拒绝，先检查远端更新与账号权限，保留完整错误信息，避免 Force Push。
