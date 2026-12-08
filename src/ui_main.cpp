#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <set>
#include <array>
#include <memory>
#include <stdexcept>
#include <filesystem>
#include <chrono>

#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>

#include "../third_party/nlohmann/json.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

const std::string STEAM_API_KEY = "725A0713BD2DBA1228F7704879BF3329";
const std::string STEAM_ID = "76561199624053098";

struct Game {
    std::string title;
    std::string series;
    std::string genre;
    uint32_t appid;
    int hours;
    double steam_hours;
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

struct Achievement {
    std::string name;
    std::string description;
    bool is_hidden;
    bool unlocked;
};

std::string exec(const char* cmd) {
    std::array<char, 128> buffer;
    std::string result;
    std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
    if (!pipe) throw std::runtime_error("popen() failed!");
    while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
        result += buffer.data();
    }
    return result;
}

bool isCacheFresh(const std::string& path) {
    if (!fs::exists(path)) return false;
    auto ftime = fs::last_write_time(path);
    auto now = std::filesystem::file_time_type::clock::now();
    auto age_minutes = std::chrono::duration_cast<std::chrono::minutes>(now - ftime).count();
    return age_minutes < 10;
}

std::string fetchWithCache(const std::string& url, const std::string& cache_path) {
    if (isCacheFresh(cache_path)) {
        std::ifstream file(cache_path);
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        return content;
    }
    std::string cmd = "curl -s \"" + url + "\"";
    std::string result = exec(cmd.c_str());
    std::ofstream out(cache_path);
    out << result;
    out.close();
    return result;
}

std::vector<Achievement> loadAchievements(uint32_t appid) {
    std::vector<Achievement> achievements;
    
    std::string schema_url = "https://api.steampowered.com/ISteamUserStats/GetSchemaForGame/v2/?key=" + STEAM_API_KEY + "&appid=" + std::to_string(appid) + "&l=russian";
    std::string player_url = "https://api.steampowered.com/ISteamUserStats/GetPlayerAchievements/v1/?key=" + STEAM_API_KEY + "&steamid=" + STEAM_ID + "&appid=" + std::to_string(appid) + "&l=russian";
    
    std::string schema_cache = "cache/" + std::to_string(appid) + "_schema.json";
    std::string player_cache = "cache/" + std::to_string(appid) + "_player.json";
    
    std::string schema_str = fetchWithCache(schema_url, schema_cache);
    std::string player_str = fetchWithCache(player_url, player_cache);
    
    try {
        json schema_data = json::parse(schema_str);
        json player_data = json::parse(player_str);
        
        if (!schema_data.contains("game") || !player_data.contains("playerstats")) return achievements;
        
        std::set<std::string> unlocked_names;
        if (player_data["playerstats"].contains("achievements")) {
            for (const auto& pa : player_data["playerstats"]["achievements"]) {
                if (pa.contains("apiname") && pa.value("achieved", 0) == 1) {
                    unlocked_names.insert(pa["apiname"].get<std::string>());
                }
            }
        }
        
        if (schema_data["game"].contains("availableGameStats") && schema_data["game"]["availableGameStats"].contains("achievements")) {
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
        std::cerr << "Ошибка загрузки ачивок AppID " << appid << ": " << e.what() << "\n";
    }
    return achievements;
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
        if (item.contains("series") && !item["series"].is_null()) g.series = item["series"].get<std::string>();
        else g.series = "";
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
        g.steam_hours = 0;
        games.push_back(g);
    }
    return games;
}

std::set<std::string> getCompletedSeries(const std::vector<Game>& games) {
    std::set<std::string> completed;
    for (const auto& g : games) {
        if (g.done && !g.series.empty()) completed.insert(g.series);
    }
    return completed;
}

double calculateScore(const Game& g, const std::set<std::string>& completed_series) {
    if (g.done) return -1.0;
    double hours_left = std::max(0.0, (double)g.hours - g.steam_hours);
    double effective_hours = hours_left * g.playthroughs + g.grind_hours;
    double score = (g.interest * 10.0 + g.atmosphere * 5.0) / (effective_hours + g.difficulty * 5.0 + g.missables * 3.0);
    if (g.online_required) {
        if (g.is_free_to_play) return 0.0;
        else if (g.has_voice_chat) score *= 0.5;
        else score *= 0.8;
    }
    if (!g.series.empty() && completed_series.count(g.series) > 0) score *= 1.5;
    return score;
}

bool isGenreStreak(const std::vector<Game>& recommendations, const std::string& genre) {
    if (recommendations.size() < 2) return false;
    return recommendations[recommendations.size() - 1].genre == genre && recommendations[recommendations.size() - 2].genre == genre;
}

struct SteamGame {
    uint32_t appid;
    std::string name;
    int playtime_forever;
};

