#include <iostream>
#include <string>
#include <fstream>
#include <sstream>
#include <vector>
#include <ctime>
#include <map>
#include <thread>
#include <mutex>
#include <atomic>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdlib>
#include <direct.h>
#include "json.hpp"

using json = nlohmann::json;
#pragma comment(lib, "Ws2_32.lib")

const int PORT = 8085;
std::string DB_FILE;
std::string RULES_FILE;
std::string STORE_DIR;
std::string GAME_STATE_FILE;

void initPaths() {
    char* appData = getenv("APPDATA");
    std::string basePath = appData ? std::string(appData) : "C:\\";
    basePath += "\\HabitTracker";
    _mkdir(basePath.c_str());
    DB_FILE = basePath + "\\db.json";
    RULES_FILE = basePath + "\\rules.json";
    STORE_DIR = basePath + "\\";
    GAME_STATE_FILE = basePath + "\\game_state.json";
}

json g_tasks;
json g_rules;
json g_game_state;
std::mutex g_db_mutex;
std::mutex g_rules_mutex;
std::mutex g_state_mutex;

std::string getMimeType(const std::string& path) {
    if (path.find(".html") != std::string::npos) return "text/html";
    if (path.find(".css") != std::string::npos) return "text/css";
    if (path.find(".js") != std::string::npos) return "application/javascript";
    if (path.find(".json") != std::string::npos) return "application/json";
    return "text/plain";
}

json readRules() {
    std::ifstream file(RULES_FILE);
    if (!file.is_open()) return json::array();
    json r;
    try { file >> r; } catch (...) { r = json::array(); }
    return r;
}

json readDatabase() {
    std::ifstream file(DB_FILE);
    if (!file.is_open()) return json::array();
    json tasks;
    try { file >> tasks; } catch (...) { tasks = json::array(); }
    return tasks;
}

void writeDatabase(json tasks) {
    std::ofstream file(DB_FILE);
    file << tasks.dump(4);
}

void writeRulesDisk(json rules) {
    std::ofstream file(RULES_FILE);
    file << rules.dump(4);
}

json readGameState() {
    std::ifstream file(GAME_STATE_FILE);
    if (!file.is_open()) {
        return {
            {"player", {
                {"max_hp", 100}, {"current_hp", 100},
                {"shields", 0}, {"shield_charge", 0.0},
                {"hearts", 3}, {"streak", 0}, {"damage_multiplier", 1.0},
                {"next_crit_chance", 0.0}, {"next_evasion_chance", 0.0},
                {"active_crit_chance", 0.0}, {"active_evasion_chance", 0.0}
            }},
            {"boss", {
                {"level", 1}, {"max_hp", 0}, {"current_hp", 0}, {"date_spawned", -1}
            }},
            {"last_yday", -1},
            {"last_year", -1}
        };
    }
    json s;
    try { file >> s; } catch (...) { s = json::object(); }
    return s;
}

void writeGameState(json state) {
    std::ofstream file(GAME_STATE_FILE);
    file << state.dump(4);
}

