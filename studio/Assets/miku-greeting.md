# 初音問候動畫

`miku-greeting.vmd` 是透過 Studio 的 **New motion、骨骼姿態欄位與 Insert key、Export VMD** 製作的原創六秒示例，時間基準為 30 fps、共 180 幀。

動作安排：

- 第 0–36 幀：雙臂自然放下，頭部及上半身輕點致意，再回正。
- 第 36–72 幀：抬起右手。
- 第 72–138 幀：手腕來回揮動，頭部稍微側傾。
- 第 138–180 幀：放下右手並回到起始姿態，可循環播放。

使用標準日文 MMD 骨骼：`右腕`、`右ひじ`、`右手首`、`左腕`、`頭`，以及模型存在時的 `上半身`。不依賴 IK、表情 morph、MMD 物理或 PMX 附加骨骼約束；不包含第三方模型或動作資料。

在 Studio 選取已放置的初音模型，按 **Animation → Load animation…** 選擇此檔案，再按播放。使用 **Edit animation** 可繼續修改各骨骼的關鍵幀；編輯副本預設儲存為通用 `.animation.json` 文件。

可重現製作流程：

```text
FyuuStudio.WorkspaceSmokeTests --make-greeting <初音模型.zip> "Direct3D 12" <新的輸出檔.vmd>
```

流程會使用獨立測試工作區，不修改原模型、原工程或既有輸出檔。示例適用儲存庫的授權條款。
