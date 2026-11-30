#include <iostream>
#include <string>
#include <vector>

struct Achievement {
    std::string id;
    std::string name;
    std::string description;
    bool is_hidden = false;
    bool achieved = false;
};

int main() {
    std::vector<Achievement> achievements = {
        {"ACH_WIN",    "Win a round", "Win your first round", false, true},
        {"ACH_SECRET", "???",         "Hidden achievement",   true,  false},
    };

    int done = 0;
    for (const auto& a : achievements) {
        if (a.achieved) done++;
    }

    std::cout << "Progress: " << done << "/" << achievements.size() << "\n";
    return 0;
}