void evaluateTasks(json& tasks, bool& changed) {
    time_t now = time(0);
    time_t logical_now = now - 4 * 3600;
    struct tm now_tm_buf;
    localtime_s(&now_tm_buf, &logical_now);
    int current_yday = now_tm_buf.tm_yday;
    int current_year = now_tm_buf.tm_year;

    bool do_reckoning = false;
    {
        std::lock_guard<std::mutex> state_lock(g_state_mutex);
        if (g_game_state["last_yday"] == -1) {
            g_game_state["last_yday"] = current_yday;
            g_game_state["last_year"] = current_year;
            writeGameState(g_game_state);
        } else {
            int last_yday = g_game_state["last_yday"];
            int last_year = g_game_state["last_year"];
            if (current_year > last_year || (current_year == last_year && current_yday > last_yday)) {
                do_reckoning = true;
                g_game_state["last_yday"] = current_yday;
                g_game_state["last_year"] = current_year;
            }
        }
    }

    if (do_reckoning) {
        std::lock_guard<std::mutex> state_lock(g_state_mutex);
        
        int pending_or_failed = 0;
        
        time_t t_now = time(0) - 4 * 3600;
        struct tm t_yesterday;
        localtime_s(&t_yesterday, &t_now);
        t_yesterday.tm_hour=0; t_yesterday.tm_min=0; t_yesterday.tm_sec=0;
        long long start_today = mktime(&t_yesterday) + 4*3600;
        long long start_yesterday = start_today - 86400;

        for (auto& task : tasks) {
            // Skip General Goals — they only affect buffs, not direct HP damage
            if (task.contains("is_general") && task["is_general"] == true) continue;
            long long taskTimeStr = task["time"];
            if (taskTimeStr >= start_yesterday && taskTimeStr < start_today) {
                if (task["status"] == "pending" || task["status"] == "FAILED") {
                    pending_or_failed++;
                    if (task["status"] == "pending") {
                        task["status"] = "FAILED";
                        changed = true;
                    }
                }
            }
        }

        int shields = g_game_state["player"]["shields"];
        int current_hp = g_game_state["player"]["current_hp"];
        float evasion = 0.0f;
        if (g_game_state["player"].contains("active_evasion_chance"))
            evasion = g_game_state["player"]["active_evasion_chance"];
        
        for(int i=0; i<pending_or_failed; i++) {
            // Roll for evasion
            float roll = (float)(rand() % 100) / 100.0f;
            if (roll < evasion) continue; // Dodged!
            
            if (shields > 0) {
                shields--;
            } else {
                current_hp -= 10;
            }
        }
        g_game_state["player"]["shields"] = shields;

        float boss_hp = g_game_state["boss"]["current_hp"];
        if (boss_hp > 0) {
            current_hp -= (int)boss_hp;
        } else {
            int streak = g_game_state["player"]["streak"];
            streak++;
            if (streak >= 3) {
                streak = 0;
                int hearts = g_game_state["player"]["hearts"];
                if (hearts < 3) g_game_state["player"]["hearts"] = hearts + 1;
            }
            g_game_state["player"]["streak"] = streak;
        }

        if (current_hp < 0) current_hp = 0;
        g_game_state["player"]["current_hp"] = current_hp;

        int level = g_game_state["boss"]["level"];
        g_game_state["boss"]["level"] = level + 1;
        g_game_state["player"]["damage_multiplier"] = 1.0;

        // Count yesterday's completed general goals for buff transfer
        int general_passed = 0;
        for (const auto& task : tasks) {
            long long taskTimeStr = task["time"];
            if (taskTimeStr >= start_yesterday && taskTimeStr < start_today) {
                if (task.contains("is_general") && task["is_general"] == true && task["status"] == "completed") {
                    general_passed++;
                }
            }
        }

        // Transfer next_day buffs to active, then set new next_day from yesterday's goals
        float next_crit = 0.0f;
        float next_evasion = 0.0f;
        if (g_game_state["player"].contains("next_crit_chance"))
            next_crit = g_game_state["player"]["next_crit_chance"];
        if (g_game_state["player"].contains("next_evasion_chance"))
            next_evasion = g_game_state["player"]["next_evasion_chance"];

        g_game_state["player"]["active_crit_chance"] = next_crit;
        g_game_state["player"]["active_evasion_chance"] = next_evasion;

        // Calculate new next_day buffs from yesterday's general goals
        float new_crit = general_passed * 0.05f;
        float new_evasion = general_passed * 0.05f;
        if (new_crit > 1.0f) new_crit = 1.0f;
        if (new_evasion > 1.0f) new_evasion = 1.0f;
        g_game_state["player"]["next_crit_chance"] = new_crit;
        g_game_state["player"]["next_evasion_chance"] = new_evasion;

        writeGameState(g_game_state);
    }

    // Historical cleanup
    for (auto& task : tasks) {
        if (task["status"] == "pending") {
            long long taskTimeStr = task["time"];
            time_t taskTime_log = taskTimeStr - 4 * 3600;
            struct tm task_tm_buf;
            localtime_s(&task_tm_buf, &taskTime_log);
            int task_yday = task_tm_buf.tm_yday;
            int task_year = task_tm_buf.tm_year;
            
            if (current_year > task_year || (current_year == task_year && current_yday > task_yday)) {
                task["status"] = "FAILED";
                task["note"] = "Failed to Update the Log";
                changed = true;
            }
        }
    }
}

