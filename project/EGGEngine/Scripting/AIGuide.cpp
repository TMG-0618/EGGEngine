#include "AIGuide.h"
#include "EGGEngine/Core/ProjectPaths.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace EGGEngine::AIGuide {

    namespace {

        bool ReadFile(const fs::path& path, std::string& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return false;
            std::ostringstream s;
            s << in.rdbuf();
            out = s.str();
            return true;
        }

        // 中身が同じなら書かない (git に毎回変更が出ないように)
        bool WriteIfChanged(const fs::path& path, const std::string& text) {
            std::string current;
            if (ReadFile(path, current) && current == text) return true;
            std::error_code ec;
            if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            return static_cast<bool>(out);
        }

        // 印の付いたファイル (または無いファイル) だけ書いてよい
        bool IsOurs(const fs::path& path) {
            std::string current;
            if (!ReadFile(path, current)) return true;
            if (current.rfind("\xEF\xBB\xBF", 0) == 0) current.erase(0, 3);
            return current.rfind(kMarker, 0) == 0;
        }

        const char* const kNotesTemplate =
            "# AI_NOTES.md\n"
            "\n"
            "このファイルに書いたことは、EGGEngine がプロジェクトを開いたときに AGENTS.md / CLAUDE.md /\n"
            ".github/copilot-instructions.md の最後に付け足します (AI アシスタントへの、このゲームについてのメモ)。\n"
            "自由に書き換えてください。git でチームと共有されます。\n"
            "\n"
            "例 :\n"
            "- このゲームは 3D のアクションゲーム。プレイヤーは \"Player\" タグ、敵は \"Enemy\" タグ\n"
            "- コメントは日本語で書く\n"
            "- 新しいスクリプトは Assets/Scripts/Game/ に置く\n";

        // ---- 毎回同じ部分 (エンジンの決まりごと) ----
        const char* const kRules = R"MD(
## このプロジェクトについて

- **EGGEngine** という自作のゲームエンジンのプロジェクトです (Unity にとても近い作り)。Unity / C# ではありません。
- ゲームの動きは **AngelScript** (`.as`) で書きます。C++ のエンジン本体のソースはこのフォルダにはありません (触れません)。
- シーンは `resources/scenes/*.scene.json` (エディタで編集する。手で書き換えないでください)。
- スクリプトは `Assets/Scripts/` の下 (サブフォルダも可)。ファイルを保存するとエディタが自動でコンパイルします。
- 使える API の全部は **`Assets/Scripts/as.predefined`** にあります (エンジンが自動で作る。分からない関数はまずここを見る)。
- `Assets/Scripts/EGGEngine/` と `as.predefined` と このファイルはエンジンが自動で作るので、書き換えないでください。

## スクリプトのコンポーネントの書き方

1 ファイルに 1 クラス、`Component` を継承します。クラス名 = ファイル名 (`Player.as` なら `class Player : Component`)。

```angelscript
#include "EGGEngine/All.as"          // C++ のコンポーネントを使うとき (使わなければ要らない)

class Player : Component {
    float speed = 5.0f;              // 外から見える変数は Inspector に出る (private / protected は出ない)
    private int hp_ = 3;

    void Start() { }                 // Play 開始時に 1 回
    void Update() {                  // 毎フレーム
        float dt = Time::deltaTime;
        Vector3 move(0, 0, 0);
        if (Input::GetKey(KeyCode::W)) move.z += 1.0f;
        if (Input::GetKey(KeyCode::Space, InputPattern::Trigger)) Debug::Log("jump");
        transform.Translate(move * speed * dt);
    }
    void OnTriggerEnter(GameObject other) {
        if (other.CompareTag("Enemy")) { hp_--; }
    }
}
```

書いておけば呼ばれるメソッド (要らない物は書かない) :
`Start()` / `Update()` (または `Update(float dt)`) / `LateUpdate()` / `OnDestroy()` /
`OnTriggerEnter(GameObject other)` / `OnTriggerExit(GameObject other)` /
`OnCollisionEnter(GameObject other)` / `OnCollisionExit(GameObject other)` /
`OnEvent(const string &in name, GameObject sender)`

`Component` から使える物 : `gameObject` / `transform` / `name` / `tag` / `CompareTag()` / `RaiseEvent(名前)` /
`GetComponent("型名")` / `ExecuteAction(ラベル, 値)` / `PlayAnimation()` / `PlaySound()` など。

### 主な API (詳しくは as.predefined)

| やりたいこと | 書き方 |
|---|---|
| 経過時間 | `Time::deltaTime` / `Time::time` |
| アクション入力 (おすすめ) | `Input::GetAction("Jump", InputPattern::Trigger)` / `Input::GetAction("Dash")` / `Input::GetAxis("Horizontal")`。名前とキー・パッドの割り当ては resources/InputActions.inputactions.json (メニューの Project → Input Actions で編集)。無い名前を使うときは、そのファイルにアクションを足す |
| キー入力 | `Input::GetKey(KeyCode::A)` / `Input::GetKey(KeyCode::A, InputPattern::Trigger)` (Press = 押している間 / Trigger = 押した瞬間 / Release = 離した瞬間) / `Input::GetKeyDown(KeyCode::A)` |
| ログ | `Debug::Log("..")` / `Debug::LogWarning` / `Debug::LogError` |
| 位置・回転 | `transform.position` / `transform.eulerAngles` (度) / `transform.localScale` / `transform.Translate(v)` / `transform.Rotate(v)` (自分の軸で回す) / `transform.LookAt(p)` / `transform.forward` |
| 回転 (クォータニオン) | `transform.rotation` / `transform.localRotation` (Quaternion) / `Quaternion::Euler(x, y, z)` (度) / `Quaternion::AngleAxis(度, 軸)` / `Quaternion::LookRotation(前)` / `Quaternion::Slerp(a, b, t)` / `q * v` (ベクトルを回す) / `a * b` (b の後に a で回す) |
| オブジェクトを探す | `GameObject::Find("名前")` / `GameObject::FindWithTag("Player")` / `GameObject::FindGameObjectsWithTag("Enemy")` |
| 生成・削除 | `Instantiate(original, position)` / `Destroy(obj)` / `obj.SetActive(false)` |
| 画面に映っているか | `gameObject.isVisible` (前のフレームの視錐台カリングの結果。画面の外では見た目だけの動きを止めて軽くする) |
| 他のスクリプト | `Health@ h = cast<Health>(other.GetComponent("Health")); if (h !is null) h.Damage(1);` |
| イベント | `Events::Raise("GameOver", gameObject)` → 全部の `OnEvent(name, sender)` に届く |
| レイキャスト | `RaycastHit hit; if (Physics::Raycast(origin, dir, 10.0f, hit)) { ... }` |
| シーン | `SceneManager::` 、音は `Audio::` 、UI は `UI::` 、カメラは `CameraRig::` 、数学は `Mathf::` `Random::` |
| アニメーション (Animator) | `Animator::SetTrigger(gameObject, "Slam")` / `Animator::SetBool` / `SetFloat` / `SetInteger` / `Animator::Play(gameObject, "Idle")` / `Animator::CrossFade(gameObject, "Idle", 0.2f)` / `Animator::IsInState(gameObject, "Slam")` / `Animator::GetNormalizedTime(gameObject)`。クリップ (*.anim.json) とステート (*.controller.json) は Animation ウィンドウで作る。クリップのイベントは `OnEvent(name, sender)` に届く |

### C++ のコンポーネント (Rigidbody など) をスクリプトから使う

```angelscript
#include "EGGEngine/Rigidbody.as"        // または "EGGEngine/All.as"

void Start() {
    Rigidbody rb(gameObject);            // このオブジェクトの Rigidbody (2 つ目は Rigidbody rb(gameObject, 1);)
    if (rb.exists) rb.mass = 2.0f;       // 値は変数と同じように読み書きできる
}
```
動作コンポーネント (下の一覧で「動作」と書いた物) は `c.Execute(1.0f)` で動かせます。

## AngelScript の注意 (C# / C++ と違う所。間違えやすい)

- **`{}` での初期化はできない** : `Vector3 v = {1,2,3};` ✕ → `Vector3 v(1, 2, 3);` か `Vector3 v = Vector3(1, 2, 3);`
- **`transform.position.x = 1;` は効かない** (コピーが返る) → `Vector3 p = transform.position; p.x = 1; transform.position = p;`
- 名前空間は `::` : `Time::deltaTime` / `Input::GetKey` / `Debug::Log` (`Time.deltaTime` ✕)
- キーは `KeyCode::Space` (`KeyCord` ✕)。押した瞬間は `InputPattern::Trigger`
- `float` の数字には `f` を付けてよい (`1.0f`)。`int` と `float` の割り算に注意 (`1 / 2` は 0)
- ハンドル (参照) は `@` : `Health@ h = cast<Health>(...)`。null の比較は `h is null` / `h !is null`
- 配列は `array<int> a = {1, 2, 3};` (配列だけは `{}` で初期化できる) / `a.length()` / `a.insertLast(x)`
- 文字列の引数は `const string &in s`。数字を文字列にするのは `"" + 3` や `formatFloat(x, "", 0, 2)`
- `GameObject` は値の型 (`GameObject obj;` は空)。有るかは `obj.isValid` か `if (obj)`
- `new` は無い (`Foo f;` か `Foo@ f = Foo();`)。コンポーネントは new せず、エディタの Add Component で付ける
- `struct` は無い (`class` を使う)。`foreach` は無い (`for (uint i = 0; i < a.length(); i++)`)
- `override` は付けても付けなくてもよい。`Start` などは基底クラスに無いので `override` を付けない

## AI アシスタントへのお願い

- 答えるコードは **AngelScript** で、上の決まりに合わせてください (Unity の C# の書き方にしない)。
- as.predefined に無い関数・プロパティを作り出さないでください。分からなければ「as.predefined を確認して」と言ってください。
- C++ のエンジン本体は書き換えられません。スクリプトだけで出来る方法を考えてください。
- コメントは日本語でお願いします。
)MD";

        void WriteComponents(std::ostream& o, const std::vector<ComponentInfo>& components) {
            o << "\n## C++ のコンポーネントの一覧\n\n";
            o << "エディタの Add Component で付けられる物。スクリプトからは `#include \"EGGEngine/<型名>.as\"` で使えます (値の名前と型)。\n";
            // 見出しごとにまとめる (登録した順のまま)
            std::vector<std::string> order;
            std::map<std::string, std::vector<const ComponentInfo*>> byCategory;
            for (const ComponentInfo& c : components) {
                const std::string category = c.category.empty() ? "その他" : c.category;
                if (!byCategory.count(category)) order.push_back(category);
                byCategory[category].push_back(&c);
            }
            for (const std::string& category : order) {
                o << "\n### " << category << "\n\n";
                for (const ComponentInfo* c : byCategory[category]) {
                    o << "- **" << c->type << "**" << (c->isAction ? " (動作 : Execute で動かせる)" : "");
                    if (!c->fields.empty()) {
                        o << " : ";
                        for (size_t i = 0; i < c->fields.size(); ++i) {
                            if (i) o << ", ";
                            o << "`" << c->fields[i].type << " " << c->fields[i].name << "`";
                        }
                    }
                    o << "\n";
                }
            }
        }

        void WriteScripts(std::ostream& o, const char* title, const char* note, const std::vector<ScriptInfo>& scripts) {
            if (scripts.empty()) return;
            o << "\n## " << title << "\n\n" << note << "\n\n";
            for (const ScriptInfo& s : scripts) {
                o << "- `" << s.path << "`";
                if (!s.summary.empty()) o << " : " << s.summary;
                o << "\n";
            }
        }

    } // namespace

    std::string SummaryOf(const std::string& text) {
        std::istringstream in(text);
        std::string line;
        int lines = 0;
        while (std::getline(in, line) && lines++ < 12) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t start = line.find_first_not_of(" \t");
            if (start == std::string::npos) continue;
            if (line.compare(start, 2, "//") != 0) break;           // コメントが終わった
            std::string body = line.substr(start + 2);
            const size_t b = body.find_first_not_of(" \t=-");
            if (b == std::string::npos) continue;                    // "// ======" の行
            body = body.substr(b);
            // "Health.as : 体力" の形なら、":" の後ろだけ
            const size_t colon = body.find(" : ");
            if (colon != std::string::npos && body.substr(0, colon).find(".as") != std::string::npos) {
                body = body.substr(colon + 3);
            }
            if (body.size() > 160) body = body.substr(0, 160) + "…";
            return body;
        }
        return std::string();
    }

    std::string BuildGuide(const GuideInput& input) {
        std::ostringstream o;
        o << kMarker << " (プロジェクトを開くたびに作り直します。書き換えても上書きされます。\n";
        o << "     AI に伝えたいことは AI_NOTES.md に書いてください。このファイルを自分で管理したいときは、この行を消すと上書きしなくなります) -->\n";
        o << "# EGGEngine のゲームプロジェクト (AI アシスタント向けの説明)\n";
        o << kRules;
        WriteComponents(o, input.components);
        WriteScripts(o, "Kit のスクリプト (そのまま使える部品)",
            "`Assets/Scripts/Kit/` にある、よく使う動きのスクリプト。書き方の見本にもなります。", input.kitScripts);
        WriteScripts(o, "このプロジェクトのスクリプト", "チームが書いたスクリプト。", input.userScripts);

        // チームのメモ
        std::string notes;
        if (ReadFile(kNotesFile, notes)) {
            if (notes.rfind("\xEF\xBB\xBF", 0) == 0) notes.erase(0, 3);
            if (notes != kNotesTemplate) {
                o << "\n## このプロジェクトのメモ (AI_NOTES.md)\n\n" << notes;
                if (!notes.empty() && notes.back() != '\n') o << "\n";
            }
        }
        // AI アシスタントが覚えたこと
        std::string memory;
        if (ReadFile(kMemoryFile, memory)) {
            if (memory.rfind("\xEF\xBB\xBF", 0) == 0) memory.erase(0, 3);
            // 見出し (# の行) は除いて、中身があるときだけ
            std::istringstream in(memory);
            std::string line, body;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty() || line[0] == '#') continue;
                body += line + "\n";
            }
            if (!body.empty()) {
                o << "\n## これまでに分かったこと (AI_MEMORY.md。このプロジェクトで実際にうまくいった直し方)\n\n" << body;
            }
        }
        return o.str();
    }

    bool AppendMemory(const std::string& line) {
        std::string text = line;
        for (char& c : text) if (c == '\n' || c == '\r') c = ' ';
        while (!text.empty() && text.back() == ' ') text.pop_back();
        if (text.empty()) return false;
        std::string current;
        const bool exists = ReadFile(kMemoryFile, current);
        std::string add;
        if (!exists || current.empty()) {
            add = "# AI_MEMORY.md\n"
                "# AI アシスタントで直せたときの教訓です。AI に渡す説明 (AGENTS.md など) の最後に付きます。\n"
                "# 間違っている行・古くなった行は消してかまいません。\n\n";
        } else if (current.back() != '\n') {
            add = "\n";
        }
        add += "- " + (text.rfind("- ", 0) == 0 ? text.substr(2) : text) + "\n";
        std::ofstream out(kMemoryFile, std::ios::binary | std::ios::app);
        if (!out) return false;
        out.write(add.data(), static_cast<std::streamsize>(add.size()));
        return static_cast<bool>(out);
    }

    void WriteGuideFiles(const std::string& guide, std::vector<std::string>& messages) {
        std::error_code ec;
        if (!fs::exists(kNotesFile, ec)) WriteIfChanged(kNotesFile, kNotesTemplate);

        // エディタの「Open Scripts Folder」は Assets/Scripts を VSCode のフォルダとして開くので、そこにも置く (Copilot はフォルダの中しか読まない)
        const char* const kTargets[] = { "AGENTS.md", "CLAUDE.md", ".github/copilot-instructions.md",
            "Assets/Scripts/AGENTS.md", "Assets/Scripts/.github/copilot-instructions.md" };
        for (const char* target : kTargets) {
            const fs::path path = ProjectPaths::FromUtf8(target);
            if (!IsOurs(path)) {
                messages.push_back(std::string("[AI] ") + target + " は自分で書いたファイルなので、上書きしませんでした");
                continue;
            }
            if (!WriteIfChanged(path, guide)) messages.push_back(std::string("[AI] ") + target + " に書けませんでした");
        }
    }

    std::string BuildChatText(const std::string& guide, const std::string& predefined,
        const std::vector<ChatFile>& scripts, const std::vector<std::string>& errors, const std::string& selectedObject) {
        std::ostringstream o;
        o << "以下は、私が使っているゲームエンジン「EGGEngine」でスクリプトを書くための説明です。この説明に合わせて答えてください。\n";
        o << "(質問は一番下に書きます)\n\n";

        // ガイドの 1 行目 (印のコメント) は要らない
        std::string body = guide;
        if (body.rfind(kMarker, 0) == 0) {
            const size_t end = body.find("-->");
            if (end != std::string::npos) body = body.substr(body.find('\n', end) + 1);
        }
        o << body;

        o << "\n## API の全部 (as.predefined)\n\n```angelscript\n" << predefined;
        if (!predefined.empty() && predefined.back() != '\n') o << "\n";
        o << "```\n";

        if (!scripts.empty()) {
            o << "\n## 今のスクリプト";
            if (!selectedObject.empty()) o << " (選択中のオブジェクト「" << selectedObject << "」に付いている物 / エラーの出ている物)";
            o << "\n";
            for (const ChatFile& f : scripts) {
                o << "\n### " << f.path << "\n\n```angelscript\n" << f.text;
                if (!f.text.empty() && f.text.back() != '\n') o << "\n";
                o << "```\n";
            }
        }
        if (!errors.empty()) {
            o << "\n## 今出ているエラー\n\n```\n";
            for (const std::string& e : errors) o << e << "\n";
            o << "```\n";
        }
        o << "\n## 質問\n\n";
        o << (errors.empty() ? "(ここに質問を書いてください)\n" : "上のエラーの原因と直し方を教えてください。\n");
        return o.str();
    }

} // namespace EGGEngine::AIGuide
