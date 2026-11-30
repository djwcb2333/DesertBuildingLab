# 沙漠建筑实验室 v0.4.9-ui.2 · 公开美术自动安装与目录迁移

解决同事从 GitHub 同步插件后，模块卡片显示“配方／未配置”、建筑退回白模的问题。此前公开样例存在于仓库 Examples 中，却没有被自动安装到 Unreal 项目 Content，默认 Style 搜索也未包含公开套件。

## 使用方式

- 完整下载或更新仓库，保留 Examples，安装在项目 Plugins/DesertBuildingLab 后重新编译 Editor 目标。
- 首次打开建筑设计器，自动安装公开预设（当前106项）并选择可用默认 Style；现有私有开发套件和自定义 Style 仍可使用。
- 右栏新增“公开预设美术目录（Content 内）”，可以安装／检查或输入新目录后迁移。Unreal AssetTools 移动整棵管理目录并维护已有引用；项目级设置存入 Config/DesertBuildingLab.ini。
- 以后添加到该管理目录的美术资产也会随整目录迁移。新增或缺失公开预设补装到当前配置目录，不覆盖同名已有资产。
- 目标必须为独立空目录（或仅存在兼容重定向），有实际资产时拒绝，不吞并无关项目资源。保留供原路径引用的重定向；失败时保留待恢复迁移记录。
- 首次加载的模型编译完成后，独立模块预览自动刷新。可继续使用原来编辑、保存和构建流程。

团队变更美术目录后，请同步新的 Content、旧路径的重定向及项目 Config，不能只提交插件源码。用于每栋建筑独立保存的资源组若在管理目录外，保留原位。第三方开发资产未加入公开发布。

[安装与迁移完整指南](https://github.com/djwcb2333/DesertBuildingLab/blob/main/Docs/PublicArtInstallation.md) · [离线图文手册](https://github.com/djwcb2333/DesertBuildingLab/blob/main/Docs/Manual.html) · [专项验证记录](https://github.com/djwcb2333/DesertBuildingLab/blob/main/Docs/Verification_0.4.9-ui.2.json)

验证环境为 Windows 64 位 / UE5.8.4。历史 UE5.8.2 的 168 项设计器、0.4.8结构专项与0.4.7公开样例检查不在本次全量重跑范围；尚未建立所有引擎版本及操作系统兼容矩阵。

本轮通过：Editor 编译、首次安装与迁移 18/18、重启补装与第二次迁移 17/17、真实 Slate 设计器默认 Style/正式网格/材质引用与目录保护 12/12。另有 Windows 离线安装脚本的缺失文件补齐、重复执行和不覆盖修改文件检查。Slate 测试使用原生 API，未声称物理鼠标全覆盖。