void syncBossHPLocked() {
    time_t now = time(0);
    time_t logical_now = now - 4 * 3600;
    struct tm t_buf;
    localtime_s(&t_buf, &logical_now);
    int current_yday = t_buf.tm_yday;
    t_buf.tm_hour = 0; t_buf.tm_min = 0; t_buf.tm_sec = 0;
    long long start_today = mktime(&t_buf) + 4 * 3600;
    long long end_today = start_today + 86400;

    int total_habits_today = 0;
    for (const auto& task : g_tasks) {
        long long t_time = task["time"];
        if (t_time >= start_today && t_time < end_today) {
            if (!task.contains("is_general") || task["is_general"] == false) {
                if (!task.contains("status") || task["status"] != "NEVER_HAPPENED") {
                    total_habits_today++;
                }
            }
        }
    }

    std::lock_guard<std::mutex> state_lock(g_state_mutex);
    int new_hp = total_habits_today * 5;

    if (g_game_state["boss"]["date_spawned"] != current_yday) {
        g_game_state["boss"]["date_spawned"] = current_yday;
        g_game_state["boss"]["max_hp"] = new_hp;
        g_game_state["boss"]["current_hp"] = new_hp;
        writeGameState(g_game_state);
    } else {
        if (g_game_state["boss"]["max_hp"] != new_hp) {
            int diff = new_hp - (int)g_game_state["boss"]["max_hp"];
            g_game_state["boss"]["max_hp"] = new_hp;
            int chp = (int)g_game_state["boss"]["current_hp"] + diff;
            if (chp < 0) chp = 0;
            g_game_state["boss"]["current_hp"] = chp;
            writeGameState(g_game_state);
        }
    }
}

