# EGG ENGINE ロゴ (3D)

Release の起動演出用の 3D モデル。RE ENGINE のロゴのような「厚みのある磨いたガラス / クローム」の質感を出すための形と凹凸を持たせてある。

## ファイル
| ファイル | 中身 |
|---|---|
| EGGLogo_Emblem.obj / .mtl | エンブレム (割れた殻 + 煙)。表はふっくらしたレンズ状の丸い面取り、裏は浅いふくらみ。輪郭は表と裏が共有 (閉じた形) |
| EGGLogo_Wordmark.obj / .mtl | 「EGG ENGINE」の文字。細い丸い面取り |
| *_BaseColor.png | 下地の色。銀 (指紋・拭き跡で少し暗い所がある) |
| *_MetallicRoughness.png | G = 粗さ、B = 金属 (glTF と同じ)。ほぼ鏡 (0.05)、拭き跡・指紋のくもり、細かい擦り傷。面取りの縁は特に滑らか (縁が鋭く光る) |
| *_Normal.png | 凹凸 (OpenGL 形式)。手で流し込んだガラスのようなゆるいうねり + 細かい擦り傷 |
| *_Occlusion.png | パーツ同士が近づいている所のくぼみの暗さ |

## 置き方
- 向き : 表が -Z を向いている (カメラが -Z 側から +Z を見ると正面)。1 単位 = 元の画像の 80px
- エンブレム : 原点 = 殻の一番下の中央。大きさ 約 4.6 x 6.7、厚み 約 0.22
- 文字 : 原点 = 文字の中心。大きさ 約 10.5 x 0.71
- ロゴ画像と同じ並びにするなら、文字はエンブレムの原点から (0, -1.27, 0)

## マテリアル (MaterialComponent)
- baseColor (1, 1, 1) / metallic 1.0 / roughness 1.0 (マップの値がそのまま効く)
- baseMap = *_BaseColor.png、metallicRoughnessMap = *_MetallicRoughness.png、normalMap = *_Normal.png (OpenGL)、occlusionMap = *_Occlusion.png

## 質感を RE ENGINE に寄せるコツ
- 背景は真っ黒、環境マップは暗いスタジオ (大きな柔らかい光 1 つ + 細い縦長の光を左右に)。クロームは映り込む物の形がそのまま質感になる
- ブルームを少し + 露出は低め。縁のハイライトだけが白く飛ぶくらい
- 床に反射 (文字の下) を置くとさらに近づく
