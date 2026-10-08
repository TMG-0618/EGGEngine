using EGGEngine;

public class test : Component
{
    // public なフィールドは Inspector に表示され、シーンに保存されます
    // (使える型: float, int, bool, string, Vector3, Color, KeyCode, GameObject)
    public float speed = 1.0f;

    // Play 開始時に1回呼ばれます
    void Start()
    {
    }

    // 毎フレーム呼ばれます(前のフレームからの経過秒は Time.deltaTime)
    void Update()
    {
    }
}
