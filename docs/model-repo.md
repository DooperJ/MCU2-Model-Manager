# 模型仓库的目录与文件规范

适用于所有给“车辆模型”应用使用的仓库。内置仓库是 `DooperJ/tesla-apviz-models`，本地在 `/root/code/Model/publish`，直接用 `main` 分支。

## 仓库

```text
README.md
apviz.json                    # 清单，每个模型一项
models/<id>/resources/        # 与原厂包不同的文件，路径与 ap_visualization.zip 内一致（含隐藏的 .import/）
models/<id>/preview/          # spin_00…71.jpg 环绕图（每 5° 一张），shot_*.jpg 状态图，960×600
```

- `<id>`：小写字母和数字，发布后不再改，例如 `rb22`、`sf26`。应用靠它认出是同一个模型。
- 只放 `Ego/` 和 `.import/` 下的文件，不放完整的 `ap_visualization.zip`、源模型、参考照片或原厂文件。
- 不能删除原厂包里的文件。
- 同一时间只用一个模型，所以各模型在包内可以都用 `Ego/F1/` 这样的路径，不会冲突。
- 版本 `1.0`、`1.1` 递增。**内容变了就要升版本**，已发布的版本不改内容。

## `apviz.json` 里手写的部分

```json
{
 "id": "sf26", "name": "F1 SF-26", "version": "1.0", "author": "DooperJ",
 "description": "两句话以内：是什么车，有哪些动作。",
 "changes": "这一版改了什么，一句话。",
 "requires": {
  "cars": ["MODEL_3"], "wheels": ["PINWHEEL_18"],
  "base_sha256": ["de19bdb307f9d75a5684745602d7da0356d2a789592e6d827d0462460f74bcce"]
 },
 "root": "models/sf26/resources", "pictures": "models/sf26/preview",
 "shot_titles": {"shot_flaps": "前后翼"}
}
```

`files`、`preview`、`download_size` 由工具填写，不要手改。

## 导入一个成品包

内置仓库的两款车用 `/root/code/Model/tools/release.sh <id> <版本>`，它会调用下面两个工具，流程见 `/root/code/Model/CLAUDE.md`。单独使用：

```sh
cd <仓库>                    # 先在 apviz.json 写好该模型的条目
/root/code/CarPlay.V2/model-manager/tools/import_model.py . sf26 <成品包>
/root/code/CarPlay.V2/model-manager/tools/pack.py --check .
```

它从成品包里取出与原厂包不同的文件，渲染预览图，更新清单。成品包有多余或缺少的文件会报错。

## 完整包

不进 git，也不留在开发机。存放在工作站 `/srv/ai/car-model/release/<id>-v<版本>/`，本地 `/root/code/Model/release/<id>-v<版本>/` 只有 `README.md` 和 `SHA256SUMS`。

## 提交与推送

每个模型的每个版本一个提交。推送到公开仓库要先得到用户同意。
