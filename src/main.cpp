#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <set>
#include <array>
#include <memory>
#include <stdexcept>
#include "../third_party/nlohmann/json.hpp"

using json = nlohmann::json;

const std::string STEAM_API_KEY = "725A0713BD2DBA1228F7704879BF3329";
const std::string STEAM_ID = "76561199624053098";

struct Game {
    std::string title;
    std::string series;
    std::string genre;
    uint32_t appid;
    int hours;
    int difficulty;
    int interest;
    int atmosphere;
    bool online_required;
    bool is_free_to_play;
    bool has_voice_chat;
    int missables;
    int playthroughs;
    int grind_hours;
    bool done;
};

#include <filesystem>
#include <chrono>

namespace fs = std::filesystem;

std::string exec(const char* cmd) {
    std::array<char, 128> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
    if (!pipe) {
        throw std::runtime_error("popen() failed!");
    }
    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }
    return result;
}

bool isCacheFresh(const std::string& path) {
    if (!fs::exists(path)) return false;
    auto ftime = fs::last_write_time(path);
    auto now = std::filesystem::file_time_type::clock::now();
    auto age = std::chrono::duration_cast<std::chrono::hours>(now - ftime);
    return age.count() < 24;
}

std::string fetchWithCache(const std::string& url, const std::string& cache_path) {
    if (isCacheFresh(cache_path)) {
        std::ifstream file(cache_path);
        std::string content((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());
        return content;
    }
    
    std::string cmd = "curl -s \"" + url + "\"";
    std::string result = exec(cmd.c_str());
    
    std::ofstream out(cache_path);
    out << result;
    out.close();
    
    return result;
}

void printSteamAchievements(uint32_t appid, const std::string& game_title) {
    std::cout << "\n=== " << game_title << " (AppID: " << appid << ") ===\n";
    
    std::string schema_url = "https://api.steampowered.com/ISteamUserStats/GetSchemaForGame/v2/?key=" + STEAM_API_KEY + "&appid=" + std::to_string(appid) + "&l=russian";
    std::string player_url = "https://api.steampowered.com/ISteamUserStats/GetPlayerAchievements/v1/?key=" + STEAM_API_KEY + "&steamid=" + STEAM_ID + "&appid=" + std::to_string(appid) + "&l=russian";
    
    std::string schema_cache = "cache/" + std::to_string(appid) + "_schema.json";
    std::string player_cache = "cache/" + std::to_string(appid) + "_player.json";
    
    std::string schema_json_str = fetchWithCache(schema_url, schema_cache);
    std::string player_json_str = fetchWithCache(player_url, player_cache);

    try {
        json schema_data = json::parse(schema_json_str);
        json player_data = json::parse(player_json_str);

        if (schema_data.contains("game") && player_data.contains("playerstats") && player_data["playerstats"].value("success", false)) {
            if (!schema_data["game"].contains("availableGameStats") || 
                !schema_data["game"]["availableGameStats"].contains("achievements")) {
                std::cout << "У этой игры нет ачивок в Steam.\n";
                return;
            }

            std::vector<json> all_achievements = schema_data["game"]["availableGameStats"]["achievements"];
            
            std::set<std::string> unlocked_names;
            if (player_data["playerstats"].contains("achievements")) {
                std::vector<json> player_achievements = player_data["playerstats"]["achievements"];
                for (const auto& pa : player_achievements) {
                    if (pa.contains("apiname") && pa.value("achieved", 0) == 1) {
                        unlocked_names.insert(pa["apiname"].get<std::string>());
                    }
                }
            }

            int total = all_achievements.size();
            int remaining = 0;
            int hidden_remaining = 0;

            std::cout << "Всего ачивок: " << total << "\n";
            std::cout << "Открыто: " << unlocked_names.size() << "\n";
            
            std::cout << "\nОставшиеся ачивки:\n";
            for (const auto& ach : all_achievements) {
                if (!ach.contains("name")) continue;
                
                std::string api_name = ach["name"].get<std::string>();
                std::string display_name = ach.value("displayName", "Без названия");
                std::string desc = ach.value("description", "Нет описания");
                bool is_hidden = ach.value("hidden", 0) == 1;

                if (unlocked_names.find(api_name) == unlocked_names.end()) {
                    remaining++;
                    std::cout << "  [ ] " << display_name;
                    if (is_hidden) {
                        std::cout << " (СКРЫТА)";
                        hidden_remaining++;
                    }
                    std::cout << "\n      " << desc << "\n";
                }
            }
            
            int unlocked = total - remaining;
            std::cout << "\nПрогресс: " << unlocked << "/" << total << " (осталось: " << remaining;
            if (hidden_remaining > 0) {
                std::cout << ", из них скрытых: " << hidden_remaining;
            }
            std::cout << ")\n";
        } else {
            std::cout << "Не удалось получить данные. Проверь профиль Steam и AppID.\n";
        }
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << "\n";
    }
}



std::vector<Game> loadGames(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Не удалось открыть файл: " << path << "\n";
        return {};
    }

    json data;
    file >> data;

    std::vector<Game> games;
    for (const auto& item : data) {
        Game g;
        g.title = item.value("title", "");
        
        if (item.contains("series") && !item["series"].is_null()) {
            g.series = item["series"].get<std::string>();
        } else {
            g.series = "";
        }
        
        g.genre = item.value("genre", "");
        g.appid = item.value("appid", (uint32_t)0);
        g.hours = item.value("hours", 0);
        g.difficulty = item.value("difficulty", 0);
        g.interest = item.value("interest", 0);
        g.atmosphere = item.value("atmosphere", 5);
        g.online_required = item.value("online_required", false);
        g.is_free_to_play = item.value("is_free_to_play", false);
        g.has_voice_chat = item.value("has_voice_chat", false);
        g.missables = item.value("missables", 0);
        g.playthroughs = item.value("playthroughs", 1);
        g.grind_hours = item.value("grind_hours", 0);
        g.done = item.value("done", false);
        games.push_back(g);
    }
    return games;
}

