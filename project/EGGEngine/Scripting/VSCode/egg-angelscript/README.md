# EGGEngine AngelScript

EGGEngine のスクリプト (*.as) に色を付け、補完の候補を出します (Visual Studio の C++ に近い色)。

- 型・クラス・enum : 水色がかった緑 / 関数・メソッド : 黄色 / ローカル変数 : 水色 / 引数 : 灰色 / メンバ変数 : 白
- 数字 : 薄い緑 / 文字列 : オレンジ / キーワード : 青 / if・for・return など : ピンク / コメント : 緑
- () {} [] は入れ子ごとに色が変わる (VSCode の Bracket Pair Colorization)

## 補完

- `KeyCode::` `Input::` `Mathf::` などの後ろ : その中の値・関数の一覧
- `transform.` `gameObject.transform.position.` `enemies[0].` `cast<Health>(x).` などの後ろ : その型のメンバ (メンバ変数・関数) の一覧
- 名前を打ち始めたとき (Ctrl+Space) : ローカル変数・自分のクラスのメンバ・名前空間・型・関数
- 関数の `(` の中 : 引数の名前と型 (同じ名前の関数がいくつかあれば、上下で切り替え)
- 名前の上にマウス : 宣言と説明
- 候補は `as.predefined` (エンジンが作る API の全部) とワークスペースの `*.as` から集めます。説明はスクリプトのコメント → EGGEngine のリファレンスの順
- AngelScript Language Server (angel-lsp) が入っていると二重になるので、補完は出しません (設定 `eggAngelscript.completion` を `on` にすると出す)

エディタ (EGGEngine) がスクリプトを開くときに自動で入れます。
