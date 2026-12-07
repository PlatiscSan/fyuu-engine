# Miku wave example

`miku-wave.vmd` is an original six-second, 30 fps, FK-only greeting authored for this Studio example. It contains 50 bone keys for `右腕`, `右ひじ`, `右手首`, `左腕`, and `頭`, with no facial, camera, lighting, IK or physics animation. No third-party motion data or model geometry is included.

Select a placed MMD model in Studio, then choose **Animation → Load animation…** and select this file. The model must expose compatible Japanese bone names. Models with different append/twist-bone rules may need additional animation support; this is not a full MMD evaluator. The editor uses format-neutral tracks and saves working copies as `.animation.json`.

The deterministic source is `MmdMotion.WriteExample`. Regenerate with `WorkspaceSmokeTests --write-vmd <output.vmd>` and rebuild Studio to copy it into the application output. The example is provided under the repository's applicable license.