std::set<std::string> getCompletedSeries(const std::vector<Game>& games) {
    std::set<std::string> completed;
    for (const auto& g : games) {
        if (g.done && !g.series.empty()) {
            completed.insert(g.series);
        }
    }
    return completed;
}

double calculateScore(const Game& g, const std::set<std::string>& completed_series) {
    if (g.done) return -1.0;
    
    double effective_hours = g.hours * g.playthroughs + g.grind_hours;
    double score = (g.interest * 10.0 + g.atmosphere * 5.0) / 
                   (effective_hours + g.difficulty * 5.0 + g.missables * 3.0);
    
    if (g.online_required) {
        if (g.is_free_to_play) {
            return 0.0;
        } else if (g.has_voice_chat) {
            score *= 0.5;
        } else {
            score *= 0.8;
        }
    }
    
    if (!g.series.empty() && completed_series.count(g.series) > 0) {
        score *= 1.5;
    }
    
    return score;
}

bool isGenreStreak(const std::vector<Game>& recommendations, const std::string& genre) {
    if (recommendations.size() < 2) return false;
    return recommendations[recommendations.size() - 1].genre == genre &&
           recommendations[recommendations.size() - 2].genre == genre;
}




struct SessionInfo {
    uint32_t appid;
    std::string name;
    int playtime_2weeks; 
    int rtime_last_played; 
};