std::string readFileContent(const std::string& path) {
    std::ifstream file("public" + path, std::ios::binary);
    if (!file.is_open()) return "";
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

std::string buildHttpResponse(const std::string& status, const std::string& contentType, const std::string& body) {
    std::stringstream response;
    response << "HTTP/1.1 " << status << "\r\n";
    response << "Content-Type: " << contentType << "; charset=utf-8\r\n";
    response << "Content-Length: " << body.length() << "\r\n";
    response << "Access-Control-Allow-Origin: *\r\n";
    response << "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n";
    response << "Access-Control-Allow-Headers: Content-Type\r\n";
    response << "Connection: close\r\n\r\n";
    response << body;
    return response.str();
}

void handleClient(SOCKET ClientSocket) {
    char recvbuf[8192];
    int bytesReceived = recv(ClientSocket, recvbuf, 8192 - 1, 0);
    
    if (bytesReceived > 0) {
        recvbuf[bytesReceived] = '\0';
        std::string request(recvbuf);

        size_t methodEnd = request.find(' ');
        if (methodEnd != std::string::npos) {
            std::string method = request.substr(0, methodEnd);
            size_t pathEnd = request.find(' ', methodEnd + 1);
            std::string fullPath = request.substr(methodEnd + 1, pathEnd - methodEnd - 1);

            std::string path = fullPath;
            std::string query = "";
            size_t qmark = fullPath.find('?');
            if (qmark != std::string::npos) {
                path = fullPath.substr(0, qmark);
                query = fullPath.substr(qmark + 1);
            }

            if (path == "/") path = "/index.html";

            std::string responseStr;

            if (method == "OPTIONS") {
                responseStr = buildHttpResponse("204 No Content", "text/plain", "");
            }
            else if (path == "/api/tasks") {
                if (method == "GET") {
                    json filteredTasks = json::array();
                    {
                        std::lock_guard<std::mutex> db_lock(g_db_mutex);
                        bool db_changed = false;
                        evaluateTasks(g_tasks, db_changed);
                        
                        long long cutoff_start = 0;
                        long long cutoff_end = 2147483647; 
                        time_t now = time(0);
                        time_t logical_now = now - 4 * 3600;
                        struct tm t_buf2;
                        localtime_s(&t_buf2, &logical_now);
                        int curr_wday = t_buf2.tm_wday; 
                        int current_yday = t_buf2.tm_yday;
                        t_buf2.tm_hour = 0; t_buf2.tm_min = 0; t_buf2.tm_sec = 0;
                        long long start_today = mktime(&t_buf2) + 4 * 3600; // logical day starts at 04:00
                        long long end_today = start_today + 86400;

                        if (query.find("filter=day") != std::string::npos || query.find("filter=today") != std::string::npos) {
                            cutoff_start = start_today;
                            cutoff_end = end_today;
                            
                            std::lock_guard<std::mutex> rule_lock(g_rules_mutex);
                            for (auto& rule : g_rules) {
                                bool applies = false;
                                for (int d : rule["days"]) {
                                    if (d == curr_wday) { applies = true; break; }
                                }
                                if (applies) {
                                    std::string t_str = rule["time"];
                                    int h = std::stoi(t_str.substr(0, 2));
                                    int m = std::stoi(t_str.substr(3, 2));
                                    
                                    struct tm target_tm;
                                    localtime_s(&target_tm, &logical_now);
                                    target_tm.tm_hour = h;
                                    target_tm.tm_min = m;
                                    target_tm.tm_sec = 0;
                                    long long target_unix = mktime(&target_tm);
                                    if (h < 4) { target_unix += 86400; } // wrap past midnight

                                    bool exists = false;
                                    for (auto& task : g_tasks) {
                                        if (task["time"] == target_unix) {
                                            if (task.contains("rule_id") && task["rule_id"] == rule["id"]) {
                                                exists = true;
                                                break;
                                            }
                                            if (task["name"] == rule["name"]) {
                                                task["rule_id"] = rule["id"];
                                                exists = true;
                                                db_changed = true;
                                                break;
                                            }
                                        }
                                    }
                                    if (!exists) {
                                        static std::atomic<int> task_counter{0};
                                        json newTask;
                                        newTask["id"] = "task_" + std::to_string(time(0)) + "_" + std::to_string(task_counter++); 
                                        newTask["rule_id"] = rule["id"];
                                        newTask["name"] = rule["name"];
                                        newTask["time"] = target_unix;
                                        newTask["status"] = "pending";
                                        newTask["note"] = "";
                                        newTask["repeat"] = "none";
                                        if (rule.contains("is_general") && rule["is_general"] == true) {
                                            newTask["is_general"] = true;
                                        }
                                        if (rule.contains("category")) {
                                            newTask["category"] = rule["category"];
                                        } else {
                                            newTask["category"] = "STR";
                                        }
                                        g_tasks.push_back(newTask);
                                        db_changed = true;
                                    }
                                }
                            }
                        }
                        else {
                            cutoff_end = end_today;
                            if (query.find("filter=3days") != std::string::npos) cutoff_start = start_today - (86400 * 3);
                            else if (query.find("filter=week") != std::string::npos) cutoff_start = start_today - (86400 * 7);
                            else if (query.find("filter=month") != std::string::npos) cutoff_start = start_today - (86400 * 30);
                            else if (query.find("filter=year") != std::string::npos) cutoff_start = start_today - (86400 * 365);
                            else if (query.find("filter=all") != std::string::npos) cutoff_start = 0;
                        }

                        for (const auto& task : g_tasks) {
                            if (task["time"] >= cutoff_start && task["time"] < cutoff_end) {
                                filteredTasks.push_back(task);
                            }
                        }

                        syncBossHPLocked();

                        if (db_changed) {
                            writeDatabase(g_tasks);
                        }
                    }

                    responseStr = buildHttpResponse("200 OK", "application/json", filteredTasks.dump());
                } else if (method == "POST") {
                    size_t bodyStart = request.find("\r\n\r\n");
                    std::string body = "";
                    if (bodyStart != std::string::npos) body = request.substr(bodyStart + 4);
                    try {
                        json incomingTask = json::parse(body);
                        if (incomingTask.is_object() && incomingTask.contains("id")) {
                            {
                                std::lock_guard<std::mutex> lock(g_db_mutex);
                                bool found = false;
                                for (auto& task : g_tasks) {
                                    if (task["id"] == incomingTask["id"]) {
                                        task = incomingTask; 
                                        found = true;
                                        break;
                                    }
                                }
                                if (!found) g_tasks.push_back(incomingTask);
                                syncBossHPLocked();
                                writeDatabase(g_tasks);
                            }
                            responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"success\"}");
                        } else {
                            responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Requires object with id\"}");
                        }
                    } catch (...) {
                        responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Invalid JSON\"}");
                    }
                } else if (method == "DELETE") {
                    std::string idToDelete = "";
                    if (query.find("id=") != std::string::npos) {
                        size_t idStart = query.find("id=") + 3;
                        size_t idEnd = query.find('&', idStart);
                        if (idEnd == std::string::npos) idEnd = query.length();
                        idToDelete = query.substr(idStart, idEnd - idStart);
                    }
                    if (!idToDelete.empty()) {
                        {
                            std::lock_guard<std::mutex> lock(g_db_mutex);
                            json freshTasks = json::array();
                            bool found = false;
                            json deletedTask;
                            for (const auto& task : g_tasks) {
                                if (task["id"] == idToDelete) { found = true; deletedTask = task; }
                                else freshTasks.push_back(task);
                            }
                            if (found) {
                                // Reverse combat effects if the task was completed
                                if (deletedTask.contains("status") && deletedTask["status"] == "completed"
                                    && (!deletedTask.contains("is_general") || deletedTask["is_general"] == false)) {
                                    
                                    std::lock_guard<std::mutex> state_lock(g_state_mutex);
                                    std::string cat = "STR";
                                    if (deletedTask.contains("category")) cat = deletedTask["category"];
                                    
                                    // Use stored damage_dealt for accurate reversal (accounts for crits)
                                    float dmg = 5.0f;
                                    if (deletedTask.contains("damage_dealt")) {
                                        dmg = deletedTask["damage_dealt"];
                                    } else {
                                        float dmg_mult = g_game_state["player"]["damage_multiplier"];
                                        dmg = (cat == "INT" ? 7.0f : 5.0f) * dmg_mult;
                                    }
                                    float boss_hp = g_game_state["boss"]["current_hp"];
                                    float boss_max = g_game_state["boss"]["max_hp"];
                                    boss_hp += dmg;
                                    if (boss_hp > boss_max) boss_hp = boss_max;
                                    g_game_state["boss"]["current_hp"] = boss_hp;
                                    
                                    // Reverse STR healing
                                    if (cat == "STR") {
                                        int hp = g_game_state["player"]["current_hp"];
                                        hp -= 2;
                                        if (hp < 0) hp = 0;
                                        g_game_state["player"]["current_hp"] = hp;
                                    }
                                    
                                    // Reverse WIS shield charge
                                    if (cat == "WIS") {
                                        float charge = g_game_state["player"]["shield_charge"];
                                        charge -= 0.34f;
                                        if (charge < -0.01f) {
                                            int shields = g_game_state["player"]["shields"];
                                            if (shields > 0) {
                                                g_game_state["player"]["shields"] = shields - 1;
                                                charge += 1.0f;
                                            } else {
                                                charge = 0.0f;
                                            }
                                        }
                                        g_game_state["player"]["shield_charge"] = charge;
                                    }
                                    
                                    writeGameState(g_game_state);
                                }
                                
                                g_tasks = freshTasks;
                                syncBossHPLocked();
                                writeDatabase(g_tasks);
                                responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"deleted\"}");
                            } else {
                                responseStr = buildHttpResponse("404 Not Found", "application/json", "{\"error\":\"Not found\"}");
                            }
                        }
                    } else {
                        responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Missing id\"}");
                    }
                }
            }
            else if (path == "/api/habit/check") {
                if (method == "POST") {
                    size_t bodyStart = request.find("\r\n\r\n");
                    std::string body = "";
                    if (bodyStart != std::string::npos) body = request.substr(bodyStart + 4);
                    try {
                        json payload = json::parse(body);
                        std::string id = payload["habit_id"];
                        bool found = false;
                        
                        {
                            std::lock_guard<std::mutex> db_lock(g_db_mutex);
                            for (auto& task : g_tasks) {
                                if (task["id"] == id) {
                                    if (payload.contains("status") && task["status"] == "pending" && payload["status"] == "completed" && (!task.contains("is_general") || task["is_general"] == false)) {
                                        task["status"] = "completed";
                                        found = true;
                                        
                                        std::lock_guard<std::mutex> state_lock(g_state_mutex);
                                        float dmg_mult = g_game_state["player"]["damage_multiplier"];
                                        std::string cat = "STR";
                                        if (task.contains("category")) cat = task["category"];
                                        
                                        float dmg = 5.0f * dmg_mult;
                                        if (cat == "INT") dmg = 7.0f * dmg_mult;
                                        
                                        // Roll for Critical Hit
                                        bool is_crit = false;
                                        float crit_chance = 0.0f;
                                        if (g_game_state["player"].contains("active_crit_chance"))
                                            crit_chance = g_game_state["player"]["active_crit_chance"];
                                        if (crit_chance > 0.01f) {
                                            float roll = (float)(rand() % 100) / 100.0f;
                                            if (roll < crit_chance) {
                                                dmg *= 2.0f;
                                                is_crit = true;
                                            }
                                        }
                                        
                                        if (cat == "STR") {
                                            int hp = g_game_state["player"]["current_hp"];
                                            int max_hp = g_game_state["player"]["max_hp"];
                                            hp += 2;
                                            if (hp > max_hp) hp = max_hp;
                                            g_game_state["player"]["current_hp"] = hp;
                                        }
                                        
                                        if (cat == "WIS") {
                                            float charge = g_game_state["player"]["shield_charge"];
                                            charge += 0.34f;
                                            if (charge >= 0.99f) {
                                                charge -= 1.0f;
                                                int shields = g_game_state["player"]["shields"];
                                                if (shields < 3) g_game_state["player"]["shields"] = shields + 1;
                                            }
                                            g_game_state["player"]["shield_charge"] = charge;
                                        }
                                        
                                        float boss_hp = g_game_state["boss"]["current_hp"];
                                        boss_hp -= dmg;
                                        if (boss_hp < 0) boss_hp = 0;
                                        g_game_state["boss"]["current_hp"] = boss_hp;
                                        
                                        // Store damage metadata for accurate reversal on delete
                                        task["damage_dealt"] = dmg;
                                        task["was_crit"] = is_crit;
                                        
                                        writeGameState(g_game_state);
                                        
                                        // Return crit info in response
                                        json resp;
                                        resp["status"] = "success";
                                        resp["is_crit"] = is_crit;
                                        resp["damage"] = dmg;
                                        writeDatabase(g_tasks);
                                        responseStr = buildHttpResponse("200 OK", "application/json", resp.dump());
                                        break;
                                    } else if (payload.contains("status") && task.contains("is_general") && task["is_general"] == true) {
                                        // General Goal completion/failure
                                        task["status"] = payload["status"];
                                        if(payload.contains("note")) task["note"] = payload["note"];
                                        found = true;
                                        
                                        // Recalculate next_day buffs from today's general goals
                                        {
                                            std::lock_guard<std::mutex> state_lock(g_state_mutex);
                                            time_t now = time(0);
                                            time_t logical_now = now - 4 * 3600;
                                            struct tm tn_buf;
                                            localtime_s(&tn_buf, &logical_now);
                                            tn_buf.tm_hour = 0; tn_buf.tm_min = 0; tn_buf.tm_sec = 0;
                                            long long day_start = mktime(&tn_buf) + 4 * 3600;
                                            long long day_end = day_start + 86400;
                                            
                                            int general_completed = 0;
                                            for (const auto& t : g_tasks) {
                                                long long tt = t["time"];
                                                if (tt >= day_start && tt < day_end) {
                                                    if (t.contains("is_general") && t["is_general"] == true && t["status"] == "completed") {
                                                        general_completed++;
                                                    }
                                                }
                                            }
                                            float nc = general_completed * 0.05f;
                                            float ne = general_completed * 0.05f;
                                            if (nc > 1.0f) nc = 1.0f;
                                            if (ne > 1.0f) ne = 1.0f;
                                            g_game_state["player"]["next_crit_chance"] = nc;
                                            g_game_state["player"]["next_evasion_chance"] = ne;
                                            writeGameState(g_game_state);
                                        }
                                    } else if (payload.contains("status") && payload["status"] == "FAILED" && task["status"] == "pending" && (!task.contains("is_general") || task["is_general"] == false)) {
                                        // Immediate HP penalty for explicitly failing a non-general task
                                        task["status"] = "FAILED";
                                        if(payload.contains("note")) task["note"] = payload["note"];
                                        found = true;
                                        
                                        std::lock_guard<std::mutex> state_lock(g_state_mutex);
                                        float evasion = 0.0f;
                                        if (g_game_state["player"].contains("active_evasion_chance"))
                                            evasion = g_game_state["player"]["active_evasion_chance"];
                                        
                                        bool dodged = false;
                                        if (evasion > 0.01f) {
                                            float roll = (float)(rand() % 100) / 100.0f;
                                            if (roll < evasion) dodged = true;
                                        }
                                        
                                        if (!dodged) {
                                            int shields = g_game_state["player"]["shields"];
                                            if (shields > 0) {
                                                g_game_state["player"]["shields"] = shields - 1;
                                            } else {
                                                int hp = g_game_state["player"]["current_hp"];
                                                hp -= 10;
                                                if (hp < 0) hp = 0;
                                                g_game_state["player"]["current_hp"] = hp;
                                            }
                                        }
                                        writeGameState(g_game_state);
                                    } else if (payload.contains("status")) {
                                        task["status"] = payload["status"];
                                        if(payload.contains("note")) task["note"] = payload["note"];
                                        found = true;
                                    }
                                    writeDatabase(g_tasks);
                                    break;
                                }
                            }
                        }
                        
                        if (found) {
                            responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"success\"}");
                        } else {
                            responseStr = buildHttpResponse("404 Not Found", "application/json", "{\"error\":\"Task not found\"}");
                        }
                    } catch (...) {
                        responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Invalid JSON\"}");
                    }
                } else if (method == "OPTIONS") {
                    responseStr = buildHttpResponse("204 No Content", "text/plain", "");
                }
            }
            else if (path == "/api/game-state") {
                if (method == "GET") {
                    std::lock_guard<std::mutex> lock(g_state_mutex);
                    responseStr = buildHttpResponse("200 OK", "application/json", g_game_state.dump());
                } else if (method == "OPTIONS") {
                    responseStr = buildHttpResponse("204 No Content", "text/plain", "");
                }
            }
            else if (path == "/api/player/respawn") {
                if (method == "POST") {
                    std::lock_guard<std::mutex> lock(g_state_mutex);
                    int hearts = g_game_state["player"]["hearts"];
                    if (hearts > 0 && g_game_state["player"]["current_hp"] <= 0) {
                        g_game_state["player"]["hearts"] = hearts - 1;
                        g_game_state["player"]["current_hp"] = g_game_state["player"]["max_hp"];
                        g_game_state["player"]["streak"] = 0;
                        g_game_state["player"]["damage_multiplier"] = 0.5;
                        writeGameState(g_game_state);
                        responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"success\"}");
                    } else {
                        responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Cannot respawn\"}");
                    }
                } else if (method == "OPTIONS") {
                    responseStr = buildHttpResponse("204 No Content", "text/plain", "");
                }
            } 
            else if (path == "/api/rules") {
                if (method == "GET") {
                    json rulesCopy;
                    {
                        std::lock_guard<std::mutex> lock(g_rules_mutex);
                        rulesCopy = g_rules;
                    }
                    responseStr = buildHttpResponse("200 OK", "application/json", rulesCopy.dump());
                } else if (method == "POST") {
                    size_t bodyStart = request.find("\r\n\r\n");
                    std::string body = "";
                    if (bodyStart != std::string::npos) body = request.substr(bodyStart + 4);
                    try {
                        json incomingRule = json::parse(body);
                        if (incomingRule.is_object() && incomingRule.contains("id")) {
                            {
                                std::lock_guard<std::mutex> lock(g_rules_mutex);
                                bool found = false;
                                for (auto& rule : g_rules) {
                                    if (rule["id"] == incomingRule["id"]) {
                                        rule = incomingRule; 
                                        found = true;
                                        break;
                                    }
                                }
                                if (!found) g_rules.push_back(incomingRule);
                                writeRulesDisk(g_rules);
                            }
                            responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"success\"}");
                        } else {
                            responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Requires object with id\"}");
                        }
                    } catch (...) {
                        responseStr = buildHttpResponse("400 Bad Request", "application/json", "{\"error\":\"Invalid JSON\"}");
                    }
                } else if (method == "DELETE") {
                    std::string idToDelete = "";
                    if (query.find("id=") != std::string::npos) {
                        size_t idStart = query.find("id=") + 3;
                        size_t idEnd = query.find('&', idStart);
                        if (idEnd == std::string::npos) idEnd = query.length();
                        idToDelete = query.substr(idStart, idEnd - idStart);
                    }
                    if (!idToDelete.empty()) {
                        {
                            std::lock_guard<std::mutex> lock(g_rules_mutex);
                            json freshRules = json::array();
                            bool found = false;
                            for (const auto& rule : g_rules) {
                                if (rule["id"] == idToDelete) found = true;
                                else freshRules.push_back(rule);
                            }
                            if (found) {
                                g_rules = freshRules;
                                writeRulesDisk(g_rules);
                                responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"deleted\"}");
                            } else {
                                responseStr = buildHttpResponse("404 Not Found", "application/json", "{\"error\":\"Not found\"}");
                            }
                        }
                    }
                }
            }
            else if (path == "/api/store") {
                std::string key = "default";
                if (query.find("key=") != std::string::npos) {
                    size_t kStart = query.find("key=") + 4;
                    size_t kEnd = query.find('&', kStart);
                    if (kEnd == std::string::npos) kEnd = query.length();
                    key = query.substr(kStart, kEnd - kStart);
                }
                
                // sanitize key to prevent path traversal
                if (key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos) {
                    key = "default";
                }
                
                std::string filePath = STORE_DIR + key + ".json";
                static std::mutex store_mutex;

                if (method == "GET") {
                    std::lock_guard<std::mutex> lock(store_mutex);
                    std::ifstream file(filePath);
                    if (!file.is_open()) {
                        responseStr = buildHttpResponse("200 OK", "application/json", "[]");
                    } else {
                        std::stringstream buffer;
                        buffer << file.rdbuf();
                        responseStr = buildHttpResponse("200 OK", "application/json", buffer.str());
                    }
                } else if (method == "POST") {
                    size_t bodyStart = request.find("\r\n\r\n");
                    std::string body = "";
                    if (bodyStart != std::string::npos) body = request.substr(bodyStart + 4);
                    
                    std::lock_guard<std::mutex> lock(store_mutex);
                    std::ofstream file(filePath);
                    file << body;
                    responseStr = buildHttpResponse("200 OK", "application/json", "{\"status\":\"success\"}");
                } else if (method == "OPTIONS") {
                    responseStr = buildHttpResponse("204 No Content", "text/plain", "");
                }
            }
            else {
                if (path.find("..") != std::string::npos) {
                    responseStr = buildHttpResponse("403 Forbidden", "text/plain", "Forbidden access");
                } else {
                    std::string fileContent = readFileContent(path);
                    if (!fileContent.empty()) {
                        responseStr = buildHttpResponse("200 OK", getMimeType(path), fileContent);
                    } else {
                        responseStr = buildHttpResponse("404 Not Found", "text/plain", "File not found");
                    }
                }
            }
            
            if (!responseStr.empty()) {
                send(ClientSocket, responseStr.c_str(), (int)responseStr.length(), 0);
            }
        }
    }
    closesocket(ClientSocket);
}