std::vector<SteamGame> getOwnedGames() {
    std::vector<SteamGame> games;
    std::string url = "https://api.steampowered.com/IPlayerService/GetOwnedGames/v1/?key=" + STEAM_API_KEY + "&steamid=" + STEAM_ID + "&include_appinfo=1&include_played_free_games=1&format=json";
    std::string cache_path = "cache/owned_games.json";
    
    std::string json_str = fetchWithCache(url, cache_path);
    
    try {
        json data = json::parse(json_str);
        if (data.contains("response") && data["response"].contains("games")) {
            for (const auto& g : data["response"]["games"]) {
                SteamGame sg;
                sg.appid = g.value("appid", (uint32_t)0);
                sg.name = g.value("name", "Без названия");
                sg.playtime_forever = g.value("playtime_forever", 0);
                if (sg.playtime_forever > 0) {
                    games.push_back(sg);
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Ошибка загрузки библиотеки: " << e.what() << "\n";
    }
    
    std::sort(games.begin(), games.end(), [](const SteamGame& a, const SteamGame& b) {
        return a.playtime_forever > b.playtime_forever;
    });
    return games;
}




void addGameToJson(const SteamGame& sg, const std::string& json_path) {
    json data;
    
    std::ifstream file(json_path);
    if (file.is_open()) {
        file >> data;
        file.close();
    }
    
    for (const auto& item : data) {
        if (item.value("appid", (uint32_t)0) == sg.appid) {
            std::cout << "Игра уже в списке: " << sg.name << "\n";
            return;
        }
    }
    
    json new_game;
    new_game["title"] = sg.name;
    new_game["series"] = nullptr;
    new_game["genre"] = "Unknown";
    new_game["appid"] = sg.appid;
    new_game["hours"] = (sg.playtime_forever > 0) ? (sg.playtime_forever / 60 + 10) : 50;
    new_game["difficulty"] = 5;
    new_game["interest"] = 5;
    new_game["atmosphere"] = 5;
    new_game["online_required"] = false;
    new_game["is_free_to_play"] = false;
    new_game["has_voice_chat"] = false;
    new_game["missables"] = 0;
    new_game["playthroughs"] = 1;
    new_game["grind_hours"] = 0;
    new_game["done"] = false;
    
    data.push_back(new_game);
    
    std::ofstream out(json_path);
    out << data.dump(2);
    out.close();
    
    std::cout << "Добавлена игра: " << sg.name << "\n";
}
int main() {
    if (!glfwInit()) { std::cerr << "Failed to initialize GLFW\n"; return 1; }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "TrackPlatinum", nullptr, nullptr);
    if (!window) { std::cerr << "Failed to create window\n"; glfwTerminate(); return 1; }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    const char* font_candidates[] = {
        "third_party/fonts/DejaVuSans.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
    };
    bool font_ok = false;
    for (const char* f : font_candidates) {
        if (fs::exists(f)) {
            ImFont* font = io.Fonts->AddFontFromFileTTF(
                f, 18.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());
            if (font) { font_ok = true; break; }
        }
    }
    if (!font_ok) {
        std::cerr << "ВНИМАНИЕ: кириллица не загружена, будут знаки вопроса\n";
    }

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    ImGui::StyleColorsDark();

    std::vector<Game> games = loadGames("data/games.json");
    std::vector<SteamGame> library = getOwnedGames();
    
    for (auto& g : games) {
        for (const auto& sg : library) {
            if (sg.appid == g.appid) {
                g.steam_hours = sg.playtime_forever / 60.0;
                break;
            }
        }
    }
    
    std::set<std::string> completed_series = getCompletedSeries(games);
    static bool show_library = false;

    std::sort(games.begin(), games.end(), [&](const Game& a, const Game& b) {
        return calculateScore(a, completed_series) > calculateScore(b, completed_series);
    });

    std::vector<Game> recommendations;
    for (const auto& g : games) {
        double score = calculateScore(g, completed_series);
        if (score <= 0) continue;
        if (isGenreStreak(recommendations, g.genre)) continue;
        recommendations.push_back(g);
    }

    int selected_game = -1;
    std::vector<Achievement> current_achievements;

    static char search_buf[256] = "";
    static bool show_remaining_only = true;
    static bool show_hidden_only = false;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("TrackPlatinum", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Checkbox("Показывать библиотеку Steam", &show_library);
        ImGui::SameLine();
        static bool show_import = false;
        ImGui::Checkbox("Автоимпорт", &show_import);
        ImGui::End();

        if (show_library) {
            ImGui::Begin("Библиотека Steam");
            ImGui::Text("Всего игр с наигранными часами: %zu", library.size());
            ImGui::Separator();
            ImGui::BeginChild("LibraryList");
            for (const auto& g : library) {
                ImGui::Text("%s", g.name.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("  AppID: %u | %.1f ч", g.appid, g.playtime_forever / 60.0);
            }
            ImGui::EndChild();
            ImGui::End();
        } else if (show_import) {
            ImGui::Begin("Автоимпорт из Steam");
            ImGui::Text("Игры из Steam, которых нет в вашем списке:");
            ImGui::Separator();
            ImGui::BeginChild("ImportList");
            
            for (const auto& sg : library) {
                bool already_in_json = false;
                for (const auto& g : games) {
                    if (g.appid == sg.appid) {
                        already_in_json = true;
                        break;
                    }
                }
                
                if (!already_in_json) {
                    ImGui::Text("%s", sg.name.c_str());
                    ImGui::SameLine();
                    ImGui::TextDisabled("(%.1f ч)", sg.playtime_forever / 60.0);
                    ImGui::SameLine();
                    
                    std::string button_id = "Добавить##" + std::to_string(sg.appid);
                    if (ImGui::Button(button_id.c_str())) {
                        addGameToJson(sg, "data/games.json");
                        games = loadGames("data/games.json");
                        completed_series = getCompletedSeries(games);
                        
                        for (auto& g : games) {
                            for (const auto& s : library) {
                                if (s.appid == g.appid) {
                                    g.steam_hours = s.playtime_forever / 60.0;
                                    break;
                                }
                            }
                        }
                        
                        std::sort(games.begin(), games.end(), [&](const Game& a, const Game& b) {
                            return calculateScore(a, completed_series) > calculateScore(b, completed_series);
                        });
                        
                        recommendations.clear();
                        for (const auto& g : games) {
                            double score = calculateScore(g, completed_series);
                            if (score <= 0) continue;
                            if (isGenreStreak(recommendations, g.genre)) continue;
                            recommendations.push_back(g);
                        }
                    }
                }
            }
            
            ImGui::EndChild();
            ImGui::End();
        } else {
            ImGui::Begin("Рекомендации", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
            for (int i = 0; i < (int)recommendations.size(); i++) {
                const auto& g = recommendations[i];
                if (ImGui::Selectable(g.title.c_str(), selected_game == i)) {
                    selected_game = i;
                    current_achievements = loadAchievements(g.appid);
                }
            }
            ImGui::End();

            if (selected_game >= 0 && selected_game < (int)recommendations.size()) {
                const auto& g = recommendations[selected_game];
                ImGui::Begin(g.title.c_str());
                if (ImGui::Button("Обновить данные")) {
                    std::string schema_cache = "cache/" + std::to_string(g.appid) + "_schema.json";
                    std::string player_cache = "cache/" + std::to_string(g.appid) + "_player.json";
                    fs::remove(schema_cache);
                    fs::remove(player_cache);
                    current_achievements = loadAchievements(g.appid);
                }
                ImGui::Separator();

                int total = (int)current_achievements.size();
                int unlocked = 0;
                for (const auto& a : current_achievements) if (a.unlocked) unlocked++;
                float progress = total > 0 ? (float)unlocked / total : 0.0f;

                ImGui::Text("Жанр: %s", g.genre.c_str());
                ImGui::Text("Наиграно (Steam): %.1f ч | Осталось: %.1f ч", g.steam_hours, std::max(0.0, (double)g.hours - g.steam_hours));
                ImGui::ProgressBar(progress, ImVec2(0, 0), nullptr);
                ImGui::SameLine();
                ImGui::Text("%d/%d", unlocked, total);
                ImGui::Separator();

                ImGui::InputText("Поиск", search_buf, IM_ARRAYSIZE(search_buf));
                ImGui::Checkbox("Только оставшиеся", &show_remaining_only);
                ImGui::SameLine();
                ImGui::Checkbox("Только скрытые", &show_hidden_only);
                ImGui::Separator();

                int shown = 0;
                ImGui::BeginChild("AchievementsList");
                for (const auto& ach : current_achievements) {
                    if (show_remaining_only && ach.unlocked) continue;
                    if (show_hidden_only && !ach.is_hidden) continue;
                    if (search_buf[0] && std::string(ach.name).find(search_buf) == std::string::npos) continue;

                    shown++;
                    if (ach.unlocked) {
                        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "[OK] %s", ach.name.c_str());
                    } else if (ach.is_hidden) {
                        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "[??] %s (СКРЫТА)", ach.name.c_str());
                    } else {
                        ImGui::Text("[  ] %s", ach.name.c_str());
                    }
                    if (!ach.description.empty()) {
                        ImGui::TextDisabled("    %s", ach.description.c_str());
                    }
                }
                if (shown == 0) {
                    ImGui::TextDisabled("Ничего не найдено по текущим фильтрам.");
                }
                ImGui::EndChild();
                ImGui::End();
            }
        }

        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
}