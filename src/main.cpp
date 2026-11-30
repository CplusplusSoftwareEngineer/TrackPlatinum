#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include "../third_party/nlohmann/json.hpp"

using json = nlohmann::json;

struct Game {
    std::string title;
    std::string series;
    int hours;
    int difficulty;
    int interest;
    bool online_required;
    bool is_free_to_play;  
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
        
        g.hours = item.value("hours", 0);
        g.difficulty = item.value("difficulty", 0);
        g.interest = item.value("interest", 0);
        g.online_required = item.value("online_required", false);
        g.is_free_to_play = item.value("is_free_to_play", false);
        g.done = item.value("done", false);
        games.push_back(g);
    }
    return games;
}

double calculateScore(const Game& g) {
    if (g.done) return -1.0;
    
    if (g.online_required && g.is_free_to_play) return 0.0;
    
    double base_score = (g.interest * 10.0) / (g.hours + g.difficulty * 5.0);
    
    if (g.online_required) {
        base_score *= 0.7;
    }
    
    return base_score;
}

int main() {
    std::vector<Game> games = loadGames("data/games.json");

    if (games.empty()) {
        std::cout << "Список игр пуст.\n";
        return 1;
    }

    std::cout << "Загружено игр: " << games.size() << "\n\n";

    std::sort(games.begin(), games.end(), [](const Game& a, const Game& b) {
        return calculateScore(a) > calculateScore(b);
    });

    std::cout << "=== РЕКОМЕНДАЦИИ: что закрывать следующим ===\n\n";

    int rank = 1;
    for (const auto& g : games) {
        double score = calculateScore(g);
        if (score < 0) continue;

        std::cout << rank++ << ". " << g.title << "\n";
        std::cout << "   Скоринг: " << score << "\n";
        std::cout << "   Часы: " << g.hours << " | Сложность: " << g.difficulty << "/10 | Интерес: " << g.interest << "/10\n";
        std::cout << "   Онлайн: " << (g.online_required ? "есть" : "нет");
        if (g.online_required) {
            std::cout << " (" << (g.is_free_to_play ? "бесплатная" : "платная") << ")";
        }
        std::cout << "\n\n";
    }
}