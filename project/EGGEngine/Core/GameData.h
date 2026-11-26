#pragma once
// ============================================================================
//  GameData / SaveData : シーンをまたいで値を受け渡す・ファイルに残す (スクリプトからも使う)
//
//  GameData : メモリの中だけ。シーンを切り替えても消えない (ゲームを終了すると消える)
//             → ゲームのシーンで「このデータ、このデータ」と入れておき、リザルトのシーンで読む
//      GameData::SetFloat("ClearTime", 83.2f);   ...   float t = GameData::GetFloat("ClearTime", 0.0f);
//  SaveData : SaveData/GameSave.json に保存する (次に起動したときも残る)。ランキング・ハイスコアなど
//      SaveData::SetInt("BestScore", 1200);       ...   int best = SaveData::GetInt("BestScore", 0);
//             値を入れるたびにファイルへ書く。最初に使うときにファイルを読む
//
//  どちらも同じ使い方 : SetFloat / GetFloat、SetInt / GetInt、SetBool / GetBool、SetString / GetString、
//                      Has (その名前の値があるか)、Delete (1 つ消す)、Clear (全部消す)
//  名前はかぶらないように "OB.ClearTime" のように頭にゲームの名前を付けるのがおすすめ
// ============================================================================
#include <filesystem>
#include <fstream>
#include <string>
#include <externals/nlohmann/json.hpp>

namespace EGGEngine {

    class KeyValueStore {
    public:
        explicit KeyValueStore(const char* filePath = nullptr) : filePath_(filePath) {}

        void SetFloat(const std::string& key, float v) { Load(); data_[key] = v; Save(); }
        void SetInt(const std::string& key, int v) { Load(); data_[key] = v; Save(); }
        void SetBool(const std::string& key, bool v) { Load(); data_[key] = v; Save(); }
        void SetString(const std::string& key, const std::string& v) { Load(); data_[key] = v; Save(); }

        float GetFloat(const std::string& key, float fallback) {
            Load();
            const auto it = data_.find(key);
            return it != data_.end() && it->is_number() ? it->get<float>() : fallback;
        }
        int GetInt(const std::string& key, int fallback) {
            Load();
            const auto it = data_.find(key);
            return it != data_.end() && it->is_number() ? static_cast<int>(it->get<double>()) : fallback;
        }
        bool GetBool(const std::string& key, bool fallback) {
            Load();
            const auto it = data_.find(key);
            return it != data_.end() && it->is_boolean() ? it->get<bool>() : fallback;
        }
        std::string GetString(const std::string& key, const std::string& fallback) {
            Load();
            const auto it = data_.find(key);
            return it != data_.end() && it->is_string() ? it->get<std::string>() : fallback;
        }
        bool Has(const std::string& key) { Load(); return data_.contains(key); }
        void Delete(const std::string& key) { Load(); data_.erase(key); Save(); }
        void Clear() { loaded_ = true; data_ = nlohmann::json::object(); Save(); }

    private:
        void Load() {
            if (loaded_) return;
            loaded_ = true;
            data_ = nlohmann::json::object();
            if (!filePath_) return;
            std::ifstream file(filePath_, std::ios::binary);
            if (!file) return;
            const nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
            if (j.is_object()) data_ = j;
        }
        void Save() const {
            if (!filePath_) return;          // GameData : メモリだけ
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(filePath_).parent_path(), ec);
            std::ofstream file(filePath_, std::ios::binary);
            if (file) file << data_.dump(4);
        }

        const char* filePath_ = nullptr;
        bool loaded_ = false;
        nlohmann::json data_ = nlohmann::json::object();
    };

    // シーンをまたいで値を受け渡す (メモリだけ)
    inline KeyValueStore& GameData() { static KeyValueStore store; return store; }
    // ファイル (SaveData/GameSave.json) に残す
    constexpr const char* kSaveDataPath = "SaveData/GameSave.json";
    inline KeyValueStore& SaveData() { static KeyValueStore store(kSaveDataPath); return store; }

}
