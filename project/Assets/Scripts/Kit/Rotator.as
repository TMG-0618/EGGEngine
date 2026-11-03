// ============================================================================
//  Rotator.as : ずっと回る (度 / 秒)。コイン・風車・障害物など
// ============================================================================
class Rotator : Component {
    Vector3 degreesPerSecond = Vector3(0.0f, 90.0f, 0.0f);

    void Update() {
        transform.Rotate(degreesPerSecond * Time::deltaTime);
    }
}