int main() {
    initPaths();
    srand((unsigned int)time(NULL));
    
    std::cout << "Loading databases into memory..." << std::endl;
    g_tasks = readDatabase();
    g_rules = readRules();
    g_game_state = readGameState();
    std::cout << "Loaded " << g_tasks.size() << " tasks and " << g_rules.size() << " rules." << std::endl;

    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return 1;

    struct addrinfo *result = NULL, hints;
    ZeroMemory(&hints, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;

    if (getaddrinfo(NULL, std::to_string(PORT).c_str(), &hints, &result) != 0) {
        WSACleanup();
        return 1;
    }

    SOCKET ListenSocket = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    int opt = 1;
    setsockopt(ListenSocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    bind(ListenSocket, result->ai_addr, (int)result->ai_addrlen);
    freeaddrinfo(result);
    listen(ListenSocket, SOMAXCONN);

    std::cout << "Server is listening on http://localhost:" << PORT << "..." << std::endl;

    while (true) {
        SOCKET ClientSocket = accept(ListenSocket, NULL, NULL);
        if (ClientSocket == INVALID_SOCKET) continue;

        std::thread([ClientSocket]() {
            handleClient(ClientSocket);
        }).detach();
    }
    
    closesocket(ListenSocket);
    WSACleanup();
    return 0;
}