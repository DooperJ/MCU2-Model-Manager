# 车辆模型（`model-manager`）

车机上的小应用：预览、下载、切换中控屏里的自车模型，模型来自订阅的 GitHub / GitLab 公开仓库。独立的本地 git，依赖同级目录 `../MCU2-CarPlay/src` 里的绘制、日志和外壳进程源码（不修改它，路径可用 `-DCARPLAY=` 改）。

## 做法

- **差异包**：仓库只放替换和新增的文件。车机用自己的原厂包合成完整包（追加新文件、重写目录，其余字节不动），`mount --bind` 盖住 `/usr/tesla/UI/assets/ap_visualization.zip`，再重启 `apviz`。原厂文件从不改写，重启车机即恢复。
- **原厂包**：把所在文件夹另外 bind 挂载到 `/run/thirdparty/apviz-models/factory`，那里看到的始终是没被盖住的原厂包。
- **切换**：核对原厂包、车型、轮毂 → 确认不在行驶挡位 → 合成并回读校验 → 挂载 → 重启 `apviz` → 看日志。没有出帧，或日志报模型文件加载失败，就自动换回原厂。
- **中途被打断**（程序被杀、断电）：下次启动换回原厂，不再自动尝试那个模型。
- **车机重启后**：运行一次 `start.sh`，会在 P 挡时把上次选的模型换回来。系统升级后原厂包变了则停用，并给出提示。
- **订阅**：先用 git 的引用接口得到提交号（不受 GitHub API 次数限制），再按提交号取 `apviz.json` 和压缩包，每个文件核对大小和 SHA-256。
- **范围**：只接受 `Ego/` 和 `.import/` 下的文件。**这不能防住恶意脚本**：Godot 场景可以带程序，所以添加仓库时要用户确认信任。

| 文件 | 内容 |
| :--- | :--- |
| `src/source.*` | 仓库链接、清单、下载（调用 `curl`） |
| `src/zip.*` | 读 zip、合成 |
| `src/car.*` | 挂载、重启、日志判断、挡位 |
| `src/manager.*` | 任务线程、保存的状态、更新、回退 |
| `src/page.*`、`src/picture.*` | 页面与预览图 |
| `src/window.*` | 窗口、EGL、触控（来自 `remote-link`） |
| `factory/` | 原厂模型的预览图 |

## 模型仓库

根目录放 `apviz.json`，写好名称、版本和适用范围，再运行 `tools/pack.py <仓库>` 填入文件清单。可参考 RB22 仓库的 `apviz-models` 分支。

```json
{"format": 1, "models": [{
  "id": "rb22", "name": "F1 RB22", "version": "1.1", "author": "…", "description": "…", "changes": "…",
  "requires": {"cars": ["MODEL_3"], "wheels": ["PINWHEEL_18"], "base_sha256": ["原厂包的 SHA-256"]},
  "root": "resources", "pictures": "preview", "shot_titles": {"shot_flaps": "前后翼"}
}]}
```

- 预览图：`tools/render_preview.sh <完整包.zip> <输出目录>`，用车机的 Godot 渲染 36 张环绕图和 6 张状态图。
- 一个仓库可以放多个模型，但下载任何一个都会取整个仓库，图片和文件不宜过多。
- 发布新版：改 `version` 和 `changes`，重新运行 `pack.py`，提交并推送。

链接写法：`https://github.com/用户/仓库`、`https://gitlab.com/组/仓库`、`gitlab+https://自建地址/组/仓库`，末尾可加 `@分支或标签`。

## 编译、测试、部署

```sh
cmake -S . -B build && cmake --build build -j2 && ctest --test-dir build -j4
build/test_models page <预览图目录> <截图目录>      # 导出页面截图
build/test_cli <目录> package=… factory=… log=… sv=… gear=P -- check download rb22 use rb22 factory

ssh car-ssh sh -s < deploy/probe.sh                  # 只读检查：空间、网络、挡位的名称
./deploy/install-to-car.sh car-ssh                   # 只复制文件
ssh car-ssh 'sh /home/thirdparty/apviz-models/scripts/start.sh'
ssh car-ssh 'sh /home/thirdparty/apviz-models/scripts/register.sh'   # 黑屏约 10 秒，仅停车时
```

日志 `/run/thirdparty/apviz-models/log`，数据在 `/home/thirdparty/apviz-models/data`。远程添加仓库：编辑 `data/state/sources.json`（`{"sources":[{"link":"…"}]}`），再 `pkill -HUP -x apviz-modelsd`。

## 还没有在车上验证

- 挡位名称 `VAPI_shiftState` 是推测的。读不到时不会阻止切换，只靠页面上的“请保持 P 挡”确认，所以上车后要先用 `probe.sh` 查实。
- 车机访问 GitHub / GitLab、`apviz` 日志的判断、页面显示和触控。
