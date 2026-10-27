// ============================================================
// Audio.cs : 音を鳴らす・止める・音量を変える (C++ の Audio のタグ付きの再生)
//
//   Audio.Play("resources/Sound/slam.wav");                         効果音を 1 回
//   Audio.Play("resources/Sound/bgm.mp3", "BGM", loop: true, volume: 0.6f, fadeIn: 1.0f);
//   Audio.Stop("BGM", 2.0f);                                         2 秒かけて小さくしてから止める
//   Audio.SetVolume("BGM", 0.3f, 0.5f);                              0.5 秒かけて音量 0.3 に (あとから鳴らす BGM にも効く)
//   SoundHandle h = Audio.Play(...);  h.Stop();  h.SetVolume(0.5f);  h.pitch = 1.2f;  if (h.isPlaying) ...
//   Audio.Pause("SE"); Audio.Resume("SE");  Audio.IsPlaying("BGM");  Audio.masterVolume = 0.8f;
//   Audio.bgmVolume = 0.5f;  Audio.seVolume = 0.7f;  Audio.SaveVolumeSettings();   オプション画面と同じ音量 (保存すると次回も同じ)
//   Audio.Preload("resources/Sound/slam.wav");                       先に読み込んでおく (Start などで)
//
//   ・ファイルは初めて鳴らすときに自動で読み込む (.wav / .mp3 / .m4a など)
//   ・tag は、まとめて止める・音量を変えるための名前。空 ("") や "*" を Stop に渡すと全部止める
//   ・シーンを切り替える / Play を止めると止まる (keepOnSceneChange: true の音は続く)
//   ・ゲームのポーズ中は止まる (ignorePause: true の音は鳴り続ける)
//   ・同じオブジェクトの PlaySound / StopSound / SoundVolume コンポーネントを動かすときは PlaySound("PlaySound") など (Component にある)
// ============================================================
namespace EGGEngine
{
    // Audio.Play が返す、鳴らした 1 つの音
    public readonly struct SoundHandle
    {
        public readonly uint id;
        public SoundHandle(uint id) { this.id = id; }

        public bool isValid => id != 0;
        public bool isPlaying => Audio.IsPlaying(this);
        public void Stop(float fadeOut = 0.0f) => Audio.Stop(this, fadeOut);
        public void SetVolume(float volume, float fade = 0.0f) => Audio.SetVolume(this, volume, fade);
        public float pitch { set => Audio.SetPitch(this, value); }
        public void Pause() => Audio.SetPaused(this, true);
        public void Resume() => Audio.SetPaused(this, false);
    }

    public static unsafe class Audio
    {
        // 鳴らす。clip = ファイルのパス (resources/...)。失敗すると isValid が false
        public static SoundHandle Play(string clip, string tag = "", bool loop = false, float volume = 1.0f,
            float pitch = 1.0f, float fadeIn = 0.0f, bool keepOnSceneChange = false, bool ignorePause = false)
        {
            if (!Native.Ready || Native.Api.AudioPlay == null || string.IsNullOrEmpty(clip)) return new SoundHandle(0);
            int flags = (keepOnSceneChange ? 1 : 0) | (ignorePause ? 2 : 0);
            fixed (byte* c = Native.Utf8(clip))
            fixed (byte* t = Native.Utf8(tag))
                return new SoundHandle(Native.Api.AudioPlay(c, t, loop ? 1 : 0, volume, pitch, fadeIn, flags));
        }

        // 先に読み込んでおく。読めたら true
        public static bool Preload(string clip)
        {
            if (!Native.Ready || Native.Api.AudioPreload == null) return false;
            fixed (byte* c = Native.Utf8(clip)) return Native.Api.AudioPreload(c) != 0;
        }

        // ---- 止める ----
        public static void Stop(SoundHandle sound, float fadeOut = 0.0f)
        {
            if (Native.Ready && Native.Api.AudioStop != null) Native.Api.AudioStop(sound.id, fadeOut);
        }
        // tag の音を全部止める (空 / "*" = 全部)
        public static void Stop(string tag, float fadeOut = 0.0f)
        {
            if (!Native.Ready || Native.Api.AudioStopTag == null) return;
            fixed (byte* t = Native.Utf8(tag)) Native.Api.AudioStopTag(t, fadeOut);
        }
        public static void StopAll(float fadeOut = 0.0f) => Stop("", fadeOut);

