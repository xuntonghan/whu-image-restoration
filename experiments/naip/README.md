# 外部验证样本

8 张 448 × 448 的自然色航片来自美国农业部 NAIP，由 [USGS The National Map](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer/) 提供。服务说明标明公共领域属性。[sources.csv](sources.csv) 给出中心经纬度、约 0.78 米的地面采样间距、文件 SHA-256 和每张图的导出链接。输出像素间距取决于请求范围，传感器原始分辨率可能不同。服务底图随时间更新，以仓库中的文件和校验值为准。

每幅图只用于测试。C++ 测试程序先模拟退化，再让 V2 和 V3 复原同一输入。样本编号参与随机数种子的计算，请保留原文件名。题目复原程序没有读取这些文件的接口。

在项目根目录执行以下命令，标准输出是逐图评分，第一个参数指定误差分布的保存位置。

```sh
./build/external build/profile_naip.csv experiments/naip/*.png > build/benchmark_naip.csv
```
