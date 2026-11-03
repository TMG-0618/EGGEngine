// ============================================================
// Difficulty.as : 難易度 (エンジンの DifficultyManager)
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Difficulty.as"
//   if (Difficulty::Is("Hard")) speed *= 1.5f;
//   Difficulty::Set("Easy");
//   難易度の一覧は Behavior Tree ウィンドウの「Difficulties」で足す (簡単な順)
// ============================================================
namespace Difficulty {
    // 今の難易度の名前 (まだ決めていなければ一覧の一番上)
    string Current() { return Native::GetDifficulty(); }
    // 変える (ビヘイビアツリーの IfDifficulty もこれで分かれる)
    void Set(const string &in name) { Native::SetDifficulty(name); }
    bool Is(const string &in name) { return Native::GetDifficulty() == name; }
    // 一覧の中での番号 (簡単な順に並べておけば、数で比べられる)。一覧に無ければ -1
    int Index() { return Native::GetDifficultyIndex(); }
    array<string>@ Names() { return Native::GetDifficultyNames(); }
}