        // ---- 音量 (0 〜。1 = そのまま) ----
        public static void SetVolume(SoundHandle sound, float volume, float fade = 0.0f)
        {
            if (Native.Ready && Native.Api.AudioSetVolume != null) Native.Api.AudioSetVolume(sound.id, volume, fade);
        }
        // tag の音量。あとから鳴らした同じ tag の音にも効く
        public static void SetVolume(string tag, float volume, float fade = 0.0f)
        {
            if (!Native.Ready || Native.Api.AudioSetTagVolume == null) return;
            fixed (byte* t = Native.Utf8(tag)) Native.Api.AudioSetTagVolume(t, volume, fade);
        }
        public static float GetVolume(string tag)
        {
            if (!Native.Ready || Native.Api.AudioGetTagVolume == null) return 1.0f;
            fixed (byte* t = Native.Utf8(tag)) return Native.Api.AudioGetTagVolume(t);
        }
        // 全体の音量
        public static float masterVolume
        {
            get => Native.Ready && Native.Api.AudioGetMasterVolume != null ? Native.Api.AudioGetMasterVolume() : 1.0f;
            set { if (Native.Ready && Native.Api.AudioSetMasterVolume != null) Native.Api.AudioSetMasterVolume(value); }
        }
        // BGM (ループの音) の音量 (0 〜 1)。オプション画面の「BGM」と同じ
        public static float bgmVolume
        {
            get => Native.Ready && Native.Api.AudioGetBGMVolume != null ? Native.Api.AudioGetBGMVolume() : 1.0f;
            set { if (Native.Ready && Native.Api.AudioSetBGMVolume != null) Native.Api.AudioSetBGMVolume(value); }
        }
        // SE (ループしない音) の音量 (0 〜 1)。オプション画面の「SE」と同じ
        public static float seVolume
        {
            get => Native.Ready && Native.Api.AudioGetSEVolume != null ? Native.Api.AudioGetSEVolume() : 1.0f;
            set { if (Native.Ready && Native.Api.AudioSetSEVolume != null) Native.Api.AudioSetSEVolume(value); }
        }
        // マスター・BGM・SE の音量をファイルに保存する (次に起動したときも同じ音量になる)
        public static bool SaveVolumeSettings()
        {
            return Native.Ready && Native.Api.AudioSaveVolumeSettings != null && Native.Api.AudioSaveVolumeSettings() != 0;
        }

        // ---- 速さ・高さ (1 = そのまま。0.25 〜 4) ----
        public static void SetPitch(SoundHandle sound, float pitch)
        {
            if (Native.Ready && Native.Api.AudioSetPitch != null) Native.Api.AudioSetPitch(sound.id, pitch);
        }
        public static void SetPitch(string tag, float pitch)
        {
            if (!Native.Ready || Native.Api.AudioSetTagPitch == null) return;
            fixed (byte* t = Native.Utf8(tag)) Native.Api.AudioSetTagPitch(t, pitch);
        }

        // ---- 一時停止 ----
        public static void SetPaused(SoundHandle sound, bool paused)
        {
            if (Native.Ready && Native.Api.AudioSetPaused != null) Native.Api.AudioSetPaused(sound.id, paused ? 1 : 0);
        }
        public static void Pause(string tag) => SetTagPaused(tag, true);
        public static void Resume(string tag) => SetTagPaused(tag, false);
        private static void SetTagPaused(string tag, bool paused)
        {
            if (!Native.Ready || Native.Api.AudioSetTagPaused == null) return;
            fixed (byte* t = Native.Utf8(tag)) Native.Api.AudioSetTagPaused(t, paused ? 1 : 0);
        }

        // ---- 鳴っているか ----
        public static bool IsPlaying(SoundHandle sound) =>
            Native.Ready && Native.Api.AudioIsPlaying != null && Native.Api.AudioIsPlaying(sound.id) != 0;
        public static bool IsPlaying(string tag)
        {
            if (!Native.Ready || Native.Api.AudioIsTagPlaying == null) return false;
            fixed (byte* t = Native.Utf8(tag)) return Native.Api.AudioIsTagPlaying(t) != 0;
        }
    }
}