std::vector<SessionInfo> getRecentSessions() {
    std::string url = "https://api.steampowered.com/IPlayerService/GetRecentlyPlayedGames/v1/?key=" + STEAM_API_KEY + "&steamid=" + STEAM_ID + "&format=json";
    std::string cache_path = "cache/recent_sessions.json";
    
    std::string json_str = fetchWithCache(url, cache_path);
    
    std::vector<SessionInfo> sessions;
    try {
        json data = json::parse(json_str);
        if (data.contains("response") && data["response"].contains("games")) {
            for (const auto& game : data["response"]["games"]) {
                SessionInfo s;
                s.appid = game.value("appid", (uint32_t)0);
                s.name = game.value("name", "");
                s.playtime_2weeks = game.value("playtime_2weeks", 0);
                s.rtime_last_played = game.value("rtime_last_played", 0);
                sessions.push_back(s);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Ошибка парсинга сессий: " << e.what() << "\n";
    }
    
    return sessions;
}

std::string detectPlayMode(const std::vector<SessionInfo>& sessions) {
    if (sessions.empty()) {
        return "Перерыв";
    }
    
    auto latest = std::max_element(sessions.begin(), sessions.end(), 
        [](const SessionInfo& a, const SessionInfo& b) {
            return a.rtime_last_played < b.rtime_last_played;
        });
    
    auto now = std::chrono::system_clock::now();
    auto now_time = std::chrono::system_clock::to_time_t(now);
    auto hours_since = (now_time - latest->rtime_last_played) / 3600;
    
    int total_minutes = 0;
    for (const auto& s : sessions) {
        total_minutes += s.playtime_2weeks;
    }
    int avg_hours_per_day = total_minutes / (14 * 60); 
    
    if (hours_since < 24) {
        if (avg_hours_per_day >= 5) {
            return "Марафон";
        } else {
            return "В потоке";
        }
    } else if (hours_since < 72) {
        return "В потоке";
    } else {
        return "Перерыв";
    }
}

struct Achievement {
    std::string name;
    std::string description;
    bool is_hidden;
    bool unlocked;
};

std::vector<Achievement> loadAchievements(uint32_t appid) {
    std::vector<Achievement> achievements;
    
    std::string schema_cache = "cache/" + std::to_string(appid) + "_schema.json";
    std::string player_cache = "cache/" + std::to_string(appid) + "_player.json";
    
    if (!fs::exists(schema_cache) || !fs::exists(player_cache)) {
        return achievements;
    }
    
    try {
        std::ifstream schema_file(schema_cache);
        std::ifstream player_file(player_cache);
        
        std::string schema_str((std::istreambuf_iterator<char>(schema_file)),
                               std::istreambuf_iterator<char>());
        std::string player_str((std::istreambuf_iterator<char>(player_file)),
                               std::istreambuf_iterator<char>());
        
        json schema_data = json::parse(schema_str);
        json player_data = json::parse(player_str);
        
        if (!schema_data.contains("game") || !player_data.contains("playerstats")) {
            return achievements;
        }
        
        std::set<std::string> unlocked_names;
        if (player_data["playerstats"].contains("achievements")) {
            for (const auto& pa : player_data["playerstats"]["achievements"]) {
                if (pa.contains("apiname") && pa.value("achieved", 0) == 1) {
                    unlocked_names.insert(pa["apiname"].get<std::string>());
                }
            }
        }
        
        if (schema_data["game"].contains("availableGameStats") &&
            schema_data["game"]["availableGameStats"].contains("achievements")) {
            for (const auto& ach : schema_data["game"]["availableGameStats"]["achievements"]) {
                if (!ach.contains("name")) continue;
                
                Achievement a;
                a.name = ach.value("displayName", "Без названия");
                a.description = ach.value("description", "");
                a.is_hidden = ach.value("hidden", 0) == 1;
                a.unlocked = unlocked_names.count(ach["name"].get<std::string>()) > 0;
                
                achievements.push_back(a);
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Ошибка загрузки ачивок: " << e.what() << "\n";
    }
    
    return achievements;
}


int main() {
    std::vector<Game> games = loadGames("data/games.json");

    if (games.empty()) {
        std::cout << "Список игр пуст.\n";
        return 1;
    }

    std::vector<SessionInfo> sessions = getRecentSessions();
    std::string play_mode = detectPlayMode(sessions);
    
    std::cout << "=== РЕЖИМ ИГРЫ: " << play_mode << " ===\n";
    if (!sessions.empty()) {
        std::cout << "Последние 2 недели:\n";
        for (const auto& s : sessions) {
            std::cout << "  " << s.name << ": " << (s.playtime_2weeks / 60) << " ч\n";
        }
    } else {
        std::cout << "Нет данных о недавних сессиях.\n";
    }
    std::cout << "\n";

    std::set<std::string> completed_series = getCompletedSeries(games);

    std::sort(games.begin(), games.end(), [&](const Game& a, const Game& b) {
        double score_a = calculateScore(a, completed_series);
        double score_b = calculateScore(b, completed_series);
        
        if (play_mode == "В потоке") {
            for (const auto& s : sessions) {
                if (s.appid == a.appid) score_a *= 1.3;
                if (s.appid == b.appid) score_b *= 1.3;
            }
        } else if (play_mode == "Перерыв") {
            if (a.hours < 20) score_a *= 1.2;
            if (b.hours < 20) score_b *= 1.2;
        } else if (play_mode == "Марафон") {
            if (a.hours > 50) score_a *= 1.2;
            if (b.hours > 50) score_b *= 1.2;
        }
        
        return score_a > score_b;
    });

    std::vector<Game> recommendations;
    for (const auto& g : games) {
        double score = calculateScore(g, completed_series);
        if (score <= 0) continue;
        
        if (isGenreStreak(recommendations, g.genre)) {
            continue;
        }
        
        recommendations.push_back(g);
    }

    std::cout << "=== РЕКОМЕНДАЦИИ ===\n\n";
    int rank = 1;
    for (const auto& g : recommendations) {
        double score = calculateScore(g, completed_series);
        std::cout << rank++ << ". " << g.title << " (жанр: " << g.genre << ", скор: " << score << ")\n";
    }

    std::cout << "\n\n=== ДЕТАЛЬНАЯ ИНФОРМАЦИЯ ОБ АЧИВКАХ ===\n";
    
    for (const auto& g : recommendations) {
        if (g.appid > 0) {
            printSteamAchievements(g.appid, g.title);
        } else {
            std::cout << "\n=== " << g.title << " ===\n";
            std::cout << "AppID не указан, пропускаем Steam API.\n";
        }
    }
}