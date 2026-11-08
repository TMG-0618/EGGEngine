// ============================================================
// Voxelize.as : エンジン (C++) の Voxelize コンポーネントを、スクリプトから使うためのクラス
//   このファイルはエンジンが起動時に自動で作ります (書き換えても上書きされます)
//
//   #include "EGGEngine/Voxelize.as"
//   Voxelize c(gameObject);          // このオブジェクトの Voxelize (同じ物が 2 つ以上なら Voxelize c(gameObject, 1); 0 から数える)
//   if (c.exists) { ... }              // 付いているか
//   値は、変数と同じように読み書きできる (Play 中のその場で変わる)
// ============================================================
class Voxelize {
    GameObject gameObject;
    int index = 0;

    Voxelize() {}
    Voxelize(GameObject owner, int index = 0) { gameObject = owner; this.index = index; }

    // そのオブジェクトに付いているか
    bool exists { get const { return Native::Has(gameObject, "Voxelize", index); } }

    // ---- 値 ----
    float voxelSize { get const { return Native::GetFloat(gameObject, "Voxelize", index, "voxelSize"); } set { Native::SetFloat(gameObject, "Voxelize", index, "voxelSize", value); } }
    float threshold { get const { return Native::GetFloat(gameObject, "Voxelize", index, "threshold"); } set { Native::SetFloat(gameObject, "Voxelize", index, "threshold", value); } }
    bool fillSurface { get const { return Native::GetBool(gameObject, "Voxelize", index, "fillSurface"); } set { Native::SetBool(gameObject, "Voxelize", index, "fillSurface", value); } }
    bool dotLighting { get const { return Native::GetBool(gameObject, "Voxelize", index, "dotLighting"); } set { Native::SetBool(gameObject, "Voxelize", index, "dotLighting", value); } }
}
