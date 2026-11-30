#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <set>
#include "../third_party/nlohmann/json.hpp"

using json = nlohmann::json;

struct Game {
    std::string title;
    std::string series;
    std::string genre;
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

int main() {
    std::vector<Game> games = loadGames("data/games.json");

    if (games.empty()) {
        std::cout << "Список игр пуст.\n";
        return 1;
    }

    std::cout << "Загружено игр: " << games.size() << "\n\n";

    std::set<std::string> completed_series = getCompletedSeries(games);

    std::sort(games.begin(), games.end(), [&](const Game& a, const Game& b) {
        return calculateScore(a, completed_series) > calculateScore(b, completed_series);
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

    std::cout << "=== РЕКОМЕНДАЦИИ: что закрывать следующим ===\n\n";

    int rank = 1;
    for (const auto& g : recommendations) {
        double score = calculateScore(g, completed_series);

        std::cout << rank++ << ". " << g.title << "\n";
        std::cout << "   Жанр: " << g.genre << "\n";
        std::cout << "   Скоринг: " << score << "\n";
        std::cout << "   Часы: " << g.hours << " | Сложность: " << g.difficulty << "/10 | Интерес: " << g.interest << "/10\n";
        std::cout << "   Атмосфера: " << g.atmosphere << "/10\n";
        
        if (g.online_required) {
            std::cout << "   Онлайн: есть";
            if (g.is_free_to_play) {
                std::cout << " (бесплатная)";
            }
            if (g.has_voice_chat) {
                std::cout << " с голосовым чатом";
            }
            std::cout << "\n";
        }
        
        if (g.missables > 0) {
            std::cout << "   Миссаблы: " << g.missables << "\n";
        }
        if (g.playthroughs > 1) {
            std::cout << "   Прохождений: " << g.playthroughs << "\n";
        }
        if (g.grind_hours > 0) {
            std::cout << "   Гринд: " << g.grind_hours << " ч\n";
        }
        
        std::cout << "\n";
    }
}